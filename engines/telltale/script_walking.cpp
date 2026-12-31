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

#include "common/debug.h"
#include "telltale/script_scheduler.h"

namespace Telltale {
namespace {

const uint64 kForward = 0x5204a0ae17d2876dULL;
const uint64 kFadeIn = 0x588792d23403d407ULL;
const uint64 kFadeOut = 0x06e0034d53425466ULL;
const uint64 kClamp = 0x60af29a487ccd138ULL;
const uint64 kMinimum = 0x5bccad114a9e5fc5ULL;
const uint64 kSounds = 0xc4a82f085b98f554ULL;
const uint64 kVolume = 0x31c5146fa2639975ULL;

float scalar(const PropertySet &props, uint64 key, float fallback = 0) {
	const auto it = props.entries.find(key);
	return it != props.entries.end() && it->_value.type == PropertyValue::kFloat ? it->_value.components[0] : fallback;
}

bool walkError(Diagnostic &error, const Common::String &file, const char *reason) {
	error.code = "walk";
	error.resource = file;
	error.detail = reason;
	return false;
}

} // End of anonymous namespace

bool ScriptScheduler::startStride(AgentObject &actor, Diagnostic &error) {
	const auto source = actor.properties.entries.find(kForward);
	if (source == actor.properties.entries.end() || source->_value.type != PropertyValue::kAnimOrChore)
		return walkError(error, _scenes[actor.scene].name, "Missing forward walk animation");
	const auto &handle = source->_value;
	const auto &file = handle.string.empty() ? handle.secondary : handle.string;
	if (actor.cycle && actor.cycle->file == file)
		return true;
	if (actor.cycle)
		actor.walk.resetTimeline();
	// The same resource can have different foot nodes on different actors.
	for (const auto &asset : _walks) {
		if (asset.owner == &actor && asset.cycle.file == file) {
			actor.cycle = &asset.cycle;
			return true;
		}
	}
	if (!_resources || file.empty() || _walks.size() >= 16)
		return walkError(error, file, "Missing or excessive walking resources");
	WalkAsset asset;
	asset.owner = &actor;
	if (!asset.cycle.load(*_resources, file, actor.properties, error))
		return false;
	_walks.push_back(Common::move(asset));
	actor.cycle = &_walks.back().cycle;
	return true;
}

bool ScriptScheduler::footstep(AgentObject &actor, float age, Diagnostic &error) {
	const auto &props = actor.properties;
	const float volume = scalar(props, kVolume, 1);
	const auto sound = props.entries.find(kSounds);
	if (volume == 0 || sound == props.entries.end())
		return true;
	if (sound->_value.type != PropertyValue::kSoundArray || !(volume >= 0 && volume <= 4))
		return walkError(error, actor.cycle->file, "Invalid footstep sound properties");
	const auto &members = sound->_value.strings;
	if (members.empty())
		return true;
	// Rotate through the authored variants without consuming the Lua RNG.
	const auto &member = members[actor.stepIndex++ % members.size()];
	if (!_stepLengths.contains(member)) {
		if (_stepLengths.size() >= 128)
			return walkError(error, member, "Too many footstep sounds");
		AmbientSound data;
		if (!SoundReader::load(*_resources, member, data, error))
			return false;
		_stepLengths[member] = data.duration;
	}
	const float duration = _stepLengths[member];
	if (age >= duration)
		return true;
	if (_footsteps.size() >= 32)
		return walkError(error, member, "Too many overlapping footsteps");
	_footsteps.emplace_back();
	auto &cue = _footsteps.back();
	cue.actorScene = actor.scene;
	cue.actor = actor.agent;
	cue.playback = 0xb0000000U | (++_nextFootstep & 0x0fffffffU);
	cue.id = 1;
	cue.member = member;
	cue.start = _scenes[actor.scene].elapsed - age;
	cue.end = cue.start + duration;
	cue.gain = volume;
	debug(2, "Telltale footstep %s %s", _scenes[actor.scene].definition.agents[actor.agent].name.c_str(), member.c_str());
	return true;
}

bool ScriptScheduler::updateWalking(Diagnostic &error) {
	Common::Array<float> ages;
	for (auto &actor : _agentObjects) {
		if (!actor.cycle && !actor.distance)
			continue;
		const auto &scene = _scenes[actor.scene];
		if (!scene.active || !scene.world || actor.lastWalk == scene.elapsed)
			continue;
		const float distance = actor.distance;
		actor.distance = 0;
		if (distance > 0) {
			++actor.poseEpoch;
			if (!startStride(actor, error))
				return false;
		}
		const auto &props = actor.properties;
		const auto clamp = props.entries.find(kClamp);
		const bool enabled = clamp != props.entries.end() && clamp->_value.type == PropertyValue::kBool && clamp->_value.integer;
		const float rate = enabled ? scalar(props, kMinimum) : 0;
		const uint last = (_frameIndex + ARRAYSIZE(_frameTimes) - 1) % ARRAYSIZE(_frameTimes);
		const float delta = actor.lastWalk >= 0 ? scene.elapsed - actor.lastWalk :
		                    _frameCount ? _frameTimes[last] * scene.timeScale : 0;
		actor.lastWalk = scene.elapsed;
		if (!actor.walk.advance(*actor.cycle, delta, distance, rate, scalar(props, kFadeIn), scalar(props, kFadeOut), ages))
			return walkError(error, actor.cycle->file, "Invalid walking distance, blend or rate");
		for (float age : ages)
			if (!footstep(actor, age, error))
				return false;
		if (actor.walk.weight() == 0) {
			actor.cycle = nullptr;
			actor.lastWalk = -1;
		}
	}
	for (uint i = 0; i < _footsteps.size();) {
		auto &cue = _footsteps[i];
		const auto &scene = _scenes[cue.actorScene];
		if (!scene.active || scene.elapsed >= cue.end) {
			_footsteps.remove_at(i);
			continue;
		}
		if (_activeCues.size() >= 256)
			return walkError(error, cue.member, "Too many active sounds");
		cue.age = cue.elapsed = scene.elapsed - cue.start;
		cue.speed = scene.timeScale;
		_activeCues.push_back(cue);
		++i;
	}
	return true;
}

} // End of namespace Telltale
