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

#include <cxxtest/TestSuite.h>
#include "telltale/script_audit.h"
#include "telltale/lua50/lua.h"

class TelltaleScriptAuditTestSuite : public CxxTest::TestSuite {
	static int countArgs(Telltale::Lua50::lua_State *state) {
		using namespace Telltale::Lua50;
		lua_pushnumber(state, lua_gettop(state));
		return 1;
	}

public:
	void testTracingPreservesStackAndClosureIdentity() {
		using namespace Telltale::Lua50;
		lua_State *state = lua_open();
		TS_ASSERT(state);
		if (!state)
			return;
		lua_register(state, "Walk", countArgs);
		lua_getglobal(state, "Walk");
		Telltale::ScriptAudit::traceBindings(state);
		TS_ASSERT_EQUALS(lua_gettop(state), 1);
		TS_ASSERT_EQUALS(lua_gethookmask(state), LUA_MASKCALL);
		lua_pushnil(state);
		lua_setglobal(state, "Walk");
		for (int args : {0, 2, 2}) {
			lua_pushvalue(state, 1);
			for (int i = 0; i < args; ++i)
				lua_pushboolean(state, true);
			TS_ASSERT_EQUALS(lua_pcall(state, args, 1, 0), 0);
			TS_ASSERT_EQUALS(lua_gettop(state), 2);
			TS_ASSERT_EQUALS(lua_tonumber(state, -1), args);
			lua_pop(state, 1);
		}
		lua_close(state);
	}

	void testCompilationNeverRunsGuestCodeAndFindsNestedAndOpenCalls() {
		Telltale::ScriptAudit audit;
		Telltale::Diagnostic error;
		TS_ASSERT(audit.inspectSource("function Run(x)\n local f=Walk\n f(x, GetPoint())\n return Yield()\nend\nerror('do not execute')", error));
		TS_ASSERT(audit.declared.contains("Run"));
		TS_ASSERT_EQUALS(audit.calls.size(), 4u);
		bool alias = false, inner = false, tail = false;
		for (const auto &call : audit.calls) {
			alias |= call.name == "Walk" && call.arguments == -1 && call.line == 3;
			inner |= call.name == "GetPoint" && call.arguments == 0;
			tail |= call.name == "Yield" && call.arguments == 0;
		}
		TS_ASSERT(alias && inner && tail);
	}

	void testLocalAliasesWithConflictingBranchesDoNotCountAsDirectCalls() {
		Telltale::ScriptAudit audit;
		Telltale::Diagnostic error;
		TS_ASSERT(audit.inspectSource("local a=Left if x then a=Right end a()\nMove(x~=false,2)", error));
		TS_ASSERT_EQUALS(audit.calls.size(), 1u);
		if (audit.calls.size() == 1) {
			TS_ASSERT_EQUALS(audit.calls[0].name, "Move");
			TS_ASSERT_EQUALS(audit.calls[0].arguments, 2);
		}
	}

	void testUntrustedTextDoesNotRunOrPolluteTheNextInspection() {
		Telltale::ScriptAudit audit;
		Telltale::Diagnostic error;
		TS_ASSERT(!audit.inspectSource("Unfinished('", error));
		TS_ASSERT_EQUALS(error.code, "audit.syntax");
		TS_ASSERT(!audit.inspectSource("\033Lua", error));
		TS_ASSERT(audit.inspectSource("One(2)", error));
		TS_ASSERT_EQUALS(audit.calls.size(), 1u);
		TS_ASSERT(audit.inspectSource("local t={} t.One(2)", error));
		TS_ASSERT(audit.calls.empty());
	}
};
