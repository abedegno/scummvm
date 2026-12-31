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


#include "telltale/script_scheduler.h"
#include "telltale/lua50/lauxlib.h"

namespace Telltale {

using namespace Lua50;

namespace {

bool finiteNumber(lua_State *state, int slot, float &value) {
	if (lua_type(state, slot) != LUA_TNUMBER)
		return false;
	value = lua_tonumber(state, slot);
	uint32 bits;
	memcpy(&bits, &value, sizeof(bits));
	return (bits & 0x7f800000) != 0x7f800000;
}

} // End of anonymous namespace

IdleClock ScriptScheduler::idleClock(uint scene, uint agent, uint64 key) const {
	const auto *object = existingAgent(scene, agent);
	if (!object)
		return IdleClock();
	return key == CinematicChannel::kIdleFace ? object->faceIdleClock : object->idleClock;
}

void ScriptScheduler::motions(uint scene, Common::Array<Motion> &out) const {
	out.clear();
	Common::HashMap<Common::String, const ControllerObject *, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> latestHeld;
	for (const auto &controller : _controllers) {
		const auto *resource = controller.timeline.clip.heldAnimation();
		if (resource && controller.timeline.bindings.size() == 1) {
			const auto &object = *controller.timeline.bindings.front().object;
			if (object.scene == scene) {
				const Common::String key = Common::String::format("%u:%u:%s", object.scene, object.agent, resource->reference.c_str());
				latestHeld[key] = &controller;
			}
		}
	}
	auto add = [&](const Timeline &timeline, float time, int priority, float contribution, bool terminalPoseOnly, uint onlyTarget) {
		for (const auto &bind : timeline.bindings) {
			if (bind.object->scene != scene || (onlyTarget != 0xffffffff && bind.target != onlyTarget))
				continue;
			out.emplace_back();
			auto &motion = out.back();
			motion.agent = bind.object->agent;
			motion.target = bind.target;
			motion.timeline = &timeline.clip;
			// A retained endpoint is a fallback beneath authored idles and walking.
			motion.priority = terminalPoseOnly ? -2000000 : priority;
			motion.time = time;
			motion.contribution = contribution;
			motion.terminalPoseOnly = terminalPoseOnly;
		}
	};
	// Above an actor's base idle and below expressions and explicit chores.
	for (const auto &object : _agentObjects) {
		if (object.scene != scene || !object.cycle || object.walk.weight() <= 0)
			continue;
		const auto &cycle = *object.cycle;
		out.emplace_back();
		auto &motion = out.back();
		motion.agent = object.agent;
		motion.time = cycle.hasLayeredTimeline() ? object.walk.timelineTime() :
		              object.walk.phase() * cycle.duration;
		motion.contribution = object.walk.weight();
		motion.priority = -750000;
		if (!cycle.chore.targets().empty()) {
			motion.timeline = &cycle.chore;
		} else {
			motion.animation = &cycle.animation;
			motion.bytes = &cycle.bytes;
		}
	}
	for (const auto &dialog : _dialogs)
		if (dialog.started && !dialog.cancelled)
			add(dialog.timeline, dialog.elapsed, 0, 1, false, 0xffffffff);
	for (const auto &entry : _terminalPoses) {
		const auto &pose = entry._value;
		if (pose.scene != scene || pose.target >= pose.clip.targets().size())
			continue;
		const AgentObject *object = existingAgent(scene, pose.agent);
		if (!object || object->poseEpoch != pose.poseEpoch)
			continue;
		out.emplace_back();
		auto &motion = out.back();
		motion.agent = pose.agent;
		motion.target = pose.target;
		motion.timeline = &pose.clip;
		motion.time = pose.clip.duration();
		motion.priority = -2000000;
		motion.terminalPoseOnly = true;
	}
	for (const auto &controller : _controllers) {
		if (controller.stopped || controller.contribution <= 0)
			continue;
		if (controller.time < controller.length && !controller.timeline.bindings.empty()) {
			add(controller.timeline, controller.time, controller.priority, controller.contribution, false, 0xffffffff);
		} else if (controller.time >= controller.length && !controller.timeline.bindings.empty()) {
			if (const auto *resource = controller.timeline.clip.heldAnimation()) {
				if (controller.timeline.bindings.size() != 1 || controller.timeline.bindings.front().object->scene != scene)
					continue;
				const auto &object = *controller.timeline.bindings.front().object;
				const Common::String key = Common::String::format("%u:%u:%s", object.scene, object.agent, resource->reference.c_str());
				const auto newest = latestHeld.find(key);
				if (newest != latestHeld.end() && newest->_value == &controller)
					add(controller.timeline, controller.length, controller.priority, controller.contribution, false, 0xffffffff);
			} else {
				for (const auto &binding : controller.timeline.bindings) {
					const auto &object = *binding.object;
					if (object.scene != scene || binding.poseEpoch != object.poseEpoch)
						continue;
					if (controller.timeline.clip.targetHasPose(binding.target)) {
						bool terminalPose = false;
						for (uint index : controller.timeline.clip.targets()[binding.target].resources)
							terminalPose |= controller.timeline.clip.terminalAnimation(index);
						if (terminalPose)
							add(controller.timeline, controller.timeline.clip.duration(), controller.priority,
							    controller.contribution, true, binding.target);
					}
				}
			}
		} else if (controller.time < controller.length && controller.targetScene == scene && !controller.animationName.empty()) {
			out.emplace_back();
			auto &motion = out.back();
			motion.agent = controller.targetAgent;
			motion.priority = controller.priority;
			motion.time = controller.time;
			motion.contribution = controller.contribution;
			motion.animation = &controller.animation;
			motion.bytes = &controller.animationData;
		}
	}
}

int ScriptScheduler::playAnimation(State *state) {
	auto &scheduler = owner(state);
	float priority;
	if (lua_gettop(state) != 3 || lua_type(state, 2) != LUA_TSTRING || !lua_strlen(state, 2) ||
			lua_strlen(state, 2) > 255 || !finiteNumber(state, 3, priority) ||
			priority < 0 || priority > 100000 || priority != (uint)priority)
		return luaL_error(state, "PlayAnimation expects an agent, animation filename and priority");
	auto *object = scheduler.argumentAgent(state);
	if (!object || !scheduler._resources || scheduler._controllers.size() >= kMaxControllers)
		return luaL_error(state, "Invalid animation target or controller limit reached");

	// Load and index the whole clip before exposing the controller to the guest.
	lua_pushcfunction(state, pushControllerTable);
	char message[256] = {};
	ControllerObject *controller = nullptr;
	{
		Common::String name(lua_tostring(state, 2), lua_strlen(state, 2));
		Diagnostic error;
		Common::String archive;
		ByteBuffer bytes;
		AnimationClip clip;
		if (!name.contains('.') && name.size() <= 251)
			name += ".anm";
		if (!Internal::isAsciiResourceName(name) || !name.hasSuffixIgnoreCase(".anm")) {
			Common::strlcpy(message, "Invalid animation filename", sizeof(message));
		} else if (!scheduler._resources->read(Common::Path(name), bytes, archive, error, 1024 * 1024) ||
				!clip.parse(bytes, name, error, AnimationClip::kArchiveName)) {
			Common::sprintf_s(message, "%s: %s", name.c_str(), error.detail.c_str());
		} else if (bytes.size() > scheduler._controllerByteLimit ||
				scheduler._controllerRetainedBytes > scheduler._controllerByteLimit - bytes.size()) {
			Common::strlcpy(message, "Animation controller byte limit reached", sizeof(message));
		} else {
			scheduler._controllers.emplace_back();
			controller = &scheduler._controllers.back();
			controller->animationName = name;
			controller->animationData = Common::move(bytes);
			controller->animation = Common::move(clip);
			controller->length = controller->animation.duration();
			controller->targetScene = object->scene;
			controller->targetAgent = object->agent;
			controller->priority = (uint)priority;
			++object->poseEpoch;
		}
	}
	if (!controller)
		return luaL_error(state, "PlayAnimation: %s", message);
	lua_pushlightuserdata(state, controller);
	if (lua_pcall(state, 1, 1, 0)) {
		scheduler._controllers.pop_back();
		return lua_error(state);
	}
	controller->handle = lua_topointer(state, -1);
	scheduler._controllerRetainedBytes += controller->animationData.size();
	return 1;
}

int ScriptScheduler::controllerGetTime(State *state) {
	if (auto *track = lua_gettop(state) == 1 ? owner(state).soundController(state) : nullptr) {
		lua_pushnumber(state, track->position);
		return 1;
	}
	auto *controller = lua_gettop(state) == 1 ? owner(state).rootedController(state) : nullptr;
	if (!controller)
		return luaL_error(state, "ControllerGetTime expects an active controller");
	lua_pushnumber(state, controller->time);
	return 1;
}

int ScriptScheduler::controllerGetContribution(State *state) {
	if (auto *track = lua_gettop(state) == 1 ? owner(state).soundController(state) : nullptr) {
		lua_pushnumber(state, track->volume);
		return 1;
	}
	auto *controller = lua_gettop(state) == 1 ? owner(state).rootedController(state) : nullptr;
	if (!controller)
		return luaL_error(state, "ControllerGetContribution expects an active controller");
	lua_pushnumber(state, controller->contribution);
	return 1;
}

int ScriptScheduler::controllerFadeTo(State *state) {
	auto &scheduler = owner(state);
	float duration, to;
	const int count = lua_gettop(state);
	if ((count != 3 && (count != 4 || lua_type(state, 4) != LUA_TBOOLEAN)) ||
			!finiteNumber(state, 2, duration) || !finiteNumber(state, 3, to) ||
			duration < 0 || duration > 3600 || to < 0 || to > 1)
		return luaL_error(state, "ControllerFadeTo expects controller, duration and contribution");
	if (auto *track = scheduler.soundController(state)) {
		const bool pause = count == 4 && lua_toboolean(state, 4);
		track->fade(duration, to, pause ? SoundPlayback::kPause : SoundPlayback::kContinue);
		return 0;
	}
	auto *controller = count == 3 ? scheduler.rootedController(state) : nullptr;
	if (!controller)
		return luaL_error(state, "Expected an active animation controller");
	const float from = controller->contribution;
	controller->fade(scheduler._time, duration, from, to);
	return 0;
}

} // End of namespace Telltale
