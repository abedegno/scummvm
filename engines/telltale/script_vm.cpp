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

// Lua os.time() needs epoch seconds independent of the backend local timezone.
#define FORBIDDEN_SYMBOL_EXCEPTION_time
#include <time.h>
#include "telltale/script_vm.h"
#include "telltale/lua_chunk.h"
#include "telltale/lua50/lauxlib.h"
#include "telltale/lua50/ldo.h"
#include "telltale/lua50/lstate.h"
#include "telltale/lua50/lualib.h"

namespace Telltale {
using namespace Lua50;

static ScriptResult failure(ScriptStatus status, const char *code, const char *detail, const Common::String &resource = "authored") {
	ScriptResult result{status, {}};
	result.error.code = code;
	result.error.resource = resource;
	result.error.detail = detail;
	return result;
}

// These callbacks run inside Lua's recovery frames. Keep their locals trivial.
static uint32 &randomState(lua_State *state) {
	return *static_cast<uint32 *>(lua_touserdata(state, lua_upvalueindex(1)));
}

static int seedRandom(lua_State *state) {
	double seed = luaL_checknumber(state, 1);
	if (!(seed >= -9223372036854775808.0 && seed < 9223372036854775808.0))
		return luaL_error(state, "random seed out of range");
	randomState(state) = static_cast<uint32>(static_cast<int64>(seed));
	return 0;
}

static uint32 randomStep(uint32 &seed) {
	seed = seed * 214013U + 2531011U;
	return (seed >> 16) & 32767;
}

uint32 ScriptVM::randomWord() {
	return randomStep(_randomState);
}

static float nextRandom(lua_State *state) {
	const uint32 value = randomStep(randomState(state));
	return static_cast<float>((value % 32767) / 32767.0);
}

static bool finiteArgument(lua_State *state, int index) {
	const float value = lua_tonumber(state, index);
	uint32 bits;
	memcpy(&bits, &value, 4);
	return lua_type(state, index) == LUA_TNUMBER && (bits & 0x7f800000) != 0x7f800000;
}

static int drawRandom(lua_State *state) {
	const int count = lua_gettop(state);
	if (!count) {
		lua_pushnumber(state, nextRandom(state));
		return 1;
	}
	if (count > 2)
		return luaL_error(state, "math.random expects zero, one or two numbers");
	for (int i = 1; i <= count; ++i) {
		const double n = lua_tonumber(state, i);
		if (!finiteArgument(state, i) || n < -16777216 || n > 16777216 || n != (int)n)
			return luaL_error(state, "Expected an integer random bound");
	}
	const int low = count == 2 ? (int)lua_tonumber(state, 1) : 1;
	const int high = (int)lua_tonumber(state, count);
	if (low > high)
		return luaL_error(state, "Empty random interval");
	lua_pushnumber(state, low + (int)(nextRandom(state) * (double)(high - low + 1)));
	return 1;
}

static int randomInt(lua_State *state) {
	if (lua_gettop(state) != 2)
		return luaL_error(state, "RandomInt expects two integer bounds");
	return drawRandom(state);
}

static int randomFloat(lua_State *state) {
	if (lua_gettop(state) != 2 || !finiteArgument(state, 1) || !finiteArgument(state, 2))
		return luaL_error(state, "RandomFloat expects two finite bounds");
	const double low = lua_tonumber(state, 1);
	const double high = lua_tonumber(state, 2);
	if (low > high)
		return luaL_error(state, "Empty random interval");
	lua_pushnumber(state, low + nextRandom(state) * (high - low));
	return 1;
}

static int clockTime(lua_State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "only zero-argument os.time is supported");
	time_t seconds = time(nullptr);
	if (seconds == static_cast<time_t>(-1))
		return luaL_error(state, "host clock unavailable");
	lua_pushnumber(state, static_cast<float>(seconds));
	return 1;
}

static const char kDependencyType[] = "Telltale.MissingDependency";

struct DependencyError {
	const char *binding;
	uint32 prototype;
	uint32 pc;
	uint32 resourceLength;
};

static int missingDependency(lua_State *state, const char *binding) {
	GuestLocation location{nullptr, 0xffffffff, 0xffffffff};
	for (const CallInfo *caller = state->ci - 1; caller > state->base_ci; --caller) {
		if (caller->state & CI_C)
			continue;
		const Proto *prototype = ci_func(caller)->l.p;
		const Instruction *next = (caller->state & CI_HASFRAME) ? *caller->u.l.pc : caller->u.l.savedpc;
		if (next > prototype->code && next <= prototype->code + prototype->sizecode) {
			location = {prototype->loaderResource, prototype->guestIndex, static_cast<uint32>(next - prototype->code - 1)};
		}
		break;
	}
	const uint32 length = location.resource ? location.resource->tsv.len : 0;
	auto *record = static_cast<DependencyError *>(lua_newuserdata(state, sizeof(DependencyError) + length));
	record->binding = binding;
	record->prototype = location.prototype;
	record->pc = location.pc;
	record->resourceLength = length;
	if (length)
		memcpy(record + 1, getstr(location.resource), length);
	luaL_getmetatable(state, kDependencyType);
	lua_setmetatable(state, -2);
	return lua_error(state);
}

