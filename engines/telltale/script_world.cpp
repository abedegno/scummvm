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


#include "telltale/agent_pose.h"
#include "telltale/script_scheduler.h"
#include "telltale/world_mesh.h"
#include "telltale/lua50/lauxlib.h"

namespace Telltale {

using namespace Lua50;

namespace {

bool worldError(Diagnostic &error, const Common::String &resource, const char *detail) {
	error.code = "scene.world";
	error.resource = resource;
	error.detail = detail;
	return false;
}

const PropertyValue *property(const PropertySet &props, const char *key, PropertyValue::Type type) {
	const auto it = props.entries.find(Preferences::hash(key, strlen(key)));
	return it != props.entries.end() && it->_value.type == type ? &it->_value : nullptr;
}

bool inherits(const PropertySet &props, const char *name) {
	for (const auto &source : props.sources)
		if (source.equalsIgnoreCase(name))
			return true;
	return false;
}

void copyVector(SceneInlineVector &vector, const PropertyValue &value) {
	vector.x = value.components[0];
	vector.y = value.components[1];
	vector.z = value.components[2];
}

enum WorldOperation {
	kAgents, kNames, kCurrent, kRegister, kPush, kPop, kSettle, kDelay, kActiveNames, kActivate, kBottom
};

} // End of anonymous namespace

char ScriptScheduler::worldFactoryKey;

void ScriptScheduler::installWorld(State *state) {
	lua_pushlightuserdata(state, &worldFactoryKey);
	lua_pushvalue(state, 1);
	lua_pushcclosure(state, pushWorldEvent, 1);
	lua_rawset(state, LUA_REGISTRYINDEX);
	const luaL_reg bindings[] = {
		{"SceneGetAgents", sceneAgents}, {"SceneGetAgentNames", sceneAgents},
		{"SceneGetCamera", sceneCamera}, {"SceneAddOnCameraChangeCallback", sceneCameraCallback},
		{"CameraPush", cameraControl}, {"CameraPop", cameraControl},
		{"CameraSettle", cameraControl}, {"RenderDelay", renderDelay},
		{"SceneGetActiveSceneNames", sceneGetActiveSceneNames}, {"CameraActivate", cameraControl},
		{"SceneGetBottomScene", sceneBottom}
	};
	for (uint i = 0; i < ARRAYSIZE(bindings); ++i) {
		lua_pushvalue(state, 1);
		lua_pushnumber(state, i);
		lua_pushcclosure(state, bindings[i].func, 2);
		lua_setglobal(state, bindings[i].name);
	}
}

int ScriptScheduler::meshGetDiffuseTexture(State *state) {
	if (lua_gettop(state) != 1 || !lua_istable(state, 1))
		return luaL_error(state, "MeshGetDiffuseTexture expects a mesh handle");

	// Recover the name from the private intern table. The script can
	// overwrite or copy the public __ScriptObject field.
	lua_pushlightuserdata(state, &meshHandleMapKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	lua_pushnil(state);
	while (lua_next(state, -2)) {
		if (lua_rawequal(state, 1, -1)) {
			char texture[256] = {};
			{
				WorldMesh mesh;
				Diagnostic error;
				if (mesh.load(*owner(state)._resources, lua_tostring(state, -2), error, WorldMesh::kDisplay) &&
				    !mesh.batches.empty())
					Common::strlcpy(texture, mesh.batches.front().textures[0].c_str(), sizeof(texture));
			}
			if (!texture[0])
				return luaL_error(state, "Missing mesh or diffuse material");
			lua_pushstring(state, texture);
			return 1;
		}
		lua_pop(state, 1);
	}
	return luaL_error(state, "Invalid mesh handle");
}

int ScriptScheduler::frameTime(State *state) {
	const auto &s = owner(state);
	const uint index = (s._frameIndex + ARRAYSIZE(s._frameTimes) - 1) % ARRAYSIZE(s._frameTimes);
	lua_pushnumber(state, s._frameCount ? s._frameTimes[index] : 0);
	return 1;
}

int ScriptScheduler::averageFrameTime(State *state) {
	const auto &s = owner(state);
	double sum = 0;
	for (uint i = 0; i < s._frameCount; ++i)
		sum += s._frameTimes[i];
	lua_pushnumber(state, s._frameCount ? sum / s._frameCount : 0);
	return 1;
}

int ScriptScheduler::renderSetSelectable(State *state) {
	auto &scheduler = owner(state);
	auto *object = lua_gettop(state) == 2 && lua_type(state, 2) == LUA_TBOOLEAN ? scheduler.argumentAgent(state) : nullptr;
	if (!object)
		return luaL_error(state, "Expected active selection agent and highlight flag");
	if (object->highlight != bool(lua_toboolean(state, 2))) {
		object->highlight = lua_toboolean(state, 2);
		++scheduler._animationRevision;
	}
	return 0;
}

int ScriptScheduler::selectDimAmount(State *state) {
	auto &scheduler = owner(state);
	const double amount = lua_tonumber(state, 1);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TNUMBER || !(amount >= 0 && amount <= 1))
		return luaL_error(state, "Expected a dim amount from zero to one");
	scheduler._selectDim = amount;
	++scheduler._animationRevision;
	return 0;
}

float ScriptScheduler::selectionBrightness(uint scene, uint agent) const {
	const auto *object = existingAgent(scene, agent);
	return object && object->highlight ? 1 : 1 - _selectDim;
}

int ScriptScheduler::sceneBottom(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "SceneGetBottomScene expects no arguments");
	const auto &scenes = owner(state)._scenes;
	int first = -1;
	for (uint i = 0; i < scenes.size(); ++i) {
		if (!scenes[i].active || scenes[i].definition.filename.empty())
			continue;
		if (scenes[i].world)
			return pushScene(state, i);
		if (first < 0)
			first = i;
	}
	if (first >= 0)
		return pushScene(state, first);
	lua_pushnil(state);
	return 1;
}

