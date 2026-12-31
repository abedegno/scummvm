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
#include "common/textconsole.h"
#include "telltale/preferences.h"
#include "telltale/script_scheduler.h"
#include "telltale/world_motion.h"
#include "telltale/world_texture.h"

namespace Telltale {
namespace {

const uint64 kSkeleton = 0xdc650330e90184d5ULL;
const uint64 kIdleFace = CinematicChannel::kIdleFace;
const uint64 kMesh = 0x7adb4e5a5b3636aaULL;
const uint64 kIdle = CinematicChannel::kIdle;
const uint64 kContribution = 0x9bd341586e7fb5f6ULL;
const uint64 kPhonemeTable = 0x1641e320e6ab658dULL;
const uint64 kLipSync = 0x03a705213e7cb2a7ULL;
const uint64 kStyle = 0x3a19c2cc84e6a163ULL;
const uint64 kExpression = 0x16637976bee9313dULL;
const uint64 kAxisScale = 0x8535a38d15763109ULL;
const uint64 kPosition = 0xa1fb3b4404d8c439ULL;
const uint64 kRotation = 0x53f29be330d2d613ULL;
const uint64 kTransform = 0xe469742866da9111ULL;
const uint kByteLimit = 64u * 1024u * 1024u;
const int kIdlePriority = -1000000;

bool fail(Diagnostic &error, const Common::String &name, const char *message) {
	error.code = "world_motion";
	error.detail = message;
	error.resource = name;
	return false;
}

bool aimsJoint(const Common::Array<CinematicWeight> &weights, bool head) {
	for (const auto &mask : weights) {
		if (mask.value <= 0)
			continue;
		if (head && (mask.name.equalsIgnoreCase("AG_Head") || mask.name.equalsIgnoreCase("AG_Neck")))
			return true;
		if (!head && mask.name.equalsIgnoreCase("AG_Eyes"))
			return true;
	}
	return false;
}

// A stable order lets later tracks of equal priority override earlier ones.
template<class T>
void sortByPriority(Common::Array<T> &layers) {
	for (uint i = 1; i < layers.size(); ++i)
		for (uint j = i; j && layers[j - 1].priority > layers[j].priority; --j)
			SWAP(layers[j - 1], layers[j]);
}

float loopTime(float seconds, float duration) {
	return duration > 0 ? (float)fmod(seconds, duration) : 0;
}

} // End of anonymous namespace

bool WorldMotion::load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error) {
	if (scene >= scheduler.scenes().size())
		return fail(error, "", "Invalid motion scene");
	_store = &store;
	_scene = scene;
	_bytes = 0;
	_missingLayers.clear();
	_animations.clear();
	_timelines.clear();
	_styles.clear();
	_agents.clear();
	return extend(scheduler, error);
}

bool WorldMotion::extend(const ScriptScheduler &scheduler, Diagnostic &error) {
	if (!_store || _scene >= scheduler.scenes().size())
		return fail(error, "", "Invalid scene for animation");
	const auto &agents = scheduler.scenes()[_scene].definition.agents;
	const uint first = _agents.size();
	if (first > agents.size())
		return fail(error, "", "Scene lost animation agents");
	if (first == agents.size())
		return true;
	_agents.resize(agents.size());
	for (uint i = first; i < agents.size(); ++i) {
		auto &state = _agents[i];
		state.name = agents[i].name;
		const auto *props = scheduler.agentProperties(_scene, i);
		if (!props)
			continue;
		auto found = props->entries.find(kMesh);
		if (found != props->entries.end() && found->_value.type == PropertyValue::kD3DMeshHandle)
			state.mesh = found->_value.string;
		found = props->entries.find(kSkeleton);
		if (found != props->entries.end() && found->_value.type == PropertyValue::kSkeletonHandle)
			state.skeleton = found->_value.string;
	}
	return true;
}

bool WorldMotion::bind(uint agent, const WorldMesh &mesh, Diagnostic &error) {
	if (agent >= _agents.size() || !_store || _agents[agent].skeleton.empty())
		return fail(error, mesh.filename, "Skinned mesh has no skeleton");
	auto &state = _agents[agent];
	if (!state.pose.load(*_store, state.skeleton, mesh, error))
		return false;
	state.bound = true;
	return true;
}

