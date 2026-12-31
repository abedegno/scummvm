/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/algorithm.h"
#include "telltale/walk_cycle.h"
#include "telltale/property_sets.h"
#include "telltale/preferences.h"
#include "telltale/skeletal_pose.h"

namespace Telltale {

namespace {

bool fail(Diagnostic &error, const Common::String &file, const char *reason) {
	error.code = "walk_cycle";
	error.resource = file;
	error.detail = reason;
	return false;
}

const PropertyValue *property(const PropertySet &props, uint64 key, PropertyValue::Type type) {
	const auto it = props.entries.find(key);
	return it != props.entries.end() && it->_value.type == type ? &it->_value : nullptr;
}

bool measureContacts(WalkCycle &cycle, const ResourceStore &store, const PropertySet &props,
                     const Common::Array<CinematicWeight> &weights, Diagnostic &error) {
	const auto *feet = property(props, 0xed90181f61284d2fULL, PropertyValue::kStringArray);
	if (!feet || feet->strings.empty())
		return true;
	const auto *skeleton = property(props, 0xdc650330e90184d5ULL, PropertyValue::kSkeletonHandle);
	const auto *low = property(props, 0xeb7167e8f0f7db04ULL, PropertyValue::kFloat);
	const auto *high = property(props, 0xcb805debb746366eULL, PropertyValue::kFloat);
	if (!skeleton || !low || !high || feet->strings.size() > 4 || !(low->components[0] < high->components[0]))
		return fail(error, cycle.file, "Invalid footstep nodes or height thresholds");

	SkeletalPose pose;
	if (!pose.load(store, skeleton->string, error))
		return false;
	struct Foot {
		uint64 joint;
		float height;
		bool raised;
	};
	Common::Array<Foot> nodes;
	for (const auto &name : feet->strings)
		nodes.push_back({Preferences::hash(name.c_str(), name.size()), 0, false});

	// Measure contacts once, independently of the render frame rate. The
	// first pass establishes which feet are raised across the loop seam.
	const uint samples = MAX(32u, uint(ceil(cycle.duration * 120)));
	Common::Array<AnimationPose> joints;
	for (uint tick = 0; tick <= 2 * samples; ++tick) {
		const float time = (tick % samples) * cycle.duration / samples;
		pose.reset();
		if (!cycle.animation.sampleAll(cycle.bytes, time, joints))
			return fail(error, cycle.file, "Cannot sample the walk animation");
		if (!pose.apply(joints, 1, weights, error) || !pose.finish(error))
			return false;
		for (auto &foot : nodes) {
			AgentPose heel;
			if (!pose.joint(foot.joint, heel))
				return fail(error, cycle.file, "Footstep joint is absent from the skeleton");
			const float height = heel.position.y();
			if (height > high->components[0]) {
				foot.raised = true;
			} else if (foot.raised && height <= low->components[0]) {
				if (tick > samples) {
					const float fraction = (foot.height - low->components[0]) / (foot.height - height);
					if (cycle.contacts.size() >= 8)
						return fail(error, cycle.file, "Too many foot contacts in one stride");
					cycle.contacts.push_back((tick - samples - 1 + fraction) / samples);
				}
				foot.raised = false;
			}
			foot.height = height;
		}
	}
	Common::sort(cycle.contacts.begin(), cycle.contacts.end());
	return true;
}

} // End of anonymous namespace

bool WalkCycle::durationSupported(const CinematicResource *body, float duration) {
	if (!(duration >= .05f && duration <= 8))
		return false;
	if (!body)
		return true;
	if (body->intervals.size() != 1 || body->intervals.front().start != 0)
		return false;
	const auto &interval = body->intervals.front();
	// A stepped Time track can repeat the one-second body for a longer chore.
	// The stride clock follows the animation clip, not that enclosing interval.
	return interval.looping ? interval.end >= duration : fabs(interval.end - duration) <= .0001f;
}

bool WalkCycle::load(const ResourceStore &store, const Common::String &name, const PropertySet &props, Diagnostic &error) {
	error.clear();
	WalkCycle staged;
	staged.file = name;
	Common::String member = name;
	const CinematicResource *body = nullptr;
	if (name.hasSuffixIgnoreCase(".chore")) {
		ChoreDefinition source;
		if (!ChoreReader::load(store, name, source, error) || !staged.chore.parse(source, error))
			return false;
		if (staged.chore.targets().size() != 1)
			return fail(error, name, "Expected a single walking actor");
		for (uint index : staged.chore.targets().front().resources) {
			const auto &resource = staged.chore.resources()[index];
			if (resource.type != CinematicResource::kAnimation)
				continue;
			bool legs = resource.weights.empty();
			for (const auto &weight : resource.weights)
				if (weight.name.equalsIgnoreCase("AG_BodyLower") && weight.value > 0)
					legs = true;
			if (!legs)
				continue;
			if (body || resource.intervals.size() != 1 || resource.intervals.front().start != 0)
				return fail(error, name, "Unsupported walk body interval");
			body = &resource;
			member = resource.reference;
		}
		if (!body)
			return fail(error, name, "Missing walk body animation");
	}
	Common::String archive;
	if (!store.read(Common::Path(member), staged.bytes, archive, error, 1024 * 1024) ||
	    !staged.animation.parse(staged.bytes, member, error))
		return false;
	staged.duration = staged.animation.duration();
	if (!durationSupported(body, staged.duration))
		return fail(error, member, "Unsupported stride duration");
	staged.timelineDuration = staged.duration;
	if (body && body->intervals.front().looping && staged.chore.duration() > staged.duration)
		staged.timelineDuration = staged.chore.duration();
	// In these clips the root control stores forward velocity. The game
	// script has already moved the actor by the legal distance.
	SceneInlineVector root;
	if (!staged.animation.sampleRootTranslation(staged.bytes, 0, root) || !(root.z > 0 && root.z <= 100))
		return fail(error, member, "Expected positive forward velocity");
	staged.speed = root.z;
	const Common::Array<CinematicWeight> unmasked;
	if (!measureContacts(staged, store, props, body ? body->weights : unmasked, error))
		return false;
	*this = Common::move(staged);
	return true;
}

bool WalkClock::advance(const WalkCycle &cycle, float delta, float distance, float minRate,
                        float fadeIn, float fadeOut, Common::Array<float> &ages) {
	ages.clear();
	if (!(delta >= 0 && distance >= 0 && minRate >= 0 && fadeIn >= 0 && fadeOut >= 0 &&
	      cycle.duration > 0 && cycle.speed > 0))
		return false;
	if (delta == 0)
		return true;
	if (distance == 0) {
		// Hold the last foot placement through the transition back to idle.
		_weight = fadeOut > 0 ? MAX(0.f, _weight - delta / fadeOut) : 0.f;
		if (_weight == 0) {
			_phase = 0;
			_timelineTime = 0;
		}
		return true;
	}
	const double advance = MAX(double(distance) / cycle.speed, double(delta) * minRate) / cycle.duration;
	if (!(advance > 0 && advance <= 8) || cycle.contacts.size() > 8)
		return false;
	const double end = _phase + advance;
	for (uint i = 0; i <= uint(end); ++i) {
		for (float contact : cycle.contacts) {
			const double crossing = i + double(contact);
			if (_phase < crossing && crossing <= end)
				ages.push_back((end - crossing) * delta / advance);
		}
	}
	_phase = end - floor(end);
	if (cycle.hasLayeredTimeline())
		_timelineTime = fmod(_timelineTime + advance * cycle.duration, cycle.timelineDuration);
	else
		_timelineTime = _phase * cycle.duration;
	_weight = fadeIn > 0 ? MIN(1.f, _weight + delta / fadeIn) : 1.f;
	return true;
}

} // End of namespace Telltale
