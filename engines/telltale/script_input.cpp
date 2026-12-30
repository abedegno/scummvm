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
#include "telltale/lua50/lstate.h"

namespace Telltale {
using namespace Lua50;

namespace {

bool normalizeInputMapName(const Common::String &source, Common::String &name) {
	if (source.empty())
		return false;
	name = source;
	if (!name.contains('.') && name.size() <= 250)
		name += ".imap";
	return Internal::isAsciiResourceName(name) && name.hasSuffixIgnoreCase(".imap");
}

} // End of anonymous namespace

char ScriptScheduler::eventFactoryKey;

int ScriptScheduler::agentGetScene(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentGetScene expects one name or handle");
	auto *object = owner(state).argumentAgent(state);
	if (!object)
		return luaL_error(state, "Invalid active agent");
	return pushScene(state, object->scene);
}

// RolloverResetStatus resets callback delivery, not the hit under the
// pointer. Keep the latest resolved object until a move or script warp.
void ScriptScheduler::rememberCursorHit(const Common::String &name) {
	uint scene, agent;
	_cursorHit = !name.empty() && activeAgent(name.c_str(), name.size(), scene, agent) ? agentObject(scene, agent) : nullptr;
}

int ScriptScheduler::cursorGetAgent(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "CursorGetAgent expects no arguments");
	auto &scheduler = owner(state);
	auto *hit = scheduler._cursorHit;
	if (!hit || hit->hidden || hit->scene >= scheduler._scenes.size() ||
	    !scheduler._scenes[hit->scene].active || scheduler._scenes[hit->scene].hidden) {
		lua_pushnil(state);
	} else {
		pushAgentPair(state, *hit);
		lua_rawgeti(state, -1, 1);
	}
	return 1;
}

int ScriptScheduler::agentIsUnderCursor(State *state) {
	auto &scheduler = owner(state);
	auto *actor = lua_gettop(state) == 1 ? scheduler.argumentAgent(state) : nullptr;
	if (!actor)
		return luaL_error(state, "Expected one active cursor target");
	// A non-selectable trigger can occupy the same space as a selectable
	// button. Test both hits without stealing the button's rollover.
	auto matches = [&](const Common::String &target) {
		uint scene, index;
		return !target.empty() && scheduler.activeAgent(target.c_str(), target.size(), scene, index) &&
		       scene == actor->scene && index == actor->agent;
	};
	lua_pushboolean(state, matches(scheduler._hiddenHit) || (!actor->hidden && matches(scheduler._rolloverAgent)));
	return 1;
}

int ScriptScheduler::agentIsHidden(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentIsHidden expects one name or handle");
	auto &scheduler = owner(state);
	auto *object = lua_type(state, 1) == LUA_TSTRING ? scheduler.namedAgent(state) :
	               lua_istable(state, 1) ? scheduler.rootedAgentObject(state, false) : nullptr;
	if (!object)
		return luaL_error(state, "Invalid active agent");
	lua_pushboolean(state, object->hidden);
	return 1;
}

int ScriptScheduler::pathAgentStop(State *state) {
	auto *actor = lua_gettop(state) == 1 ? owner(state).argumentAgent(state) : nullptr;
	if (!actor)
		return luaL_error(state, "Expected an active path agent");
	actor->path.clear();
	return 0;
}

int ScriptScheduler::pathAgentIsPathing(State *state) {
	auto *actor = lua_gettop(state) == 1 ? owner(state).argumentAgent(state) : nullptr;
	if (!actor)
		return luaL_error(state, "Expected an active path agent");
	lua_pushboolean(state, !actor->path.empty());
	return 1;
}