// Some scene edits retain references to clips absent from the archives.
// Skip just that layer for this scene. Invalid names, read errors and
// explicit requests to load a clip still go through the normal checks.
bool WorldMotion::missingLayer(Diagnostic &error) {
	if (error.code != "missing_resource" || _missingLayers.size() >= 128)
		return false;
	warning("Telltale: Missing animation layer %s", error.resource.c_str());
	_missingLayers[error.resource] = true;
	error.clear();
	return true;
}

WorldMotion::Animation *WorldMotion::animation(const Common::String &name, Diagnostic &error) {
	auto found = _animations.find(name);
	if (found != _animations.end())
		return &found->_value;
	if (_animations.size() >= 1024) {
		fail(error, name, "Scene animation limit exceeded");
		return nullptr;
	}
	Animation staged;
	Common::String archive;
	if (!_store->read(Common::Path(name), staged.source, archive, error, MIN(1024u * 1024u, kByteLimit - _bytes)))
		return nullptr;
	_bytes += staged.source.size();
	if (!staged.clip.parse(staged.source, name, error, AnimationClip::kArchiveName)) {
		warning("Telltale: Can't animate %s (%s)", name.c_str(), error.detail.c_str());
		error.clear();
		staged = Animation();
	}
	auto &slot = _animations[name];
	slot = Common::move(staged);
	return &slot;
}

Cinematic *WorldMotion::timeline(const Common::String &name, Diagnostic &error) {
	auto found = _timelines.find(name);
	if (found != _timelines.end())
		return &found->_value;
	ChoreDefinition chore;
	if (!ChoreReader::load(*_store, name, chore, error))
		return nullptr;
	if (_timelines.size() >= 256 || chore.bytes.size() > kByteLimit - _bytes) {
		fail(error, name, "Scene timeline limit exceeded");
		return nullptr;
	}
	_bytes += chore.bytes.size();
	auto &slot = _timelines[name];
	if (!slot.parse(chore, error)) {
		warning("Telltale: Can't play motion %s (%s)", name.c_str(), error.detail.c_str());
		error.clear();
	}
	return &slot;
}

// Hold a full-body idle across a gap at the loop boundary. Some start
// late, others play a single pose and end before the chore wraps. Timed
// overlays and fades must still release on their authored intervals.
bool WorldMotion::holdIdlePose(const CinematicResource &resource, float time, float length) {
	if (resource.type != CinematicResource::kAnimation || resource.priority != 1 ||
	    !resource.weights.empty() || resource.intervals.size() != 1)
		return false;
	const auto &span = resource.intervals.front();
	const bool lead = span.looping && time >= 0 && time < span.start && span.start < resource.duration && span.end == length;
	const bool tail = !span.looping && span.start == 0 && span.end == resource.duration && time >= span.end && time < length;
	if (!lead && !tail)
		return false;
	for (const auto &channel : resource.channels) {
		if (channel.property != kContribution)
			continue;
		for (const auto &key : channel.keys)
			if (key.value.components[0] != 1)
				return false;
		return !channel.keys.empty();
	}
	return false;
}