static int unavailableToolBuild(lua_State *state) {
	return missingDependency(state, "IsToolBuild");
}

int ScriptVM::unavailableLoadScript(lua_State *state) {
	return missingDependency(state, "LoadScript");
}

static int openLibraries(lua_State *state) {
	const lua_CFunction libs[] = {luaopen_base, luaopen_table, luaopen_math, luaopen_string};
	for (lua_CFunction lib : libs) {
		lua_pushcfunction(state, lib);
		lua_call(state, 0, 0);
	}
	const luaL_reg randomFunctions[] = {{"random", drawRandom}, {"randomseed", seedRandom}, {nullptr, nullptr}};
	lua_pushvalue(state, 1);
	luaL_openlib(state, "math", randomFunctions, 1);
	lua_pushvalue(state, 1);
	lua_pushcclosure(state, randomFloat, 1);
	lua_setglobal(state, "RandomFloat");
	lua_pushvalue(state, 1);
	lua_pushcclosure(state, randomInt, 1);
	lua_setglobal(state, "RandomInt");
	luaL_newmetatable(state, kDependencyType);
	lua_pushliteral(state, "__metatable");
	lua_pushboolean(state, 0);
	lua_rawset(state, -3);
	lua_pop(state, 1);
	lua_register(state, "IsToolBuild", unavailableToolBuild);
	const luaL_reg clockFunctions[] = {{"time", clockTime}, {nullptr, nullptr}};
	luaL_openlib(state, "os", clockFunctions, 0);
	return 0;
}

static void newThread(lua_State *state, void *context) {
	*static_cast<lua_State **>(context) = lua_newthread(state);
}

ScriptVM::~ScriptVM() { reset(); }

bool ScriptVM::initialize(Diagnostic &error) {
	reset();
	error.clear();
	_state = lua_open();
	if (_state && lua_cpcall(_state, openLibraries, &_randomState) == 0)
		return true;
	reset();
	error.code = "vm.initialize";
	error.detail = "Could not initialize the Lua runtime";
	return false;
}

void ScriptVM::registerCleanup(void (*release)(void *), void *context) {
	if (release)
		_cleanups.push_back({release, context});
}

void ScriptVM::releaseResources() {
	while (!_cleanups.empty()) {
		Cleanup item = _cleanups.back();
		_cleanups.pop_back();
		item.release(item.context);
	}
}

void ScriptVM::reset() {
	releaseResources();
	if (_state)
		lua_close(_state);
	_state = _thread = nullptr;
	_cancelled = false;
	_randomState = 1;
	_shouldCancel = nullptr;
	_pollContext = nullptr;
}

void ScriptVM::cancel() {
	reset();
	_cancelled = true;
}

static const char *errorText(lua_State *state) {
	return lua_type(state, -1) == LUA_TSTRING ? lua_tostring(state, -1) : "Lua execution failed";
}

ScriptResult ScriptVM::start(const Common::String &resource) {
	if (!_state || _thread)
		return failure(ScriptStatus::RuntimeError, "vm.state", "Execution requires an initialized idle VM", resource);
	_resource = resource;
	// The main stack roots the thread until completion, including across yields.
	if (luaD_pcall(_state, newThread, &_thread, savestack(_state, _state->top), 0)) {
		ScriptResult result = failure(ScriptStatus::RuntimeError, "vm.thread", errorText(_state), resource);
		lua_settop(_state, 0);
		releaseResources();
		return result;
	}
	return {ScriptStatus::Complete, {}};
}

ScriptResult ScriptVM::runChunk(const ByteBuffer &bytes, const Common::String &resource, uint32 budget) {
	ScriptResult result = start(resource);
	if (result.status != ScriptStatus::Complete)
		return result;
	if (!Internal::loadTomiChunk(_thread, bytes, resource, result.error)) {
		result.status = ScriptStatus::InvalidChunk;
		_thread = nullptr;
		lua_settop(_state, 0);
		releaseResources();
		return result;
	}
	return execute(budget);
}

static void tagAuthored(lua_State *state, void *resource) {
	Internal::tagScriptResource(state, **static_cast<const Common::String **>(resource));
}

int ScriptVM::loadAuthored(lua_State *thread, const Common::String &source, const char *chunkName, const Common::String &resource) {
	int status = luaL_loadbuffer(thread, source.c_str(), source.size(), chunkName);
	if (status)
		return status;
	const Common::String *name = &resource;
	return luaD_pcall(thread, tagAuthored, &name, savestack(thread, thread->top), 0);
}