int ScriptScheduler::inputMapperIsActive(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1)
		return luaL_error(state, "Expected one input map");
	if (lua_isnil(state, 1)) {
		lua_pushboolean(state, false);
		return 1;
	}
	auto *value = lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	const auto *agent = scheduler.propertyOwner(value);
	if ((!agent || value->type != PropertyValue::kInputMapperHandle) &&
			(lua_type(state, 1) != LUA_TSTRING || !lua_strlen(state, 1) ||
			 lua_strlen(state, 1) > 255 || memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1))))
		return luaL_error(state, "Expected an active mapper handle or name");
	bool enabled = false, valid = true;
	{
		Common::String name;
		valid = agent ? normalizeInputMapName(value->string, name) :
			normalizeInputMapName(Common::String(lua_tostring(state, 1), lua_strlen(state, 1)), name);
		if (valid) {
			for (const auto &mapper : scheduler._mappers) {
				if (mapper.scene == (agent ? int(agent->scene) : -1) && mapper.map.name().equalsIgnoreCase(name)) {
					enabled = mapper.enabled;
					break;
				}
			}
		}
	}
	if (!valid)
		return luaL_error(state, "Invalid input map name");
	lua_pushboolean(state, enabled);
	return 1;
}

bool ScriptScheduler::setInputMap(const Common::String &name, int scene, bool enabled, Diagnostic &error) {
	Common::String mapName;
	if (!_resources || !normalizeInputMapName(name, mapName)) {
		error.detail = "Invalid input mapper name";
		return false;
	}
	for (auto &binding : _mappers) {
		if (binding.scene == scene && binding.map.name().equalsIgnoreCase(mapName)) {
			binding.enabled = enabled;
			return true;
		}
	}
	if (_mappers.size() >= 32) {
		error.detail = "Too many input mappers";
		return false;
	}

	Mapper binding;
	binding.scene = scene;
	binding.enabled = enabled;
	if (!binding.map.load(*_resources, mapName, error))
		return false;
	_mappers.push_back(binding);
	return true;
}

int ScriptScheduler::inputMapperActivate(State *state) {
	const int count = lua_gettop(state);
	if (count != 1 && (count != 2 || lua_type(state, 2) != LUA_TBOOLEAN))
		return luaL_error(state, "InputMapperActivate expects an input map and optional boolean");
	return inputMapperChange(state, count == 1 || lua_toboolean(state, 2));
}

int ScriptScheduler::inputMapperDeactivate(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "InputMapperDeactivate expects one input map");
	return inputMapperChange(state, false);
}

int ScriptScheduler::inputMapperChange(State *state, bool enable) {
	// Game_New disables inventory input before Inventory_Init obtains its map.
	if (!enable && lua_isnil(state, 1))
		return 0;
	auto &scheduler = owner(state);
	int scene = -1;
	const PropertyValue *value = nullptr;
	if (lua_istable(state, 1)) {
		value = propertyHandle(state, 1);
		const auto *agent = scheduler.propertyOwner(value);
		if (!agent || value->type != PropertyValue::kInputMapperHandle)
			return luaL_error(state, "Expected an active input mapper handle");
		scene = agent->scene;
	} else if (lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 255) {
		return luaL_error(state, "Expected an input mapper name or handle");
	}
	char message[192] = {};
	{
		const Common::String name = value ? value->string : Common::String(lua_tostring(state, 1), lua_strlen(state, 1));
		Diagnostic error;
		if (scheduler.setInputMap(name, scene, enable, error))
			return 0;
		Common::sprintf_s(message, "%s: %s", name.c_str(), error.detail.c_str());
	}
	return luaL_error(state, "Input mapper: %s", message);
}

int ScriptScheduler::rolloverResetStatus(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "RolloverResetStatus expects no arguments");
	owner(state)._rolloverAgent.clear();
	owner(state)._hiddenHit.clear();
	return 0;
}