bool WorldMotion::add(uint agent, const Cinematic &clip, uint target, float time, float contribution,
                      int32 priority, uint depth, Diagnostic &error, bool terminalPoseOnly) {
	auto &state = _agents[agent];
	if (depth > 6 || target >= clip.targets().size())
		return fail(error, state.name, "Invalid nested timeline");
	if (state.tracks.size() >= 128)
		return fail(error, state.name, "Too many simultaneous timeline bindings");
	// Nested chores inherit their placement in the parent's mix. A child's
	// internal blocking priority must not outrank the parent's own keys.
	state.tracks.push_back({&clip, target, time, contribution, priority});
	const auto &binding = clip.targets()[target];
	// Authored exchanges use "nothing" to keep an actor in scene-root space
	// while its choreography temporarily detaches it from its scene parent.
	if (!terminalPoseOnly && !binding.parent.empty() && !binding.parent.equalsIgnoreCase("nothing") &&
	    (state.parent < 0 || priority >= state.parentPriority)) {
		uint parent = findAgent(binding.parent);
		// Reused actions can name the mesh root as the parent even
		// though the scene has several instances of that mesh.
		if (parent == _agents.size() && binding.parent.equalsIgnoreCase(binding.joint)) {
			const Common::String mesh = binding.parent + ".d3dmesh";
			for (const auto &participant : clip.targets()) {
				const uint candidate = findAgent(participant.name);
				if (candidate == agent || candidate == _agents.size() || !_agents[candidate].mesh.equalsIgnoreCase(mesh))
					continue;
				if (parent != _agents.size())
					return fail(error, binding.name, "Ambiguous animation parent");
				parent = candidate;
			}
		}
		if (parent == _agents.size())
			return fail(error, binding.name, "Missing animation parent");
		state.parent = parent;
		state.parentPriority = priority;
		state.attachment = &binding;
		// Unskinned parents may name the mesh root as their only joint.
		state.parentJoint = _agents[parent].bound && !binding.joint.empty()
			? Preferences::hash(binding.joint.c_str(), binding.joint.size()) : 0;
	}
	for (uint index : binding.resources) {
		if (terminalPoseOnly && !clip.terminalAnimation(index))
			continue;
		if (++_work > 16384)
			return fail(error, state.name, "Motion sample limit exceeded");
		const auto &resource = clip.resources()[index];
		const bool lookAt = resource.type == CinematicResource::kProcedural;
		const bool blocking = resource.type == CinematicResource::kInline && resource.flags == 16;
		if (!lookAt && !blocking && resource.type != CinematicResource::kAnimation && resource.type != CinematicResource::kChore)
			continue;
		float seconds = 0;
		float sampleTime = time;
		if (terminalPoseOnly && !clip.terminalPoseTime(index, sampleTime))
			continue;
		if (lookAt) {
			if (!state.bound || !clip.activeInterval(index, sampleTime))
				continue;
		} else if (!blocking && !clip.localTime(index, sampleTime, seconds)) {
			const bool holdIdle = !depth && priority == kIdlePriority && state.bound &&
			                      holdIdlePose(resource, sampleTime, clip.duration());
			const bool holdController = priority != kIdlePriority && time >= clip.duration() &&
			                            (clip.heldAnimation() == &resource || clip.terminalAnimation(index));
			if (!holdIdle && !holdController)
				continue;
			const auto &span = resource.intervals.front();
			MenuValue value;
			if (!clip.sampleResource(index, CinematicChannel::kTime, sampleTime < span.start ? span.start : span.end, value))
				continue;
			seconds = value.components[0] * resource.duration;
		}
		MenuValue strength;
		float amount = contribution;
		if (clip.sampleResource(index, kContribution, sampleTime, strength))
			amount *= CLIP(strength.components[0], 0.0f, 1.0f);
		if (amount <= 0)
			continue;
		const int rank = priority + (int)resource.priority;
		if (blocking) {
			// A light may carry a contribution channel without either pose channel.
			if (resource.channels.size() == 1)
				continue;
			if (state.layers.size() >= 128)
				return fail(error, state.name, "Too many animation layers");
			state.layers.emplace_back();
			auto &layer = state.layers.back();
			layer.blocking = &clip;
			layer.resource = index;
			layer.time = time;
			layer.contribution = amount;
			layer.priority = depth ? priority : rank;
			continue;
		}
		if (lookAt) {
			if (_aims.size() >= 128)
				return fail(error, state.name, "Too many look-at controls");
			_aims.push_back({&resource, agent, amount, rank, Math::Vector3d()});
			continue;
		}
		if (_missingLayers.contains(resource.reference))
			continue;
		if (resource.type == CinematicResource::kChore) {
			const auto *child = timeline(resource.reference, error);
			if (!child && missingLayer(error))
				continue;
			if (!child)
				return false;
			// Each parent binding drives only its own part of a shared chore.
			for (uint i = 0; i < child->targets().size(); ++i) {
				const auto &name = child->targets()[i].name;
				if ((name.equalsIgnoreCase(binding.name) || name.equalsIgnoreCase("default")) &&
				!add(agent, *child, i, seconds, amount, rank, depth + 1, error, terminalPoseOnly))
					return false;
			}
			continue;
		}
		auto *data = animation(resource.reference, error);
		if (!data && missingLayer(error))
			continue;
		if (!data)
			return false;
		if (data->source.empty())
			continue;
		if (state.layers.size() >= 128)
			return fail(error, state.name, "Too many animation layers");
		state.layers.emplace_back();
		auto &layer = state.layers.back();
		layer.clip = &data->clip;
		layer.source = &data->source;
		layer.time = seconds;
		layer.contribution = amount;
		layer.priority = rank;
		layer.weights = &resource.weights;
	}
	return true;
}