int ScriptScheduler::sceneGetActiveSceneNames(State *state) {
	if (lua_gettop(state) > 1 || (lua_gettop(state) == 1 && lua_type(state, 1) != LUA_TBOOLEAN))
		return luaL_error(state, "SceneGetActiveSceneNames expects an optional include-hidden flag");
	const bool includeHidden = lua_toboolean(state, 1);
	lua_newtable(state);
	int index = 0;
	for (const auto &scene : owner(state)._scenes) {
		if (!scene.active || scene.definition.filename.empty() || (scene.hidden && !includeHidden))
			continue;
		lua_pushlstring(state, scene.name.c_str(), scene.name.size());
		lua_rawseti(state, -2, ++index);
	}
	return 1;
}

int ScriptScheduler::sceneAgents(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 1 ? scheduler.activeSceneIndex(state) : -1;
	if (scene < 0)
		return luaL_error(state, "Expected an active scene");
	const bool names = lua_tonumber(state, lua_upvalueindex(2)) == kNames;
	const auto &agents = scheduler._scenes[scene].definition.agents;
	// Snapshot the array. Iterating the result may create agents in the scene.
	lua_newtable(state);
	for (uint i = 0; i < agents.size(); ++i) {
		if (names) {
			lua_pushlstring(state, agents[i].name.c_str(), agents[i].name.size());
		} else {
			pushAgentPair(state, *scheduler.agentObject(scene, i));
			lua_rawgeti(state, -1, 1);
			lua_remove(state, -2);
		}
		lua_rawseti(state, -2, i + 1);
	}
	return 1;
}

int ScriptScheduler::sceneCamera(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 1 ? scheduler.activeSceneIndex(state) : -1;
	if (scene < 0)
		return luaL_error(state, "SceneGetCamera expects an active scene");
	return pushSceneCamera(state, scene);
}

