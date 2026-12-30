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
#include "test/engines/telltale/fixtures.h"
#include "telltale/resources.h"

class TelltaleResourceTestSuite : public CxxTest::TestSuite {
	class Store : public Telltale::ResourceStore {
	public:
		using ResourceStore::mount;
	};
	Store store;
	Telltale::Diagnostic error;
	Telltale::ByteBuffer output;
	Common::String provenance;
public:
	void tearDown() override { store.close(); }
	void test_case_normalization() {
		auto b = TelltaleFixtures::fixture();
		TS_ASSERT(store.mount("MiXeD", TelltaleFixtures::open(b, error), error));
		TS_ASSERT(store.read("aLpHa", output, provenance, error));
		TS_ASSERT_EQUALS(output.size(), 3u);
		if (output.size() == 3) TS_ASSERT_SAME_DATA(output.data(), "abc", 3);
		TS_ASSERT_EQUALS(provenance, "MiXeD");
	}
	void test_member_name_keeps_archive_case_without_opening_the_stream() {
		auto bytes = TelltaleFixtures::fixture("Line.Anm", "Test.VOX");
		TS_ASSERT(store.mount("Speech", TelltaleFixtures::open(bytes, error), error));
		TS_ASSERT_EQUALS(store.memberName("line.anm"), "Line.Anm");
		TS_ASSERT_EQUALS(store.memberName("TEST.vox"), "Test.VOX");
		TS_ASSERT(store.memberName("missing.vox").empty());
		TS_ASSERT(store.memberName("../Line.Anm").empty());
		store.close();
		TS_ASSERT(store.memberName("Test.VOX").empty());
	}

	void test_ambiguous_cross_archive_member() {
		auto a = TelltaleFixtures::fixture();
		auto b = TelltaleFixtures::fixture("ALPHA", "Other");
		TS_ASSERT(store.mount("First", TelltaleFixtures::open(a, error), error));
		TS_ASSERT(!store.mount("Second", TelltaleFixtures::open(b, error), error));
		TS_ASSERT_EQUALS(error.code, "ambiguous_resource");
		TS_ASSERT(!store.read("Other", output, provenance, error));
	}
	void test_missing_script() {
		TS_ASSERT(!store.readScript("Missing.lua", output, provenance, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT_EQUALS(error.resource, "Missing.lenc");
	}
	void test_failed_read_clears_output() {
		output.push_back(42);
		provenance = "stale";
		TS_ASSERT(!store.read("../Alpha", output, provenance, error));
		TS_ASSERT_EQUALS(error.code, "invalid_name");
		TS_ASSERT(output.empty() && provenance.empty());
		TS_ASSERT(!store.readScript("C:\\alpha.lua", output, provenance, error));
		TS_ASSERT_EQUALS(error.code, "invalid_name");
	}
	void test_double_close_and_reopen() {
		auto b = TelltaleFixtures::fixture();
		TS_ASSERT(store.mount("One", TelltaleFixtures::open(b, error), error));
		store.close();
		store.close();
		TS_ASSERT(!store.read("Alpha", output, provenance, error));
		TS_ASSERT(store.mount("Two", TelltaleFixtures::open(b, error), error));
		TS_ASSERT(store.read("Alpha", output, provenance, error));
		TS_ASSERT_EQUALS(provenance, "Two");
	}
	void test_retail_script_header() {
		// Independently encrypted admitted header followed by authored ASCII "fixture".
		const byte encrypted[] = {
			0x55, 0x68, 0xd5, 0x12, 0x9f, 0x35, 0xee, 0xd5, 0x36, 0xc5, 0x9f, 0x2b, 0xf2,
			0x0d, 0x2f, 0x06, 0x85, 0xdb, 0x2f, 0x32, 0x9c, 0x46, 0x00, 0xda, 0x65
		};
		auto b = TelltaleFixtures::fixture("Test.lenc", "Empty", 0, sizeof(encrypted));
		b.resize(b.size() - 3);
		b.push_back(Telltale::ByteBuffer(encrypted, sizeof(encrypted)));
		WRITE_LE_UINT32(b.data() + 20, sizeof(encrypted));
		for (int corrupt = 0; corrupt < 2; ++corrupt) {
			if (corrupt) b[b.size() - sizeof(encrypted)] ^= 1;
			TS_ASSERT(store.mount("Data", TelltaleFixtures::open(b, error), error));
			TS_ASSERT_EQUALS(store.readScript("tEst.LuA", output, provenance, error), !corrupt);
			if (corrupt) {
				TS_ASSERT_EQUALS(error.code, "unsupported_chunk");
				TS_ASSERT(output.empty() && provenance.empty());
			} else {
				TS_ASSERT_EQUALS(output.size(), sizeof(encrypted));
				if (output.size() == sizeof(encrypted)) TS_ASSERT_SAME_DATA(output.data() + 18, "fixture", 7);
			}
			store.close();
		}
	}
};