bool WorldMotion::acting(uint agent, const Cinematic &clip, uint target, float time, Diagnostic &error) {
	const auto *style = clip.heldKey(target, kStyle, time);
	const auto *expression = clip.heldKey(target, kExpression, time);
	if (!style || !expression || style->time > time || expression->time > time ||
	    style->value.string.empty() || expression->value.string.empty())
		return true;
	const Common::String member = style->value.string + ".style";
	if (!_styles.contains(member)) {
		if (_styles.size() >= 64 || !Internal::isAsciiResourceName(member))
			return fail(error, member, "Invalid or excessive acting styles");
		Common::String archive;
		ByteBuffer source;
		ActingStyle parsed;
		if (!_store->read(Common::Path(member), source, archive, error, MIN(1024u * 1024u, kByteLimit - _bytes)) ||
		    !parsed.parse(source, member, error))
			return false;
		_bytes += source.size();
		_styles[member] = Common::move(parsed);
	}

	Common::String idle;
	if (!_styles[member].idle(expression->value.string, idle))
		return true;
	// Keep scene idles beneath the expression and gestures above it.
	auto &actor = _agents[agent];
	const uint first = actor.tracks.size();
	if (!idleClip(agent, idle, time - MAX(style->time, expression->time), kIdlePriority / 2, error))
		return false;
	// The acting style supplies its own phoneme table. Some expressions
	// deliberately share one, even when they animate different poses.
	for (uint i = first; i < actor.tracks.size(); ++i) {
		const auto &track = actor.tracks[i];
		const auto *table = track.clip->heldKey(track.target, kPhonemeTable, track.seconds);
		if (table)
			actor.styleTable = table->value.string;
	}
	return true;
}

bool WorldMotion::idle(uint agent, const PropertySet &props, uint64 key, float time, Diagnostic &error,
                       const IdleClock &clock) {
	auto it = props.entries.find(key);
	if (it == props.entries.end() || it->_value.type != PropertyValue::kAnimOrChore)
		return true;
	const auto &idle = it->_value;
	return idleClip(agent, idle.string.empty() ? idle.secondary : idle.string, time, kIdlePriority, error, clock);
}

bool WorldMotion::idleClip(uint agent, const Common::String &file, float time, int priority, Diagnostic &error,
                           const IdleClock &clock) {
	if (_missingLayers.contains(file))
		return true;
	auto &state = _agents[agent];
	if (file.hasSuffixIgnoreCase(".anm")) {
		auto *data = animation(file, error);
		if (!data && missingLayer(error))
			return true;
		if (!data)
			return false;
		if (data->source.empty())
			return true;
		state.layers.emplace_back();
		auto &layer = state.layers.back();
		layer.clip = &data->clip;
		layer.source = &data->source;
		layer.priority = priority;
		const float duration = data->clip.duration();
		layer.time = loopTime(clock.elapsed(time, duration), duration);
	} else if (!file.empty()) {
		auto *clip = timeline(file, error);
		if (!clip && missingLayer(error))
			return true;
		if (!clip)
			return false;
		const float t = loopTime(clock.elapsed(time, clip->duration()), clip->duration());
		for (uint i = 0; i < clip->targets().size(); ++i) {
			const auto &target = clip->targets()[i].name;
			// A single-target idle may be reused on several named instances.
			// Multi-actor idles are attached to one owner in the scene.
			uint index = agent;
			if (clip->targets().size() > 1 && !target.equalsIgnoreCase("default")) {
				index = findAgent(target);
				if (index == _agents.size())
					continue;
			}
			if (!add(index, *clip, i, t, 1, priority, 0, error))
				return false;
		}
	}
	return true;
}