int ScriptScheduler::agentGetCamera(State *state) {
	const auto *agent = lua_gettop(state) == 1 ? owner(state).argumentAgent(state) : nullptr;
	if (!agent)
		return luaL_error(state, "AgentGetCamera expects an active agent");
	return pushSceneCamera(state, agent->scene);
}

int ScriptScheduler::pushSceneCamera(State *state, uint scene) {
	auto &scheduler = owner(state);
	char message[256] = {};
	{
		Diagnostic error;
		if (!scheduler.prepareWorld(scene, error))
			Common::sprintf_s(message, "%s: %s", error.resource.c_str(), error.detail.c_str());
	}
	if (*message)
		return luaL_error(state, "%s", message);
	const auto &cameras = scheduler._scenes[scene].cameraStack;
	if (cameras.empty()) {
		lua_pushnil(state);
		return 1;
	}
	pushAgentPair(state, *scheduler.agentObject(scene, cameras.back()));
	lua_rawgeti(state, -1, 1);
	return 1;
}

int ScriptScheduler::sceneCameraCallback(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 2 ? scheduler.activeSceneIndex(state) : -1;
	if (scene < 0 || lua_type(state, 2) != LUA_TSTRING || !lua_strlen(state, 2) ||
			lua_strlen(state, 2) > 255 || memchr(lua_tostring(state, 2), 0, lua_strlen(state, 2)))
		return luaL_error(state, "Expected an active scene and camera change callback name");
	auto &callbacks = scheduler._scenes[scene].cameraCallbacks;
	for (const auto &name : callbacks)
		if (name == lua_tostring(state, 2))
			return 0;
	if (callbacks.size() >= 64)
		return luaL_error(state, "Camera callback limit exceeded");
	callbacks.push_back(lua_tostring(state, 2));
	return 0;
}

bool ScriptScheduler::changeCamera(uint scene, uint camera, bool pop, bool replace) {
	auto &world = _scenes[scene];
	bool found = false;
	for (uint candidate : world.cameras)
		found |= candidate == camera;
	if (!found)
		return false;
	auto &stack = world.cameraStack;
	if (pop) {
		for (uint i = stack.size(); i > 1; --i) {
			if (stack[i - 1] == camera) {
				stack.remove_at(i - 1);
				break;
			}
		}
	} else if (replace && !stack.empty()) {
		stack.back() = camera;
	} else if (stack.empty() || stack.back() != camera) {
		if (stack.size() >= 256)
			return false;
		stack.push_back(camera);
	}
	world.settled = false;
	return true;
}

int ScriptScheduler::cameraControl(State *state) {
	auto &scheduler = owner(state);
	const int op = lua_tonumber(state, lua_upvalueindex(2));
	auto *object = lua_gettop(state) == 1 ? scheduler.argumentAgent(state) : nullptr;
	if (!object)
		return luaL_error(state, "Expected one active camera");
	auto &world = scheduler._scenes[object->scene];
	if (op == kSettle) {
		if (world.cameraStack.empty() || world.cameraStack.back() != object->agent)
			return luaL_error(state, "CameraSettle expects the active camera");
		world.settled = true;
	} else if (!scheduler.changeCamera(object->scene, object->agent, op == kPop, op == kActivate)) {
		return luaL_error(state, "Invalid camera or camera stack limit exceeded");
	}
	return 0;
}

int ScriptScheduler::renderDelay(State *state) {
	const float frames = lua_tonumber(state, 1);
	uint32 bits;
	memcpy(&bits, &frames, 4);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TNUMBER ||
			(bits & 0x7f800000) == 0x7f800000 || frames < 0 || frames > 120 || frames != (uint)frames)
		return luaL_error(state, "RenderDelay expects a whole frame count");
	auto &scheduler = owner(state);
	scheduler._renderDelay = MAX(scheduler._renderDelay, (uint)frames);
	return 0;
}

