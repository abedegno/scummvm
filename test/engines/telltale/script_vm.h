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
#include "telltale/script_vm.h"

namespace Telltale {
bool installEmergencyFixture(ScriptVM &vm);
bool installResumeFixture(ScriptVM &vm);
void setNearResumeLimit(ScriptVM &vm, bool enabled);
bool resumeDepthRestored(ScriptVM &vm);
}

class TelltaleScriptVMTestSuite : public CxxTest::TestSuite {
	Telltale::ScriptVM vm;
	using Status = Telltale::ScriptStatus;
	void number(const char *name, float expected) {
		float value = 0;
		TS_ASSERT(vm.readNumber(name, value));
		TS_ASSERT_EQUALS(value, expected);
	}
	void complete(const char *source) {
		TS_ASSERT(vm.runAuthored(source, 10000).status == Status::Complete);
	}
public:
	void setUp() {
		Telltale::Diagnostic error;
		TS_ASSERT(vm.initialize(error));
	}
	void tearDown() { vm.reset(); }
	void test_cancel_poll_during_nested_execution() {
		int polls = 0;
		vm.setCancelPoll([](void *context) { return ++*static_cast<int *>(context) == 2; }, &polls);
		const auto result = vm.runAuthored("pcall(function() while true do end end); x=7", 10000);
		TS_ASSERT(result.status == Status::Cancelled);
		float value = 0;
		TS_ASSERT(!vm.readNumber("x", value));
		TS_ASSERT_EQUALS(polls, 2);
		vm.setCancelPoll(nullptr, nullptr);
		complete("x=9");
		number("x", 9);
	}
	void test_bounded_float_and_index_use_seeded_stream() {
		complete("math.randomseed(7) local x=RandomInt(1,4) math.randomseed(7) "
		         "assert(x==math.random(1,4) and RandomInt(9,9)==9 and not pcall(RandomInt,1))");
		complete("math.randomseed(1) x=RandomFloat(3,10) y=math.random(1,4) z=math.random(5)");
		number("x", 3.0f + 7 * 0.0012512588873505592f);
		number("y", 3);
		number("z", 1);
		complete("assert(not pcall(RandomFloat,3,1) and not pcall(RandomFloat,0/0,1)) "
			"assert(not pcall(math.random,0) and not pcall(math.random,2,1) and not pcall(math.random,1.5))");
	}
	void test_boot_random_sequence() {
		complete("math.randomseed(1) x=math.random() y=math.random() z=math.random()");
		number("x", 0.0012512588873505592f);
		number("y", 0.5635853409767151f);
		number("z", 0.19330424070358276f);
		complete("assert(not pcall(math.randomseed,0/0) and not pcall(os.time,{}))");
	}
	void test_float_rounding() {
		complete("x = 16777216 + 1");
		number("x", 16777216);
	}
	void test_closure_survives_parent_return() {
		complete("function make() local n=0 return function() n=n+1 return n end end f=make() x=f() y=f()");
		number("x", 1);
		number("y", 2);
	}
	void test_default_metatable_and_empty_upvalue_chain() {
		complete("local t = {}; assert(getmetatable(t) == nil) "
		         "do local n = 21; setmetatable(t, {__index = function() return n end}) end "
		         "assert(t.missing == 21); setmetatable(t, nil) "
		         "assert(getmetatable(t) == nil and t.missing == nil) "
		         "do local n = 42; read = function() return n end end x = read()");
		number("x", 42);
	}
	void test_varargs_and_multiple_returns() {
		complete("function f(...) return arg.n, unpack(arg) end n,x,y,z=f(4,5)");
		number("n", 2);
		number("x", 4);
		number("y", 5);
		complete("assert(z == nil)");
	}
	void test_wide_generic_for_results() {
		Common::String source = "local function step(_, i) if i == nil then return 27 end end for v1";
		for (int i = 2; i <= 120; ++i)
			source += Common::String::format(",v%d", i);
		source += " in step,nil,nil do assert(v120 == nil); wideResult=v1 end";
		complete(source.c_str());
		number("wideResult", 27);
		complete("afterWideLoop = 31");
		number("afterWideLoop", 31);
	}
	void test_coroutine_resume() {
		TS_ASSERT(vm.runAuthored("x=3 coroutine.yield(x) x=7 return x", 1000).status == Status::Yielded);
		number("x", 3);
		TS_ASSERT(vm.resume(1000).status == Status::Complete);
		number("x", 7);
	}
	void test_coroutine_values() {
		complete("local c=coroutine.create(function() coroutine.yield(13) return 17 end) "
		         "local ok; ok,x=coroutine.resume(c); assert(ok); ok,y=coroutine.resume(c); assert(ok)");
		number("x", 13);
		number("y", 17);
	}
	void test_protected_nested_budget() {
		auto result = vm.runAuthored("pcall(function() coroutine.wrap(function() while true do end end)() end) x=42", 500);
		TS_ASSERT(result.status == Status::BudgetExceeded);
		float x = 0;
		TS_ASSERT(!vm.readNumber("x", x));
		TS_ASSERT_DIFFERS(result.error.pc, 0xffffffffU);
	}
	void test_binary_strings_and_raw_lookup() {
		complete("x=string.char(65,0,66) setmetatable(_G,{__index=function() error('unexpected') end})");
		Common::String value;
		TS_ASSERT(vm.readString("x", value));
		TS_ASSERT_EQUALS(value.size(), 3U);
		TS_ASSERT_EQUALS(value[1], 0);
		TS_ASSERT(!vm.readString("absent", value));
	}
	void test_reject_binary_input() {
		TS_ASSERT(vm.runAuthored("\033Lua", 100).status == Status::InvalidChunk);
		complete("assert(io==nil and os.execute==nil and dofile==nil and loadfile==nil and require==nil)");
	}
	void test_allocator_limit_then_reuse() {
		auto result = vm.runAuthored("local s='0123456789' while true do s=s..s end", 10000);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.detail, "not enough memory");
		complete("x=2");
		number("x", 2);
	}
	void test_table_position_lower_bound() {
		complete("local t={11,22}; assert(not pcall(table.insert,t,0,33)); "
		         "assert(not pcall(table.remove,t,0)); assert(t[1]==11 and t[2]==22)");
	}
	void test_outermost_error_recovery_without_allocation() {
		const bool ready = Telltale::installEmergencyFixture(vm);
		TS_ASSERT(ready);
		if (!ready)
			return;
		bool cleaned = false;
		vm.registerCleanup([](void *p) { *static_cast<bool *>(p) = true; }, &cleaned);
		auto result = vm.runAuthored("raiseHandlerError()", 100);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.detail, "error in error handling");
		TS_ASSERT(cleaned);
		vm.reset();
	}
	void test_destination_stack_allocation_failure() {
		TS_ASSERT(Telltale::installResumeFixture(vm));
		bool cleaned = false;
		vm.registerCleanup([](void *p) { *static_cast<bool *>(p) = true; }, &cleaned);
		auto result = vm.runAuthored("reserveFixture()", 100);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT(result.error.detail.contains("destination reservation rejected"));
		TS_ASSERT(cleaned);
		complete("assert(coroutine.wrap(function() return 42 end)()==42)");
	}
	void test_nested_resume_limit() {
		Telltale::setNearResumeLimit(vm, true);
		complete("local function f() return 4 end "
		         "local child=function() return coroutine.wrap(f)() end "
		         "local ok,msg=coroutine.resume(coroutine.create(child)); "
		         "assert(not ok and string.find(msg,'depth')); "
		         "child=function() local ok,msg=coroutine.resume(coroutine.create(f)); assert(ok,msg) end "
		         "ok,msg=pcall(coroutine.wrap(child)); assert(not ok and string.find(msg,'depth'))");
		TS_ASSERT(Telltale::resumeDepthRestored(vm));
		Telltale::setNearResumeLimit(vm, false);
		complete("assert(coroutine.wrap(function() return 4 end)()==4)");
	}
	void test_numeric_table_lengths() {
		complete("local function rejected(n) assert(not pcall(table.getn,{n=n})) end "
		         "rejected(0/0); rejected(1/0); rejected(-1/0); rejected(2^32); rejected(-2^32); "
		         "assert(table.getn({n=2.5})==2); assert(table.getn({3,4,n=-1})==2)");
	}
	void test_table_position_extremes() {
		complete("local t={9}; assert(not pcall(table.insert,t,-2^31,1)); "
		         "assert(not pcall(table.remove,t,-2^31)); assert(t[1]==9 and table.getn(t)==1); "
		         "table.insert(t,3,7); assert(table.getn(t)==3 and t[3]==7)");
	}
	void test_open_upvalues_survive_stack_moves() {
		TS_ASSERT(vm.runAuthored("local function descend(n) local x=n "
		                         "if n==32 then read=function() return x end end "
		                         "if n==0 then coroutine.yield() else descend(n-1) end x=x+1 if n==31 then collectgarbage() end end "
		                         "descend(32); after=read()", 10000).status == Status::Yielded);
		TS_ASSERT(vm.resume(10000).status == Status::Complete);
		number("after", 33);
	}
	void test_error_then_reuse() {
		TS_ASSERT(vm.runAuthored("error('failure')", 1000).status == Status::RuntimeError);
		complete("x=42");
		number("x", 42);
	}
	void test_reset_discards_globals() {
		complete("x=42");
		vm.reset();
		setUp();
		complete("assert(x == nil)");
	}
	void test_cancel_discards_coroutine() {
		TS_ASSERT(vm.runAuthored("coroutine.yield() x=1", 1000).status == Status::Yielded);
		vm.cancel();
		TS_ASSERT(vm.resume(1000).status == Status::Cancelled);
	}
	void test_infinite_loop_budget() {
		auto result = vm.runAuthored("while true do end", 10000);
		TS_ASSERT(result.status == Status::BudgetExceeded);
		TS_ASSERT(!result.error.resource.empty());
		complete("x=1");
	}
	void test_error_after_owned_resource() {
		bool cleaned = false;
		vm.registerCleanup([](void *p) { *static_cast<bool *>(p) = true; }, &cleaned);
		TS_ASSERT(vm.runAuthored("error('cleanup')", 1000).status == Status::RuntimeError);
		TS_ASSERT(cleaned);
	}
	void test_repeated_lifecycle() {
		for (int i = 0; i < 100; ++i) {
			vm.reset();
			setUp();
			TS_ASSERT(vm.runAuthored("coroutine.yield()", 1000).status == Status::Yielded);
			vm.cancel();
		}
	}
};