bool WorldMotion::apply(State &state, Diagnostic &error) {
	if (state.bound)
		state.pose.reset();
	state.rootWeight = 0;
	state.axisWeight = 0;
	state.axisScale = Math::Vector3d();
	state.fov = 0;
	state.visible = -1;
	sortByPriority(state.tracks);
	sortByPriority(state.layers);
	auto blendRoot = [&](const Math::Vector3d &pos, const Math::Quaternion &rot, float amount) {
		const float weight = state.rootWeight * (1 - amount) + amount;
		if (state.rootWeight == 0) {
			state.root.position = pos;
			state.root.rotation = rot;
		} else {
			const float u = amount / weight;
			state.root.position += (pos - state.root.position) * u;
			state.root.rotation = state.root.rotation.slerpQuat(rot, u).normalize();
		}
		state.rootWeight = weight;
	};
	const Common::Array<CinematicWeight> noMask;
	Common::Array<AnimationPose> joints;
	for (const Layer &layer : state.layers) {
		if (layer.blocking) {
			MenuValue position, rotation;
			if (!layer.blocking->sampleResource(layer.resource, kPosition, layer.time, position) ||
			    !layer.blocking->sampleResource(layer.resource, kRotation, layer.time, rotation))
				return fail(error, state.name, "Incomplete blocking transform");
			const float *p = position.components;
			const float *q = rotation.components;
			blendRoot(Math::Vector3d(p[0], p[1], p[2]), Math::Quaternion(q[0], q[1], q[2], q[3]).normalize(), layer.contribution);
			continue;
		}
		if (!layer.clip->sampleAll(*layer.source, layer.time, joints))
			return fail(error, state.name, "Invalid joint sample");
		SceneInlineVector scale;
		if (layer.clip->sampleAxisScale(*layer.source, layer.time, scale)) {
			const float u = layer.contribution;
			state.axisScale = state.axisScale * (1 - u) + Math::Vector3d(scale.x, scale.y, scale.z) * u;
			state.axisWeight = state.axisWeight * (1 - u) + u;
		}
		bool visible;
		float fov;
		if (layer.clip->sampleVisibility(*layer.source, layer.time, visible))
			state.visible = visible;
		if (layer.clip->sampleFieldOfView(*layer.source, layer.time, fov))
			state.fov = fov;
		uint count = joints.size();
		for (const auto &item : joints) {
			if (item.joint != kTransform)
				continue;
			--count;
			// The model transform may coexist with named bone tracks.
			const auto &q = item.rotation;
			const auto &p = item.position;
			blendRoot(Math::Vector3d(p.x, p.y, p.z), Math::Quaternion(q.x, q.y, q.z, q.w), layer.contribution);
		}
		// Some gestures (e.g. a blink) are reused between character rigs.
		// As with partial matches, only the joints that exist contribute.
		if (count && state.bound && !state.pose.apply(joints, layer.contribution,
		        layer.weights ? *layer.weights : noMask, error, SkeletalPose::kSharedLayer)) {
			error.resource = state.name;
			return false;
		}
	}
	return true;
}

bool WorldMotion::speak(uint agent, const PropertySet &props, const CinematicCue &cue, Diagnostic &error,
                        const LipTrack *inlineLips, float weight) {
	auto &actor = _agents[agent];
	MenuValue active;
	const auto on = props.entries.find(kLipSync);
	if (value(agent, kLipSync, active) ? !active.boolean : (on != props.entries.end() && !on->_value.integer))
		return true;

	// A voice can have a scene position for sound and subtitles but no
	// visible character. There is no mouth to animate in that case.
	if (!actor.bound && actor.mesh.empty() && actor.skeleton.empty())
		return true;
	if (!actor.bound)
		return fail(error, cue.target, "Missing speech skeleton");
	Common::String table = cue.phonemeTable.empty() ? actor.styleTable : cue.phonemeTable;
	if (table.empty()) {
		const auto found = props.entries.find(kPhonemeTable);
		if (found == props.entries.end() || found->_value.type != PropertyValue::kPhonemeTableHandle)
			return fail(error, actor.name, "Missing speech phoneme table");
		table = found->_value.string;
	}
	// Consecutive speech tracks can overlap for the same actor. Keep the
	// two most recent combinations to avoid reloading on every frame.
	uint slot = 0;
	while (slot < ARRAYSIZE(actor.speech)) {
		const auto &line = actor.speech[slot];
		if (line.animation == cue.animation && line.table == table)
			break;
		++slot;
	}
	if (slot == ARRAYSIZE(actor.speech)) {
		slot = 1 - actor.recent;
		auto &line = actor.speech[slot];
		if (inlineLips) {
			if (!line.lips.loadTable(*_store, table, error))
				return false;
		} else {
			CinematicCue resolved = cue;
			resolved.phonemeTable = table;
			if (!line.lips.load(*_store, resolved, error))
				return false;
		}
		line.animation = cue.animation;
		line.table = table;
	}
	actor.recent = slot;
	Common::Array<AnimationPose> joints;
	const auto &lips = actor.speech[slot].lips;
	if (!(inlineLips ? lips.sample(*inlineLips, cue.elapsed, joints, error) : lips.sample(cue.elapsed, joints, error)))
		return false;
	return joints.empty() || actor.pose.apply(joints, weight, {}, error);
}

