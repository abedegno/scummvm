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
#include "telltale/skeleton.h"

class TelltaleSkeletonTestSuite : public CxxTest::TestSuite {
	using Bytes = Telltale::ByteBuffer;
	using Skeleton = Telltale::Skeleton;
	using Reader = Telltale::SkeletonReader;
	using Diagnostic = Telltale::Diagnostic;

	static void hash(Bytes &bytes, uint64 value) {
		TelltaleFixtures::word(bytes, value & 0xffffffff);
		TelltaleFixtures::word(bytes, value >> 32);
	}

	static Bytes fixture() {
		using TelltaleFixtures::word;
		Bytes bytes((const byte *)"ERTM", 4);
		word(bytes, 5);
		hash(bytes, 0x26d936f7ff759d39ULL);
		word(bytes, 0x5811e27b);
		hash(bytes, 0xe9fa4a9e9d453359ULL);
		word(bytes, 0xd0e5f6fc);
		hash(bytes, 0x004f023463d89fb0ULL);
		word(bytes, 0x8472f3d3);
		hash(bytes, 0x634167ee598932b9ULL);
		word(bytes, 0x4538b540);
		hash(bytes, 0x84283cb979d71641ULL);
		word(bytes, 0x1d4adba7);
		word(bytes, 2);
		for (uint i = 0; i < 2; ++i) {
			hash(bytes, i + 20);
			hash(bytes, i ? 20 : 0x7dc5f26128ec8012ULL);
			word(bytes, i ? 0 : 0xffffffff);
			for (uint j = 0; j < 23; ++j)
				word(bytes, j == 0 ? 0x3f800000 : 0);
			word(bytes, i);
			if (i) {
				word(bytes, 4);
				bytes.push_back(Bytes((const byte *)"hand", 4));
				word(bytes, 0x3f000000);
			}
			word(bytes, 0);
		}
		return bytes;
	}

	static void reject(const Bytes &bytes) {
		Diagnostic error;
		Skeleton skeleton;
		skeleton.joints.resize(1);
		skeleton.joints[0].name = 777;
		TS_ASSERT(!Reader::parse(bytes, skeleton, error));
		TS_ASSERT(!error.code.empty());
		TS_ASSERT_EQUALS(skeleton.joints.size(), 1u);
		if (!skeleton.joints.empty())
			TS_ASSERT_EQUALS(skeleton.joints[0].name, 777u);
	}

public:
	void test_read_joint_links_and_weights() {
		Diagnostic error;
		Skeleton skeleton;
		error.code = "previous";
		TS_ASSERT(Reader::parse(fixture(), skeleton, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(skeleton.joints.size(), 2u);
		if (skeleton.joints.size() != 2)
			return;
		TS_ASSERT_EQUALS(skeleton.joints[0].parentIndex, -1);
		const auto &joint = skeleton.joints[1];
		TS_ASSERT_EQUALS(joint.name, 21u);
		TS_ASSERT_EQUALS(joint.parent, 20u);
		TS_ASSERT_EQUALS(joint.parentIndex, 0);
		TS_ASSERT_EQUALS(joint.components[0], 1.0f);
		TS_ASSERT_EQUALS(joint.groups.size(), 1u);
		if (!joint.groups.empty()) {
			TS_ASSERT_EQUALS(joint.groups[0].name, "hand");
			TS_ASSERT_EQUALS(joint.groups[0].weight, 0.5f);
		}
	}

	void test_group_weights_cover_signed_zero_and_subnormals() {
		for (uint32 bits : {0u, 0x80000000u, 1u, 0x007fffffu, 0x3f800000u}) {
			Bytes bytes = fixture();
			WRITE_LE_UINT32(bytes.data() + bytes.size() - 8, bits);
			Diagnostic error;
			Skeleton skeleton;
			TS_ASSERT(Reader::parse(bytes, skeleton, error));
			if (skeleton.joints.size() != 2 || skeleton.joints[1].groups.size() != 1) {
				TS_FAIL("Missing joint weight");
				continue;
			}
			uint32 stored;
			memcpy(&stored, &skeleton.joints[1].groups[0].weight, sizeof(stored));
			TS_ASSERT_EQUALS(stored, bits);
		}
		for (uint32 bits : {0x80000001u, 0x807fffffu, 0x80800000u, 0x3f800001u, 0x7f800000u, 0x7fc00000u}) {
			Bytes bytes = fixture();
			WRITE_LE_UINT32(bytes.data() + bytes.size() - 8, bits);
			reject(bytes);
		}
	}

	void test_rejects_truncated_prefixes_and_trailing_bytes() {
		Bytes bytes = fixture();
		bytes.push_back(0);
		reject(bytes);
		bytes.pop_back();
		while (!bytes.empty()) {
			bytes.pop_back();
			reject(bytes);
		}
	}

	void test_rejects_bad_descriptors_links_counts_and_components() {
		const uint32 offsets[] = {0, 4, 8, 64, 68, 68, 80, 88, 92, 188, 192, 200, 208, 300, 304, 308, 312, 316, 320};
		const uint32 values[] = {0, 4, 1, 1, 0, 0xffffffff, 0, 0, 0x7f800000, 1, 20, 3, 1, 0x7fc00000, 99, 0, 0, 0x40000000, 1};
		for (uint i = 0; i < ARRAYSIZE(offsets); ++i) {
			Bytes bytes = fixture();
			WRITE_LE_UINT32(bytes.data() + offsets[i], values[i]);
			reject(bytes);
		}
	}
};