bool ScriptScheduler::prepareWorld(uint scene, Diagnostic &error) {
	auto &world = _scenes[scene];
	if (world.prepared)
		return true;
	const auto &agents = world.definition.agents;
	for (uint i = 0; i < agents.size(); ++i) {
		const auto &record = agents[i];
		if (record.propertyResources.empty())
			continue;
		bool camera = false, trigger = false;
		for (const auto &source : record.propertyResources) {
			const PropertyFile *file = loadPropertyFile(source, error);
			if (!file)
				return false;
			camera |= inherits(file->values, "module_camera.prop") || inherits(file->values, "cam_ui.prop");
			trigger |= inherits(file->values, "module_trigger.prop");
		}
		if (!world.world && !camera && !trigger)
			continue;
		auto *object = agentObject(scene, i);
		if (!resolveProperties(*object, error))
			return false;
		const auto &props = object->properties;
		if (world.world) {
			const auto *range = property(props, "Idle Scale Range", PropertyValue::kRange);
			const auto *start = property(props, "Idle Force Start", PropertyValue::kFloat);
			if (!object->idleClock.configure(range, start, Preferences::hash(record.name.c_str(), record.name.size())))
				return worldError(error, record.name, "Invalid idle timing");
		}
		if (camera) {
			world.cameras.push_back(i);
			const auto *mode = property(props, "NavCam - Mode", PropertyValue::kNavMode);
			if (mode && mode->integer == 4) {
				const auto *target = property(props, "NavCam - Target Agent", PropertyValue::kString);
				const auto *dampen = property(props, "NavCam - Dampen", PropertyValue::kFloat);
				const auto path = props.entries.find(0x69a6ca56926b0cd2ULL);
				uint actorScene, index;
				if (!target || !activeAgent(target->string.c_str(), target->string.size(), actorScene, index) ||
				    actorScene != scene || path == props.entries.end() || path->_value.type != PropertyValue::kAnimOrChore ||
				    path->_value.secondary.empty() || world.tracks.size() >= 64)
					return worldError(error, record.name, "Invalid navigation camera path or target");
				CameraTrack track;
				ChoreDefinition chore;
				if (!ChoreReader::load(*_resources, path->_value.secondary, chore, error) || !track.path.parse(chore, error))
					return false;
				track.agent = i;
				track.target = index;
				track.dampen = dampen ? dampen->components[0] : 0;
				world.tracks.push_back(Common::move(track));
			}
			const auto *push = property(props, "Camera Push", PropertyValue::kBool);
			if (push && push->integer)
				world.cameraStack.push_back(i);
		}
		if (!trigger)
			continue;

		const auto *target = property(props, "Trigger Target Name", PropertyValue::kString);
		const auto *low = property(props, "Extents Min", PropertyValue::kVector3);
		const auto *high = property(props, "Extents Max", PropertyValue::kVector3);
		const auto *enter = property(props, "Trigger Entered Callback", PropertyValue::kString);
		const auto *exit = property(props, "Trigger Exited Callback", PropertyValue::kString);
		if (!target || !low || !high || (!enter && !exit))
			continue;
		Trigger zone;
		zone.agent = i;
		copyVector(zone.low, *low);
		copyVector(zone.high, *high);
		if (enter)
			zone.enter = enter->string;
		if (exit)
			zone.exit = exit->string;
		if (zone.enter.empty() && zone.exit.empty())
			continue;

		for (uint actor = 0; actor < agents.size(); ++actor) {
			const auto &name = agents[actor].name;
			if (target->string.empty()) {
				// Surface triggers have no single target. Each actor with a
				// footstep property has its own enter and exit transitions.
				const Common::String key = "Trigger - Footstep Properties - " + name;
				const auto *surface = property(props, key.c_str(), PropertyValue::kPropertySetHandle);
				if (!surface || surface->string.empty())
					continue;
			} else if (!name.equalsIgnoreCase(target->string)) {
				continue;
			}
			zone.target = actor;
			world.triggers.push_back(zone);
			if (!target->string.empty())
				break;
		}
	}
	if (world.cameraStack.empty() && !world.cameras.empty())
		world.cameraStack.push_back(world.cameras.front());
	if (!world.cameraStack.empty())
		world.notifiedCamera = world.cameraStack.back();
	world.prepared = true;
	return true;
}