bool WorldMotion::sample(const ScriptScheduler &scheduler, Diagnostic &error) {
	if (!extend(scheduler, error))
		return false;
	_work = 0;
	_aims.clear();
	for (auto &state : _agents) {
		state.layers.clear();
		state.tracks.clear();
		state.styleTable.clear();
		state.parent = -1;
		state.attachment = nullptr;
		// Effects can have a skeleton solely to anchor attached emitters.
		if (!state.bound && !state.skeleton.empty()) {
			if (!state.pose.load(*_store, state.skeleton, error))
				return false;
			state.bound = true;
		}
	}
	for (uint i = 0; i < _agents.size(); ++i) {
		const auto *props = scheduler.agentProperties(_scene, i);
		if (!props)
			continue;
		if (!idle(i, *props, kIdle, scheduler.scenes()[_scene].elapsed, error, scheduler.idleClock(_scene, i, kIdle)))
			return false;
		// The independent face channel is also used by secondary mesh
		// effects. Changing a body's idle must not restart the face.
		if (props->entries.contains(kMesh) && !scheduler.isAgentHidden(_scene, i) &&
		    !idle(i, *props, kIdleFace, scheduler.scenes()[_scene].elapsed, error, scheduler.idleClock(_scene, i, kIdleFace)))
			return false;
	}
	Common::Array<ScriptScheduler::Motion> active;
	scheduler.motions(_scene, active);
	for (const auto &motion : active) {
		if (motion.agent >= _agents.size())
			return fail(error, "", "Unknown actor in motion");
		if (motion.timeline) {
			if (!motion.terminalPoseOnly && !acting(motion.agent, *motion.timeline, motion.target, motion.time, error))
				return false;
			if (!add(motion.agent, *motion.timeline, motion.target, motion.time,
			         motion.contribution, motion.priority, 0, error, motion.terminalPoseOnly))
				return false;
		} else if (motion.animation) {
			auto &layers = _agents[motion.agent].layers;
			if (layers.size() >= 128)
				return fail(error, _agents[motion.agent].name, "Too many controller layers");
			layers.emplace_back();
			auto &layer = layers.back();
			layer.clip = motion.animation;
			layer.source = motion.bytes;
			layer.time = motion.time;
			layer.contribution = motion.contribution;
			layer.priority = motion.priority;
		}
	}
	for (auto &state : _agents)
		if (!apply(state, error))
			return false;
	// Mouth poses affect only their own joints, after body and expression
	// layers and before the hierarchy is composed into global poses.
	for (uint i = 0; i < _agents.size(); ++i) {
		const auto &actor = _agents[i];
		if (!actor.bound)
			continue;
		auto applyLips = [&](const LipTrack &lips, float time, float weight) {
			if (!lips.active(time))
				return true;
			const auto *props = scheduler.agentProperties(_scene, i);
			if (!props)
				return fail(error, actor.name, "Missing speech actor");
			CinematicCue cue;
			cue.elapsed = time;
			cue.target = actor.name;
			return speak(i, *props, cue, error, &lips, weight);
		};
		// A silent mouth gesture can play as a regular animation, on its
		// own remapped clip clock and without a language or audio resource.
		for (const auto &layer : actor.layers)
			if (layer.clip && !applyLips(layer.clip->lips(), layer.time, layer.contribution))
				return false;
		for (const auto &track : actor.tracks) {
			const auto &target = track.clip->targets()[track.target];
			for (uint index : target.resources)
				if (!applyLips(track.clip->resources()[index].lips, track.seconds, track.contribution))
					return false;
		}
	}
	for (const auto &cue : scheduler.activeCues()) {
		if (cue.type != CinematicCue::kSpeech || cue.animation.empty() || cue.actorScene != _scene)
			continue;
		const auto *props = scheduler.agentProperties(_scene, cue.actor);
		if (cue.actor >= _agents.size() || !props)
			return fail(error, cue.target, "Missing speech actor");
		if (!speak(cue.actor, *props, cue, error))
			return false;
	}
	for (auto &state : _agents)
		if (state.bound && !state.pose.finish(error))
			return false;
	return aim(scheduler, error);
}