// Called under lua_pcall when constructing the first argument of an input callback.
int ScriptScheduler::buildInputEvent(State *state) {
	auto *scheduler = static_cast<ScriptScheduler *>(lua_touserdata(state, lua_upvalueindex(1)));
	const auto &event = *static_cast<const InputEvent *>(lua_touserdata(state, 1));
	lua_newtable(state);
	const int index = lua_gettop(state);
	auto number = [&](const char *key, double value) {
		lua_pushstring(state, key);
		lua_pushnumber(state, value);
		lua_rawset(state, index);
	};
	number("code", event.code);
	number("phase", event.phase);
	number("type", event.phase); // Directional input distinguishes key down and key up here.
	number("x", event.x);
	number("y", event.y);
	if (!event.agent.empty()) {
		uint scene, agent;
		if (!scheduler->activeAgent(event.agent.c_str(), event.agent.size(), scene, agent))
			return luaL_error(state, "Input target is no longer active");
		lua_pushliteral(state, "agentName");
		lua_pushlstring(state, event.agent.c_str(), event.agent.size());
		lua_rawset(state, index);
		pushAgentPair(state, *scheduler->agentObject(scene, agent));
		lua_pushliteral(state, "agent");
		lua_rawgeti(state, -2, 1);
		lua_rawset(state, index);
		lua_pop(state, 1);
	}
	return 1;
}

int ScriptScheduler::keyPressed(State *state) {
	// The backend supplies logical primary/secondary buttons, including any
	// system button swap. Script virtual keys use the PC key code space.
	auto &scheduler = owner(state);
	const double key = lua_tonumber(state, 1);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TNUMBER || !(key >= 0 && key < 256) || uint(key) != key)
		return luaL_error(state, "Invalid virtual key code");
	lua_pushboolean(state, scheduler._pressed[uint(key)]);
	return 1;
}

ScriptResult ScriptScheduler::input(const InputEvent &event, uint32 budget) {
	if (event.code == 768 || event.code == 769 || event.code == 784) {
		_hiddenHit = event.hiddenAgent;
		rememberCursorHit(event.agent);
	}
	const uint32 key = (event.code == 768 || event.code == 769) ? event.code - 767 : event.code;
	if (key < ARRAYSIZE(_pressed) && event.phase <= 1)
		_pressed[key] = event.phase == 0;
	// Overlays and the world can listen to the same key. A callback can
	// enable a second map (e.g. Inventory_Open), so snapshot listeners
	// before dispatching. Newly enabled maps receive the next input.
	Common::Array<Common::String> actions;
	for (const auto &binding : _mappers) {
		if (!binding.enabled || (binding.scene >= 0 && (!_scenes[binding.scene].active || _scenes[binding.scene].hidden)))
			continue;
		const Common::String action = binding.map.action(event.code, event.phase);
		if (!action.empty())
			actions.push_back(action);
	}
	ScriptResult combined{ScriptStatus::Complete, {}};
	for (const auto &action : actions) {
		uint32 task = 0;
		const ScriptResult result = startCallback(action, &event, budget, task);
		if (result.status != ScriptStatus::Complete) {
			if (result.status != ScriptStatus::Yielded)
				return result;
			combined = result;
		}
	}
	return combined;
}

ScriptResult ScriptScheduler::rollover(const Common::String &name, uint32 budget, const Common::String &under) {
	_hiddenHit = under;
	rememberCursorHit(name);
	if (name == _rolloverAgent)
		return {ScriptStatus::Complete, {}};
	InputEvent event;
	event.code = 800;
	if (!_rolloverAgent.empty()) {
		event.phase = 1;
		event.agent = _rolloverAgent;
		_rolloverAgent.clear();
		uint scene, agent;
		if (activeAgent(event.agent.c_str(), event.agent.size(), scene, agent)) {
			const ScriptResult off = input(event, budget);
			if (off.status != ScriptStatus::Complete)
				return off;
		}
	}
	if (name.empty())
		return {ScriptStatus::Complete, {}};
	event.phase = 0;
	event.agent = name;
	_rolloverAgent = name;
	return input(event, budget);
}

} // End of namespace Telltale