// As with input, construct arguments in a protected native closure. Agent
// property proxies capture its scheduler upvalue even on the very first use.
int ScriptScheduler::pushWorldEvent(State *state) {
	auto *scheduler = static_cast<ScriptScheduler *>(lua_touserdata(state, lua_upvalueindex(1)));
	const auto &event = *static_cast<const WorldEvent *>(lua_touserdata(state, 1));
	switch (event.kind) {
	case WorldEvent::kTrigger:
		for (uint index : {event.target, event.trigger}) {
			pushAgentPair(state, *scheduler->agentObject(event.scene, index));
			lua_rawgeti(state, -1, 1);
			lua_remove(state, -2);
		}
		return 2;
	case WorldEvent::kCamera:
		lua_pushlstring(state, event.camera.c_str(), event.camera.size());
		break;
	case WorldEvent::kProperty:
		lua_pushlstring(state, event.property.c_str(), event.property.size());
		if (event.command)
			lua_pushlstring(state, event.command->c_str(), event.command->size());
		else if (event.sound)
			scheduler->pushPropertyHandle(state, *event.sound);
		else if (event.numeric)
			lua_pushnumber(state, event.number);
		else
			lua_pushboolean(state, event.flag);
		return 2;
	case WorldEvent::kDialog:
		lua_pushnumber(state, event.id);
		break;
	}
	return 1;
}

bool ScriptScheduler::callWorld(const Common::String &name, const WorldEvent &event, uint32 budget, Diagnostic &error) {
	uint32 id = 0;
	const auto result = startCallback(name, nullptr, budget, id, &event);
	if (result.status == ScriptStatus::Complete || result.status == ScriptStatus::Yielded)
		return true;
	error = result.error;
	return false;
}

// Mode 4 follows an authored camera path. Minimize horizontal screen error
// along the path, leaving the vertical composition to the original keys.
// Searching the full curve first also handles a path that doubles back.
bool ScriptScheduler::updateCameraTrack(uint scene, uint camera, Diagnostic &error) {
	auto &world = _scenes[scene];
	if (world.tracks.empty())
		return true;
	const auto &actors = world.definition.agents;
	int current = camera;
	for (uint depth = 0; current >= 0 && depth < 256; ++depth) {
		for (auto &track : world.tracks) {
			if (track.agent != uint(current))
				continue;
			AgentPose target;
			if (!worldPose(scene, track.target, target, error))
				return false;
			auto *object = agentObject(scene, current);
			if (!initPosition(*object, error))
				return false;
			const auto &name = actors[current].name;
			auto sample = [&](float seconds, SceneInlineVector &p, SceneInlineQuaternion &q) {
				MenuValue pos, rot;
				if (!track.path.sample(name, 0xa1fb3b4404d8c439ULL, seconds, pos) ||
				    !track.path.sample(name, 0x53f29be330d2d613ULL, seconds, rot))
					return false;
				p.x = pos.components[0];
				p.y = pos.components[1];
				p.z = pos.components[2];
				q.x = rot.components[0];
				q.y = rot.components[1];
				q.z = rot.components[2];
				q.w = rot.components[3];
				return true;
			};
			float best = -1, distance = 1e9f;
			auto consider = [&](float t) {
				SceneInlineVector p;
				SceneInlineQuaternion q;
				if (!sample(t, p, q))
					return;
				Math::Vector3d v = target.position - Math::Vector3d(p.x, p.y, p.z);
				Math::Quaternion(q.x, q.y, q.z, q.w).inverse().transform(v);
				if (v.z() < .01f)
					return;
				const float offset = fabsf(v.x() / v.z());
				if (offset < distance) {
					best = t;
					distance = offset;
				}
			};
			const float duration = track.path.duration();
			float step = duration / 16;
			for (int i = 0; i <= 16; ++i)
				consider(i * step);
			if (best < 0)
				return true;
			for (uint i = 0; i < 12; ++i) {
				step *= .5f;
				const float middle = best;
				consider(MAX(0.f, middle - step));
				consider(MIN(duration, middle + step));
			}
			if (track.time >= 0 && world.notifiedCamera == int(camera) && track.dampen > 0 && _frameCount) {
				const uint last = (_frameIndex + ARRAYSIZE(_frameTimes) - 1) % ARRAYSIZE(_frameTimes);
				const float impulse = 1 - expf(-track.dampen * _frameTimes[last] * world.timeScale);
				best = track.time + impulse * (best - track.time);
			}
			track.time = best;
			if (!sample(best, object->localPosition, object->localRotation))
				return worldError(error, name, "Missing camera path keys");
			return true;
		}
		SceneInlineTransform transform;
		if (!SceneInlineReader::parse(actors[current], transform, error) || !parentIndex(scene, current, transform, current))
			return worldError(error, world.name, "Invalid camera attachment");
	}
	return current < 0 || worldError(error, world.name, "Camera attachment depth limit exceeded");
}