bool WorldMotion::aim(const ScriptScheduler &scheduler, Diagnostic &error) {
	// Resolve all destinations from the same body poses. Two actors may
	// be looking at one another or carrying one another on a joint.
	for (auto &item : _aims) {
		const auto &resource = *item.resource;
		const auto &actor = _agents[item.agent];
		const auto &offset = resource.lookAtOffset;
		item.point.set(offset.x, offset.y, offset.z);
		const Common::String markerName = "obj_lookAt" + actor.name;
		if (resource.lookAt.equalsIgnoreCase(markerName)) {
			// The walk animator owns this local marker. A chore can move
			// the marker independently of the scene's visible agents.
			MenuValue marker;
			bool sampled = false;
			for (uint i = actor.tracks.size(); !sampled && i; --i) {
				const auto &track = actor.tracks[i - 1];
				sampled = track.clip->sample(markerName, 0xa1fb3b4404d8c439ULL, track.seconds, marker);
			}
			if (sampled) {
				const float *v = marker.components;
				item.point += Math::Vector3d(v[0], v[1], v[2]);
			} else {
				const auto *props = scheduler.agentProperties(_scene, item.agent);
				const uint64 eyePosition = 0x922ccd41e44b5439ULL;
				if (!props || !props->entries.contains(eyePosition)) {
					item.amount = 0;
					continue;
				}
				const auto &v = props->entries[eyePosition];
				if (v.type != PropertyValue::kVector3)
					return fail(error, actor.name, "Invalid eye look-at position");
				item.point += Math::Vector3d(v.components[0], v.components[1], v.components[2]);
			}
			continue;
		}
		uint target = findAgent(resource.lookAt);
		if (target == _agents.size()) {
			// A reused clip may reference an actor absent from this scene.
			item.amount = 0;
			continue;
		}
		AgentPose origin, dest, anchor;
		if (!scheduler.worldPose(_scene, item.agent, origin, error, this) ||
		    !scheduler.worldPose(_scene, target, dest, error, this))
			return false;
		const auto &name = resource.lookAtTargetJoint;
		const bool defaultJoint = !resource.hasLookAtTargetJoint || name.equalsIgnoreCase("LookHere");
		if (defaultJoint && target != item.agent) {
			// The character skeletons do not have a separate LookHere bone.
			if (joint(target, Preferences::hash("head", 4), anchor))
				item.point += anchor.position;
		} else if (!defaultJoint && !name.empty() && joint(target, Preferences::hash(name.c_str(), name.size()), anchor)) {
			anchor.rotation.transform(item.point);
			item.point += anchor.position;
		}
		dest.rotation.transform(item.point);
		item.point += dest.position - origin.position;
		origin.rotation.inverse().transform(item.point);
	}

	// The eye axes depend on the adjusted head. Within each group retain
	// file order for equal priorities, as with the other pose layers.
	sortByPriority(_aims);
	for (int pass = 0; pass < 2; ++pass) {
		for (const auto &item : _aims) {
			const auto &r = *item.resource;
			const bool head = r.lookAtSourceJoint.empty() || r.lookAtSourceJoint.equalsIgnoreCase("head");
			if (!item.amount || head != (pass == 0))
				continue;
			auto &actor = _agents[item.agent];
			// The hierarchy must already be composed to resolve an aim.
			// Retain higher-priority gestures on this particular joint.
			const auto &source = r.lookAtSourceJoint;
			const uint64 bone = head ? Preferences::hash("head", 4) : Preferences::hash(source.c_str(), source.size());
			float amount = item.amount;
			for (const auto &layer : actor.layers) {
				if (!amount || !layer.clip || layer.priority <= item.priority || !layer.weights || !aimsJoint(*layer.weights, head))
					continue;
				for (const auto &channel : layer.clip->channels()) {
					if (channel.joint != bone)
						continue;
					const float weight = actor.pose.jointWeight(bone, *layer.weights);
					amount *= 1 - layer.contribution * weight;
					break;
				}
			}
			if (!actor.pose.lookAt(source, item.point, r.lookAtParameters, amount, error)) {
				error.resource = actor.name;
				return false;
			}
		}
	}
	return true;
}

uint WorldMotion::findAgent(const Common::String &name) const {
	uint index = 0;
	while (index < _agents.size() && !_agents[index].name.equalsIgnoreCase(name))
		++index;
	return index;
}

bool WorldMotion::texture(uint agent, uint64 source, WorldTexture &out) const {
	if (agent >= _agents.size())
		return false;
	WorldTexture staged;
	bool sampled = false;
	for (const auto &track : _agents[agent].tracks)
		sampled |= staged.layer(*track.clip, track.target, source, track.seconds);
	if (sampled)
		out = Common::move(staged);
	return sampled;
}