ScriptResult ScriptVM::runAuthored(const Common::String &source, uint32 budget) {
	ScriptResult started = start("authored");
	if (started.status != ScriptStatus::Complete)
		return started;
	int status = loadAuthored(_thread, source, "=authored", _resource);
	if (status) {
		ScriptResult result = failure(status == LUA_ERRMEM ? ScriptStatus::RuntimeError : ScriptStatus::InvalidChunk,
		                              "vm.load", errorText(_thread));
		_thread = nullptr;
		lua_settop(_state, 0);
		releaseResources();
		return result;
	}
	return execute(budget);
}

void ScriptVM::setCancelPoll(bool (*callback)(void *), void *context) {
	_shouldCancel = callback;
	_pollContext = context;
}

void ScriptVM::beginExecution(uint32 budget) {
	global_State *global = G(_state);
	global->remaining = budget;
	global->exhausted = false;
	global->interruptedAt = {nullptr, 0xffffffff, 0xffffffff};
	global->pollCancelled = _shouldCancel && _shouldCancel(_pollContext);
	global->shouldCancel = _shouldCancel;
	global->pollContext = _pollContext;
}

void ScriptVM::endExecution() {
	global_State *global = G(_state);
	global->shouldCancel = nullptr;
	global->pollContext = nullptr;
}

ScriptResult ScriptVM::executionResult(lua_State *thread, int status, const Common::String &resource) {
	global_State *global = G(thread);
	if (!status && !global->exhausted && !global->pollCancelled && (thread->ci->state & CI_YIELD))
		return {ScriptStatus::Yielded, {}};

	ScriptResult result{ScriptStatus::Complete, {}};
	const GuestLocation *location = nullptr;
	if (global->pollCancelled) {
		location = &global->interruptedAt;
		result = failure(ScriptStatus::Cancelled, "vm.cancelled", "Execution was cancelled");
	} else if (global->exhausted) {
		result = failure(ScriptStatus::BudgetExceeded, "vm.budget", "Instruction budget exceeded");
		location = &global->interruptedAt;
	} else if (status) {
		if (lua_type(thread, -1) == LUA_TUSERDATA) {
			auto *record = static_cast<DependencyError *>(luaL_checkudata(thread, -1, kDependencyType));
			if (record) {
				result = failure(ScriptStatus::MissingDependency, "vm.dependency", record->binding, resource);
				if (record->resourceLength)
					result.error.resource = Common::String(reinterpret_cast<const char *>(record + 1), record->resourceLength);
				result.error.prototype = record->prototype;
				result.error.pc = record->pc;
				return result;
			}
		}
		result = failure(ScriptStatus::RuntimeError, "vm.runtime", errorText(thread));
		location = &thread->instruction;
	}
	if (location) {
		result.error.resource = location->resource ? Common::String(getstr(location->resource), location->resource->tsv.len) : resource;
		result.error.prototype = location->prototype;
		result.error.pc = location->pc;
	}
	return result;
}

ScriptResult ScriptVM::execute(uint32 budget) {
	beginExecution(budget);
	int status = lua_resume(_thread, 0);
	endExecution();
	ScriptResult result = executionResult(_thread, status, _resource);
	if (result.status == ScriptStatus::Yielded)
		return result;
	_thread = nullptr;
	lua_settop(_state, 0);
	releaseResources();
	return result;
}

ScriptResult ScriptVM::resume(uint32 budget) {
	if (_cancelled)
		return failure(ScriptStatus::Cancelled, "vm.cancelled", "Execution was cancelled");
	if (!_thread)
		return failure(ScriptStatus::RuntimeError, "vm.state", "No suspended coroutine");
	lua_settop(_thread, 0); // Discard yielded results; resume passes zero arguments.
	return execute(budget);
}

struct GlobalLookup {
	const char *name;
	int type;
	float number;
	const char *text;
	size_t size;
	bool found;
};

static int lookup(lua_State *state) {
	GlobalLookup *query = static_cast<GlobalLookup *>(lua_touserdata(state, 1));
	lua_pushstring(state, query->name);
	lua_rawget(state, LUA_GLOBALSINDEX);
	query->found = lua_type(state, -1) == query->type;
	if (query->found && query->type == LUA_TNUMBER)
		query->number = lua_tonumber(state, -1);
	if (query->found && query->type == LUA_TSTRING) {
		query->text = lua_tostring(state, -1);
		query->size = lua_strlen(state, -1);
	}
	return 0;
}

static bool readGlobal(lua_State *state, GlobalLookup &query) {
	if (!state || !query.name)
		return false;
	if (lua_cpcall(state, lookup, &query)) {
		lua_pop(state, 1);
		return false;
	}
	return query.found;
}

bool ScriptVM::readNumber(const char *name, float &value) const {
	GlobalLookup query{name, LUA_TNUMBER, 0, nullptr, 0, false};
	if (!readGlobal(_state, query))
		return false;
	value = query.number;
	return true;
}

bool ScriptVM::readString(const char *name, Common::String &value) const {
	GlobalLookup query{name, LUA_TSTRING, 0, nullptr, 0, false};
	if (!readGlobal(_state, query))
		return false;
	value = Common::String(query.text, query.size);
	return true;
}

} // End of namespace Telltale
