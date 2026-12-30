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
#include "telltale/lua50/ldo.h"
#include "telltale/lua50/lstate.h"
#include "telltale/lua50/lstring.h"

namespace Telltale {
using namespace Lua50;

struct ScriptVMTestAccess {
	static lua_State *state(ScriptVM &vm) { return vm._state; }
};

struct ScriptSchedulerTestAccess {
	static lua_State *state(ScriptScheduler &scheduler) { return ScriptVMTestAccess::state(scheduler._vm); }
	static Common::Array<Common::String> callbackNames(const ScriptScheduler &scheduler) {
		Common::Array<Common::String> names;
		for (const auto &entry : scheduler._keyCallbacks)
			names.push_back(entry.name);
		return names;
	}
};

Common::Array<Common::String> registeredCallbackNames(const ScriptScheduler &scheduler) {
	return ScriptSchedulerTestAccess::callbackNames(scheduler);
}

static int limitNextThread(lua_State *state) {
	lua_setgcthreshold(state, -1);
	// Permit the three luaE_newthread allocations, but no handle table.
	G(state)->memoryLimit = G(state)->nblocks + sizeof(lua_State) +
		(BASIC_STACK_SIZE + EXTRA_STACK) * sizeof(TObject) + BASIC_CI_SIZE * sizeof(CallInfo);
	return 0;
}

static int installLimit(lua_State *state) {
	lua_register(state, "limitNextThread", limitNextThread);
	return 0;
}

bool installSchedulerLimit(ScriptScheduler &scheduler) {
	return lua_cpcall(ScriptSchedulerTestAccess::state(scheduler), installLimit, nullptr) == 0;
}

size_t constrainScheduler(ScriptScheduler &scheduler, size_t limit) {
	global_State *global = G(ScriptSchedulerTestAccess::state(scheduler));
	size_t previous = global->memoryLimit;
	global->memoryLimit = limit ? limit : global->nblocks;
	return previous;
}

// Use the real cross-thread reservation boundary with a temporary allocation ceiling.
// The dormant test thread has no guest frames or script arguments.
static int reserveFixture(lua_State *state) {
	lua_State *destination = lua_newthread(state);
	global_State *global = G(state);
	size_t saved = global->memoryLimit;
	global->memoryLimit = global->nblocks;
	int status = luaD_reserveResumeSpace(destination, destination->stacksize);
	bool unchanged = lua_gettop(destination) == 0;
	int diagnosticStatus = lua_resume(destination, 0);
	global->memoryLimit = saved;
	if (status != LUA_ERRMEM || !unchanged || diagnosticStatus != LUA_ERRMEM)
		return luaL_error(state, "incorrect reservation failure");
	lua_settop(destination, 0);
	if (lua_resume(destination, 0) != LUA_ERRRUN)
		return luaL_error(state, "dead coroutine diagnostic retry failed");
	lua_settop(destination, 0);
	if (luaD_reserveResumeSpace(destination, destination->stacksize))
		return luaL_error(state, "reservation retry failed");
	return luaL_error(state, "destination reservation rejected");
}

static int raiseHandlerError(lua_State *state) {
	G(state)->memoryLimit = G(state)->nblocks;
	luaD_throw(state, LUA_ERRERR);
	return 0;
}

static void lookupEmergencyMessage(lua_State *state, void *) {
	luaS_newliteral(state, "error in error handling");
}

bool installEmergencyFixture(ScriptVM &vm) {
	lua_State *state = ScriptVMTestAccess::state(vm);
	global_State *global = G(state);
	const size_t limit = global->memoryLimit;
	global->memoryLimit = global->nblocks;
	int status = luaD_rawrunprotected(state, lookupEmergencyMessage, nullptr);
	global->memoryLimit = limit;
	if (status != 0)
		return false;
	lua_pushcfunction(state, raiseHandlerError);
	lua_setglobal(state, "raiseHandlerError");
	return true;
}

static int install(lua_State *state) {
	lua_pushcfunction(state, reserveFixture);
	lua_setglobal(state, "reserveFixture");
	return 0;
}

bool installResumeFixture(ScriptVM &vm) {
	return lua_cpcall(ScriptVMTestAccess::state(vm), install, nullptr) == 0;
}

void setNearResumeLimit(ScriptVM &vm, bool enabled) {
	G(ScriptVMTestAccess::state(vm))->activeResumes = enabled ? global_State::kMaxActiveResumes - 2 : 0;
}

bool resumeDepthRestored(ScriptVM &vm) {
	global_State *global = G(ScriptVMTestAccess::state(vm));
	return global->activeResumes == global_State::kMaxActiveResumes - 2 && global->parentCcalls == 0;
}

} // End of namespace Telltale