bool WorldMotion::value(uint agent, uint64 key, MenuValue &out, float *coverage) const {
	if (agent >= _agents.size())
		return false;
	const auto &tracks = _agents[agent].tracks;
	float weight = 0;
	// Work from the highest priority down. Fully opaque properties, the
	// common case, need no reads from lower-priority tracks.
	for (uint i = tracks.size(); i && weight < 1; --i) {
		const auto &track = tracks[i - 1];
		const auto &target = track.clip->targets()[track.target];
		MenuValue sample;
		if (track.contribution <= 0 || !track.clip->sample(target.name, key, track.seconds, sample))
			continue;
		const float amount = (1 - weight) * track.contribution;
		if (weight == 0) {
			out = sample;
			if (out.type != MenuValue::kFloat && out.type != MenuValue::kColor && out.type != MenuValue::kVector) {
				weight = 1;
				break;
			}
		} else {
			if (sample.type != out.type)
				continue;
			const float u = amount / (weight + amount);
			for (uint j = 0; j < 4; ++j)
				out.components[j] += (sample.components[j] - out.components[j]) * u;
		}
		weight += amount;
	}
	if (coverage)
		*coverage = weight;
	return weight > 0;
}

Math::Vector3d WorldMotion::vector(uint agent, uint64 key, const Math::Vector3d &fallback) const {
	Math::Vector3d base = fallback;
	if (key == kAxisScale && agent < _agents.size()) {
		const auto &state = _agents[agent];
		base = state.axisScale + base * (1 - state.axisWeight);
	}
	MenuValue v;
	float weight;
	if (!value(agent, key, v, &weight) || (v.type != MenuValue::kColor && v.type != MenuValue::kVector))
		return base;
	const Math::Vector3d sample(v.components[0], v.components[1], v.components[2]);
	return sample * weight + base * (1 - weight);
}

float WorldMotion::scalar(uint agent, uint64 key, float fallback) const {
	if (key == 0x284a26cda9e45d2dULL && agent < _agents.size() && _agents[agent].fov > 0)
		return _agents[agent].fov;
	MenuValue v;
	float weight;
	if (!value(agent, key, v, &weight) || v.type != MenuValue::kFloat)
		return fallback;
	if (key == 0xf8407c48dbd6b349ULL && fallback < 0)
		fallback = 1; // No constant alpha means full opacity.
	return v.components[0] * weight + fallback * (1 - weight);
}

bool WorldMotion::visible(uint agent, bool fallback) const {
	if (agent < _agents.size() && _agents[agent].visible >= 0)
		return _agents[agent].visible != 0;
	MenuValue v;
	return value(agent, 0x9c3c5c9dcb9e790eULL, v) && v.type == MenuValue::kBool ? v.boolean : fallback;
}

bool WorldMotion::attachment(uint agent, int &parent, uint64 &joint) const {
	if (agent >= _agents.size() || _agents[agent].parent < 0)
		return false;
	parent = _agents[agent].parent;
	joint = _agents[agent].parentJoint;
	return true;
}

void WorldMotion::local(uint agent, AgentPose &pose) const {
	if (agent >= _agents.size())
		return;
	const auto &state = _agents[agent];
	if (state.attachment) {
		const auto &p = state.attachment->offset;
		const auto &q = state.attachment->rotation;
		// Visibility and material controls can accompany an explicit
		// attachment pose. An animated slot with no offset keeps its base.
		if (state.attachment->resources.empty() || p.x || p.y || p.z || q.x || q.y || q.z) {
			pose.position.set(p.x, p.y, p.z);
			pose.rotation = Math::Quaternion(q.x, q.y, q.z, q.w).normalize();
		}
	}
	if (state.rootWeight > 0) {
		pose.position += (state.root.position - pose.position) * state.rootWeight;
		pose.rotation = pose.rotation.slerpQuat(state.root.rotation, state.rootWeight).normalize();
	}
}

bool WorldMotion::joint(uint agent, uint64 symbol, AgentPose &pose) const {
	if (agent >= _agents.size())
		return false;
	const auto &state = _agents[agent];
	if (state.bound)
		return state.pose.joint(symbol, pose);
	return false;
}

bool WorldMotion::skin(uint agent, const WorldMesh &mesh, Common::Array<WorldVertex> &out, Diagnostic &error) const {
	if (agent >= _agents.size() || !_agents[agent].bound)
		return fail(error, mesh.filename, "No bound skeleton");
	return _agents[agent].pose.skin(mesh, out, error);
}

} // End of namespace Telltale