bool ScriptScheduler::updateWorld(uint32 budget, Diagnostic &error) {
	if (!updateDialogs(budget, error) || !notifyTimeline(budget, error) ||
	    !updateCues(error) || !updateSubtitles(budget, error))
		return false;
	// Callbacks may append to _scenes. Keep indices, never references across
	// the guest call, and leave newly registered scenes to the dispatcher.
	const uint count = _scenes.size();
	for (uint s = 0; s < count; ++s) {
		if (!_scenes[s].active || (!_scenes[s].world && !_scenes[s].prepared))
			continue;
		if (!prepareWorld(s, error))
			return false;
		for (uint i = 0; i < _scenes[s].triggers.size(); ++i) {
			auto &zone = _scenes[s].triggers[i];
			const auto *object = existingAgent(s, zone.agent);
			const auto *enabled = object ? property(object->properties, "Trigger Enabled", PropertyValue::kBool) : nullptr;
			if (!enabled || !enabled->integer)
				continue;
			AgentPose trigger, target;
			if (!worldPose(s, zone.agent, trigger, error) || !worldPose(s, zone.target, target, error))
				return false;
			Math::Vector3d position = target.position - trigger.position;
			trigger.rotation.inverse().transform(position);
			const bool inside = position.x() >= zone.low.x && position.x() <= zone.high.x &&
			                    position.y() >= zone.low.y && position.y() <= zone.high.y &&
			                    position.z() >= zone.low.z && position.z() <= zone.high.z;
			if (inside == zone.inside)
				continue;
			zone.inside = inside;
			const Common::String name = inside ? zone.enter : zone.exit;
			if (name.empty())
				continue;
			WorldEvent event;
			event.kind = WorldEvent::kTrigger;
			event.scene = s;
			event.trigger = zone.agent;
			event.target = zone.target;
			if (!callWorld(name, event, budget, error))
				return false;
		}

		auto &world = _scenes[s];
		if (!world.cameraStack.empty() && !updateCameraTrack(s, world.cameraStack.back(), error))
			return false;
		if (world.cameraStack.empty() || (int)world.cameraStack.back() == world.notifiedCamera)
			continue;
		const uint current = world.cameraStack.back();
		if (current >= world.definition.agents.size())
			return worldError(error, world.name, "Invalid current camera index");
		world.notifiedCamera = current;
		world.settled = false;
		++_animationRevision;
		WorldEvent event;
		event.kind = WorldEvent::kCamera;
		event.scene = s;
		event.camera = world.definition.agents[current].name;
		const auto callbacks = world.cameraCallbacks;
		for (const auto &callback : callbacks)
			if (!callWorld(callback, event, budget, error))
				return false;
	}
	return true;
}

} // End of namespace Telltale
