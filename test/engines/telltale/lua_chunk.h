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
#include "fixtures.h"
#include "telltale/lua_chunk.h"
#include "telltale/script_vm.h"

class TelltaleChunkTestSuite : public CxxTest::TestSuite {
public:
	void test_guest_widths_and_binary_string() {
		auto bytes = TelltaleFixtures::guestChunk();
		Telltale::Diagnostic error;
		TS_ASSERT(Telltale::validateTomiChunk(bytes, "guest", error));
		Telltale::ScriptVM vm;
		TS_ASSERT(vm.initialize(error));
		TS_ASSERT(vm.runChunk(bytes, "guest", 100).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(vm.runAuthored("assert(_G[string.char(120,0,121)] == 42)", 100).status == Telltale::ScriptStatus::Complete);
	}
	void test_compiler_semantics() {
		const char *source =
			"local function values(...) return arg[1],arg[2] end\n"
			"local function make(n)\n"
			"  return function(x) n=n+x; return n end\n"
			"end\n"
			"local function forward(...) return values(unpack(arg)) end\n"
			"local a,b=forward(2,3)\n"
			"local t={a,values(a,b)}\n"
			"local sum=0\n"
			"for i=1,3 do sum=sum+t[i] end\n"
			"local add=make(sum)\n"
			"if a<b and b<=3 and a~=b then answer=add(5)+add(1) end\n"
			"local obj={4,6}\n"
			"function obj:f(v) return self[1]*2+v end\n"
			"local text=\"v\"..obj:f(-b)\n"
			"local flag=not (a==0)\n"
			"local blank,alsoBlank\n"
			"local captured\n"
			"do local k=3; captured=function() return k end end\n"
			"local tally=0\n"
			"for k,v in {4,6} do tally=tally+v end\n"
			"local arithmetic=(b^2)/3\n"
			"if flag and text==\"v5\" and tally==10 and captured()==arithmetic and blank==alsoBlank then checked=true end\n"
			"negated=not blank\n";
		Telltale::ScriptVM vm;
		Telltale::Diagnostic error;
		float expected = 0, actual = 0;
		TS_ASSERT(vm.initialize(error));
		TS_ASSERT(vm.runAuthored(source, 1000).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(vm.runAuthored("assert(checked and negated)", 100).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(vm.readNumber("answer", expected));
		TS_ASSERT_EQUALS(expected, 25.0f);
		TS_ASSERT(vm.initialize(error));
		TS_ASSERT(vm.runChunk(TelltaleFixtures::guestSemantics(), "semantics", 1000).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(vm.runAuthored("assert(checked and negated)", 100).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(vm.readNumber("answer", actual));
		TS_ASSERT_EQUALS(actual, expected);
	}
	void test_fixed_header() {
		using namespace TelltaleFixtures;
		Diagnostic error;
		TS_ASSERT(validateTomiChunk(guestChunk(), "header", error));
		for (uint32 offset = 0; offset < 18; ++offset) {
			auto bytes = guestChunk();
			bytes[offset] ^= 1;
			TS_ASSERT(!validateTomiChunk(bytes, "header", error));
			TS_ASSERT_EQUALS(error.resource, "header");
			TS_ASSERT_EQUALS(error.prototype, 0xffffffffU);
			TS_ASSERT_EQUALS(error.pc, 0xffffffffU);
		}
	}
	void test_taken_loadbool_skip() {
		using namespace TelltaleFixtures;
		auto bytes = guestChunk(3 | (1 << 15) | (1 << 6)); // LOADBOOL r0, true, skip
		Diagnostic error;
		ScriptVM vm;
		TS_ASSERT(vm.initialize(error));
		TS_ASSERT(vm.runAuthored("_G[string.char(120,0,121)] = 77", 100).status == ScriptStatus::Complete);
		TS_ASSERT(vm.runChunk(bytes, "skip", 100).status == ScriptStatus::Complete);
		TS_ASSERT(vm.runAuthored("assert(_G[string.char(120,0,121)] == 77)", 100).status == ScriptStatus::Complete);

		uint32 first = bytes.size() - 12;
		WRITE_LE_UINT32(bytes.data() + first + 4, 3 | (1 << 6)); // LOADBOOL at pc 1 skips off the end
		TS_ASSERT(!validateTomiChunk(bytes, "bad skip", error));
		TS_ASSERT_EQUALS(error.pc, 1U);
	}
	void test_conditional_successors() {
		using namespace TelltaleFixtures;
		for (uint32 truth : {0u, 1u}) {
			auto bytes = guestChunk();
			bytes.resize(bytes.size() - 16);
			word(bytes, 6);
			word(bytes, 3 | (truth << 15)); // LOADBOOL r0
			word(bytes, 29 | (1 << 6)); // TEST r0, r0, truthy
			word(bytes, 25 | ((131071 + 2) << 6)); // JMP over assignment to return
			word(bytes, 2); // LOADK r0, 42
			word(bytes, 9 | (1 << 6)); // SETGLOBAL r0, binary key
			word(bytes, 31 | (1 << 15));

			Diagnostic error;
			ScriptVM vm;
			TS_ASSERT(vm.initialize(error));
			TS_ASSERT(vm.runChunk(bytes, "conditional", 100).status == ScriptStatus::Complete);
			const char *check = truth ? "assert(_G[string.char(120,0,121)] == nil)" :
			                            "assert(_G[string.char(120,0,121)] == 42)";
			TS_ASSERT(vm.runAuthored(check, 100).status == ScriptStatus::Complete);

			uint32 jump = bytes.size() - 16;
			WRITE_LE_UINT32(bytes.data() + jump, 1); // Missing paired JMP
			TS_ASSERT(!validateTomiChunk(bytes, "conditional", error));
			TS_ASSERT_EQUALS(error.pc, 1U);
			WRITE_LE_UINT32(bytes.data() + jump, 25 | ((131071 + 3) << 6)); // Jump off the end
			TS_ASSERT(!validateTomiChunk(bytes, "conditional", error));
			TS_ASSERT_EQUALS(error.pc, 2U);
		}
	}
	void test_bad_instruction() {
		for (uint32 first : {0u, 8u, 2u | (2u << 24), 2u | (2u << 6), 25u}) {
			Telltale::Diagnostic error;
			TS_ASSERT(!Telltale::validateTomiChunk(TelltaleFixtures::guestChunk(first), "bad", error));
			TS_ASSERT_EQUALS(error.resource, "bad");
			TS_ASSERT_EQUALS(error.prototype, 0U);
			TS_ASSERT_EQUALS(error.pc, 0U);
		}
	}
	void test_invalid_open_and_table_instructions() {
		for (uint32 first : {30u, 38u, 12u | (511u << 15), 12u | (511u << 6),
		                     7u | (250u << 6), 32u | (1u << 15) | (1u << 6)}) {
			Telltale::Diagnostic error;
			TS_ASSERT(!Telltale::validateTomiChunk(TelltaleFixtures::guestChunk(first), "bad", error));
			TS_ASSERT_EQUALS(error.pc, 0U);
		}
	}
	void test_bad_counts_and_strings() {
		for (uint32 offset : {18u, 30u, 34u, 38u, 42u, 52u, 60u, 64u}) {
			auto bytes = TelltaleFixtures::guestChunk();
			WRITE_LE_UINT32(bytes.data() + offset, 0xffffffff);
			Telltale::Diagnostic error;
			TS_ASSERT(!Telltale::validateTomiChunk(bytes, "bad", error));
		}
		auto bytes = TelltaleFixtures::guestChunk();
		bytes[59] = 1;
		Telltale::Diagnostic error;
		TS_ASSERT(!Telltale::validateTomiChunk(bytes, "unterminated", error));
	}
	void test_trailing_data_has_no_instruction_location() {
		auto bytes = TelltaleFixtures::guestChunk();
		bytes.push_back(0);
		Telltale::Diagnostic error;
		TS_ASSERT(!Telltale::validateTomiChunk(bytes, "framing", error));
		TS_ASSERT_EQUALS(error.detail, "Trailing chunk data");
		TS_ASSERT_EQUALS(error.prototype, 0xffffffffU);
		TS_ASSERT_EQUALS(error.pc, 0xffffffffU);
	}
	void test_rejected_chunk_reports_attempted_resource() {
		Telltale::ScriptVM vm;
		Telltale::Diagnostic error;
		auto bytes = TelltaleFixtures::guestChunk();
		TS_ASSERT_EQUALS(vm.runChunk(bytes, "before-init", 100).error.resource, "before-init");
		TS_ASSERT(vm.initialize(error));
		TS_ASSERT(vm.runAuthored("coroutine.yield(); error('after yield')", 100).status == Telltale::ScriptStatus::Yielded);
		TS_ASSERT_EQUALS(vm.runChunk(bytes, "second", 100).error.resource, "second");
		TS_ASSERT_EQUALS(vm.resume(100).error.resource, "authored");
	}
	void test_dynamic_list_type_error_and_reuse() {
		Telltale::ScriptVM vm;
		Telltale::Diagnostic error;
		TS_ASSERT(vm.initialize(error));
		TS_ASSERT(vm.runChunk(TelltaleFixtures::guestChunk(8), "unknown", 100).status == Telltale::ScriptStatus::InvalidChunk);
		auto result = vm.runChunk(TelltaleFixtures::guestChunk(37), "list", 100);
		TS_ASSERT(result.status == Telltale::ScriptStatus::RuntimeError);
		TS_ASSERT_EQUALS(result.error.resource, "list");
		TS_ASSERT(vm.runAuthored("assert(1==1)", 100).status == Telltale::ScriptStatus::Complete);
	}
	void test_nesting_limit() {
		Telltale::Diagnostic error;
		TS_ASSERT(Telltale::validateTomiChunk(TelltaleFixtures::nestedGuest(128), "depth", error));
		TS_ASSERT(!Telltale::validateTomiChunk(TelltaleFixtures::nestedGuest(129), "depth", error));
		TS_ASSERT_EQUALS(error.prototype, 128U);
	}

	void test_constant_limit_across_children() {
		using namespace TelltaleFixtures;
		ByteBuffer out = guestChunk();
		out.resize(18);
		prototypeHeader(out);
		word(out, 0);
		word(out, 2);
		for (int i = 0; i < 2; ++i) {
			prototypeHeader(out);
			word(out, 500001);
			uint32 start = out.size();
			out.resize(start + 500001);
			memset(out.data() + start, 0, 500001);
			word(out, 0);
			word(out, 1);
			word(out, 31 | (1 << 15));
		}
		word(out, 1);
		word(out, 31 | (1 << 15));
		Diagnostic error;
		TS_ASSERT(!validateTomiChunk(out, "constants", error));
		TS_ASSERT_EQUALS(error.prototype, 2U);
		TS_ASSERT(error.detail.contains("aggregate"));
	}

	void test_instruction_limit_across_children() {
		using namespace TelltaleFixtures;
		for (uint32 extra : {0u, 1u}) {
			auto out = guestChunk();
			out.resize(18);
			prototypeHeader(out);
			word(out, 0);
			word(out, 2);
			for (uint32 count : {500000u, 499999u + extra}) {
				prototypeHeader(out);
				word(out, 0);
				word(out, 0);
				word(out, count);
				uint32 start = out.size();
				out.resize(start + count * 4);
				for (uint32 i = 0; i + 1 < count; ++i)
					WRITE_LE_UINT32(out.data() + start + i * 4, 1); // MOVE r0, r0
				WRITE_LE_UINT32(out.data() + out.size() - 4, 31 | (1 << 15));
			}
			word(out, 1);
			word(out, 31 | (1 << 15));
			Diagnostic error;
			TS_ASSERT_EQUALS(validateTomiChunk(out, "instructions", error), extra == 0);
			if (extra) {
				TS_ASSERT_EQUALS(error.prototype, 0U);
				TS_ASSERT(error.detail.contains("aggregate"));
			}
		}
	}
	void test_string_limit_across_children() {
		using namespace TelltaleFixtures;
		const uint32 half = 8 * 1024 * 1024;
		for (uint32 extra : {0u, 1u}) {
			auto out = guestChunk();
			out.resize(18);
			prototypeHeader(out);
			word(out, 0);
			word(out, 2);
			for (uint32 length : {half, half + extra}) {
				prototypeHeader(out);
				word(out, 1);
				out.push_back(4); // String constant, including its encoded terminator.
				word(out, length);
				uint32 start = out.size();
				out.resize(start + length);
				memset(out.data() + start, 0, length);
				word(out, 0);
				word(out, 1);
				word(out, 31 | (1 << 15));
			}
			word(out, 1);
			word(out, 31 | (1 << 15));
			Diagnostic error;
			TS_ASSERT_EQUALS(validateTomiChunk(out, "strings", error), extra == 0);
			if (extra) {
				TS_ASSERT_EQUALS(error.prototype, 2U);
				TS_ASSERT(error.detail.contains("aggregate"));
			}
		}
	}
	void test_closure_capture_boundaries() {
		using namespace TelltaleFixtures;
		ByteBuffer out = guestChunk();
		out.resize(18);
		prototypeHeader(out);
		word(out, 0);
		word(out, 1);
		prototypeHeader(out, 1);
		word(out, 0);
		word(out, 0);
		word(out, 1);
		word(out, 31 | (1 << 15));
		word(out, 4);
		uint32 start = out.size();
		word(out, 41);
		word(out, 1); // capture parent's r0
		word(out, 1);
		word(out, 31 | (1 << 15));
		Diagnostic error;
		TS_ASSERT(validateTomiChunk(out, "capture", error));
		// JMP at pc 2 targets the capture descriptor at pc 1.
		WRITE_LE_UINT32(out.data() + start + 8, 25 | ((131071 - 2) << 6));
		TS_ASSERT(!validateTomiChunk(out, "capture", error));
		TS_ASSERT_EQUALS(error.pc, 2U);
		WRITE_LE_UINT32(out.data() + start + 4, 5); // Parent has no upvalue.
		TS_ASSERT(!validateTomiChunk(out, "capture", error));
		TS_ASSERT_EQUALS(error.pc, 1U);
		out.resize(start + 4);
		WRITE_LE_UINT32(out.data() + start - 4, 1);
		TS_ASSERT(!validateTomiChunk(out, "capture", error));
		TS_ASSERT_EQUALS(error.pc, 0U);
	}
	void test_all_truncated_prefixes() {
		auto bytes = TelltaleFixtures::guestChunk();
		Telltale::Diagnostic error;
		while (!bytes.empty()) {
			bytes.pop_back();
			TS_ASSERT(!Telltale::validateTomiChunk(bytes, "short", error));
		}
	}
};
