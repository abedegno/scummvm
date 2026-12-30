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


#include "common/endian.h"
#include "telltale/observation.h"
#include "telltale/script_scheduler.h"
#include "telltale/lua50/lauxlib.h"
#include "telltale/lua50/ldo.h"
#include "telltale/lua50/lstate.h"

namespace Telltale {
using namespace Lua50;
namespace {

// Same getters as the original reference bridge. Return their values on
// the stack so the query neither writes a global nor interpolates user text.
const char kInspect[] =
	"local world = Game_GetScene() "
	"local name = AgentGetName(Game_GetPlayer()) "
	"local bag = AgentGetProperties('logic_inventory')['Items - ' .. name] "
	"local items, count = {}, ContainerGetNumElements(bag) "
	"if count < 0 or count > 512 then return end "
	"for i = 1, count do items[i] = ContainerGetElement(bag, i - 1) end "
	"return Game_GetMode(), Game_GetLastScript(), AgentGetName(SceneGetSceneAgent(world)), "
	"AgentGetName(SceneGetCamera(world)), ResourceGetName(Game_GetSceneDialog()), "
	"AgentGetProperty('logic_sound', 'Sound - Last Music'), "
	"AgentGetProperty('logic_sound', 'Sound - Last Ambient'), "
	"Inventory_IsOpen(), Inventory_IsEnabled(), LogicGet('bEnteredPrologue'), "
	"LogicGet('bEnteredBeach'), LogicGet('bEnteredDock'), LogicGet('nAct'), count, items";

bool text(lua_State *state, int slot, Common::String &out) {
	if (lua_type(state, slot) != LUA_TSTRING)
		return false;
	const size_t n = lua_strlen(state, slot);
	const char *s = lua_tostring(state, slot);
	if (!n || n > 255 || memchr(s, 0, n))
		return false;
	out = Common::String(s, n);
	return true;
}

bool smallNumber(lua_State *state, int slot, int &value) {
	if (lua_type(state, slot) != LUA_TNUMBER)
		return false;
	const float n = lua_tonumber(state, slot);
	byte bytes[4];
	WRITE_LE_FLOAT32(bytes, n);
	const volatile uint32 bits = READ_LE_UINT32(bytes);
	if (bits >= 0x44800000 || n != (int)n)
		return false;
	value = (int)n;
	return true;
}

bool collect(lua_State *state, GameObservation &out) {
	GameObservation v;
	Common::String *names[] = {&v.mode, &v.script, &v.scene, &v.camera, &v.sceneDialog, &v.music, &v.ambient};
	bool *flags[] = {&v.inventoryOpen, &v.inventoryEnabled, &v.enteredPrologue, &v.enteredBeach, &v.enteredDock};
	if (lua_gettop(state) != 15 || !lua_istable(state, 15))
		return false;
	int index = 1;
	for (auto *name : names)
		if (!text(state, index++, *name))
			return false;
	if (!v.scene.hasSuffix(".scene") || v.scene.size() == 6)
		return false;
	v.scene.chop(6);
	for (bool *flag : flags) {
		if (lua_type(state, index) != LUA_TBOOLEAN)
			return false;
		*flag = lua_toboolean(state, index++);
	}
	int size;
	if (!smallNumber(state, 13, v.act) || !smallNumber(state, 14, size) || size > 512)
		return false;
	for (int i = 1; i <= size; ++i) {
		v.inventory.emplace_back();
		lua_rawgeti(state, 15, i);
		if (!text(state, -1, v.inventory.back()))
			return false;
		lua_pop(state, 1);
	}
	out = Common::move(v);
	return true;
}

} // End of anonymous namespace

bool ScriptScheduler::observe(GameObservation &out, Diagnostic &error) {
	error.clear();
	error.code = "observation";
	error.resource = "opening observer";
	if (!_vm._state || _active || _failure.status != ScriptStatus::Complete) {
		error.detail = "A settled script environment is required";
		return false;
	}
	// This short-lived task has no public handle or scheduling slot. No
	// guest task IDs are consumed and yields are rejected.
	Task probe;
	probe.resource = error.resource;
	auto *state = _vm._state;
	if (luaD_pcall(state, root, &probe, savestack(state, state->top), 0)) {
		lua_pop(state, 1);
		error.detail = "Cannot allocate observation task";
		return false;
	}
	_active = &probe;
	_vm.beginExecution(50000);
	int status = ScriptVM::loadAuthored(probe.thread, kInspect, "=observation", probe.resource);
	if (status == 0)
		status = lua_resume(probe.thread, 0);
	_vm.endExecution();
	_active = nullptr;
	const auto result = ScriptVM::executionResult(probe.thread, status, probe.resource);
	const bool ok = result.status == ScriptStatus::Complete && _failure.status == ScriptStatus::Complete &&
	                collect(probe.thread, out);
	stop(probe);
	if (ok) {
		error.clear();
	} else if (_failure.status != ScriptStatus::Complete) {
		error = _failure.error;
		_failure = {ScriptStatus::Complete, {}};
	} else if (!result.error.code.empty()) {
		error = result.error;
	} else {
		error.detail = "Missing or invalid game state";
	}
	return ok;
}

} // End of namespace Telltale
