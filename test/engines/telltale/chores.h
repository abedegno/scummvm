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
#include "telltale/chores.h"

class TelltaleChoreTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using ChoreDefinition = Telltale::ChoreDefinition;
	using ChoreReader = Telltale::ChoreReader;
	using Diagnostic = Telltale::Diagnostic;

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;

	public:
		~Store() { close(); }

		bool add(const char *name, const ByteBuffer &payload, Diagnostic &error) {
			_archive = TelltaleFixtures::fixture(name, "empty", 0, payload.size());
			_archive.resize(_archive.size() - 3);
			_archive.push_back(payload);
			WRITE_LE_UINT32(_archive.data() + 20, payload.size());
			return mount("Authored", TelltaleFixtures::open(_archive, error), error);
		}
	};

	static ByteBuffer chore(const Common::String &name = "Authored.chore", uint32 descriptors = 17) {
		const byte descriptor[] = {0x57, 0x58, 0xb6, 0x2a, 0xe5, 0x5e, 0xb0, 0x72, 0x2e, 0x4b, 0xdd, 0xe7};
		ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, descriptors);
		bytes.push_back(ByteBuffer(descriptor, sizeof(descriptor)));
		bytes.resize(8 + 12 * descriptors);
		TelltaleFixtures::word(bytes, name.size());
		bytes.push_back(ByteBuffer((const byte *)name.c_str(), name.size()));
		bytes.push_back(0xff);
		bytes.push_back(0);
		return bytes;
	}

	static ByteBuffer playableChore(const Common::String &name, uint32 lengthBits = 0x3dcccccd) {
		static const struct { uint64 hash; uint32 fingerprint; } descriptors[] = {
			{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
			{0x84283cb979d71641ULL, 0x1d4adba7}, {0x4f023463d89fb0ULL, 0x8472f3d3},
			{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
			{0xcd9b448f1003e791ULL, 0x87b9d52b}, {0xca874e09192e2598ULL, 0x303ea0ee},
			{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xc16762f7763d62abULL, 0xbda12e25},
			{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
			{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4}
		};
		ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, ARRAYSIZE(descriptors));
		for (const auto &entry : descriptors) {
			byte encoded[12];
			WRITE_LE_UINT64(encoded, entry.hash);
			WRITE_LE_UINT32(encoded + 8, entry.fingerprint);
			bytes.push_back(ByteBuffer(encoded, sizeof(encoded)));
		}
		TelltaleFixtures::word(bytes, name.size());
		bytes.push_back(ByteBuffer((const byte *)name.c_str(), name.size()));
		const uint body = bytes.size();
		bytes.resize(body + 360);
		bytes[body] = 0x30;
		WRITE_LE_UINT32(bytes.data() + body + 1, lengthBits);
		for (uint i = 0; i < 3; ++i)
			WRITE_LE_UINT32(bytes.data() + body + 5 + i * 4, 1);
		return bytes;
	}

	static ByteBuffer legalChore(uint32 lengthBits = 0x40e2e719) {
		// Synthetic body with the observed Legal type metadata; no asset bytes are copied.
		static const struct { uint64 hash; uint32 fingerprint; } descriptors[] = {
			{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
			{0x84283cb979d71641ULL, 0x1d4adba7}, {0x4f023463d89fb0ULL, 0x8472f3d3},
			{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
			{0x6b070125830ef084ULL, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
			{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
			{0x2e6fe36f92e0e957ULL, 0xb25d00a7}, {0xd713bf2f0eef6fe0ULL, 0x34f09fe2},
			{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
			{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
			{0x849bd029b8fb3c04ULL, 0x973dc2c4}
		};
		ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, ARRAYSIZE(descriptors));
		for (const auto &entry : descriptors) {
			byte encoded[12];
			WRITE_LE_UINT64(encoded, entry.hash);
			WRITE_LE_UINT32(encoded + 8, entry.fingerprint);
			bytes.push_back(ByteBuffer(encoded, sizeof(encoded)));
		}
		const Common::String name = "ui_legal.chore";
		TelltaleFixtures::word(bytes, name.size());
		bytes.push_back(ByteBuffer((const byte *)name.c_str(), name.size()));
		const uint body = bytes.size();
		bytes.resize(body + 722);
		bytes[body] = 0x30;
		WRITE_LE_UINT32(bytes.data() + body + 1, lengthBits);
		WRITE_LE_UINT32(bytes.data() + body + 5, 2);
		WRITE_LE_UINT32(bytes.data() + body + 9, 2);
		WRITE_LE_UINT32(bytes.data() + body + 13, 1);
		return bytes;
	}

	static ByteBuffer menuTextChore(const Common::String &name, uint32 lengthBits = 0x3dcccccd) {
		static const struct { uint64 hash; uint32 fingerprint; } descriptors[] = {
			{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
			{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
			{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
			{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
			{0x849bd029b8fb3c04ULL, 0x973dc2c4}
		};
		ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, ARRAYSIZE(descriptors));
		for (const auto &entry : descriptors) {
			byte encoded[12];
			WRITE_LE_UINT64(encoded, entry.hash);
			WRITE_LE_UINT32(encoded + 8, entry.fingerprint);
			bytes.push_back(ByteBuffer(encoded, sizeof(encoded)));
		}
		TelltaleFixtures::word(bytes, name.size());
		bytes.push_back(ByteBuffer((const byte *)name.c_str(), name.size()));
		const uint body = bytes.size();
		bytes.resize(body + 301);
		bytes[body] = 0x30;
		WRITE_LE_UINT32(bytes.data() + body + 1, lengthBits);
		for (uint i = 0; i < 3; ++i)
			WRITE_LE_UINT32(bytes.data() + body + 5 + i * 4, 1);
		return bytes;
	}

public:
	void test_menu_text_chore_playback_length_from_exact_layout() {
		for (const auto &name : {"ui_menu_text_select.chore", "ui_menu_text_deselect.chore"}) {
			Diagnostic error;
			ChoreDefinition parsed;
			TS_ASSERT(ChoreReader::parse(menuTextChore(name), parsed, error));
			float length = -1;
			TS_ASSERT(ChoreReader::playbackLength(parsed, length, error));
			TS_ASSERT_EQUALS(length, 0.10000000149011612f);
		}
	}

	void test_menu_text_chore_playback_rejects_malformed_variants_transactionally() {
		const Common::String name = "ui_menu_text_deselect.chore";
		const ByteBuffer good = menuTextChore(name);
		const uint body = 8 + 9 * 12 + 4 + name.size();
		for (uint variation = 0; variation < 14; ++variation) {
			ByteBuffer bytes = good;
			Common::String memberName = name;
			switch (variation) {
			case 0: WRITE_LE_UINT32(bytes.data() + 4, 8); break;
			case 1: bytes[8 + 3 * 12] ^= 1; break;
			case 2: bytes[8 + 3 * 12 + 8] ^= 1; break;
			case 3: bytes.resize(body + 300); break;
			case 4: bytes.push_back(0); break;
			case 5: bytes[body] = 0; break;
			case 6: WRITE_LE_UINT32(bytes.data() + body + 5, 2); break;
			case 7: WRITE_LE_UINT32(bytes.data() + body + 9, 2); break;
			case 8: WRITE_LE_UINT32(bytes.data() + body + 13, 2); break;
			case 9: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7f800000); break;
			case 10: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7fc00000); break;
			case 11: WRITE_LE_UINT32(bytes.data() + body + 1, 0xbf800000); break;
			case 12: memberName = "other.chore"; break;
			case 13:
				for (uint j = 0; j < 12; ++j) {
					const byte saved = bytes[8 + 3 * 12 + j];
					bytes[8 + 3 * 12 + j] = bytes[8 + 4 * 12 + j];
					bytes[8 + 4 * 12 + j] = saved;
				}
				break;
			}
			ChoreDefinition parsed{memberName, bytes};
			Diagnostic error;
			float length = 3.5f;
			TS_ASSERT(!ChoreReader::playbackLength(parsed, length, error));
			TS_ASSERT_EQUALS(length, 3.5f);
			TS_ASSERT(!error.code.empty());
		}
	}

	void test_legal_playback_length_from_exact_versioned_layout() {
		Diagnostic error;
		ChoreDefinition parsed;
		TS_ASSERT(ChoreReader::parse(legalChore(), parsed, error));
		float length = -1;
		TS_ASSERT(ChoreReader::playbackLength(parsed, length, error));
		TS_ASSERT_EQUALS(length, 7.090710163116455f);
		TS_ASSERT(error.code.empty());
	}

	void test_legal_playback_respects_case_insensitive_resource_identity() {
		ByteBuffer bytes = legalChore();
		const char *upper = "UI_LEGAL.CHORE";
		memcpy(bytes.data() + 216, upper, 14);
		ChoreDefinition parsed{"ui_legal.chore", bytes};
		Diagnostic error;
		float length = -1;
		TS_ASSERT(ChoreReader::playbackLength(parsed, length, error));
		TS_ASSERT_EQUALS(length, 7.090710163116455f);
	}

	void test_legal_playback_rejects_malformed_variants_transactionally() {
		const ByteBuffer good = legalChore();
		for (uint variation = 0; variation < 14; ++variation) {
			ByteBuffer bytes = good;
			const uint body = 230;
			Common::String memberName = "ui_legal.chore";
			switch (variation) {
			case 0: bytes[8 + 6 * 12] ^= 1; break;
			case 1: bytes[8 + 16 * 12 + 8] ^= 1; break;
			case 2: bytes.resize(body + 721); break;
			case 3: bytes.push_back(0); break;
			case 4: bytes[body] = 0; break;
			case 5: WRITE_LE_UINT32(bytes.data() + body + 5, 1); break;
			case 6: WRITE_LE_UINT32(bytes.data() + body + 9, 1); break;
			case 7: WRITE_LE_UINT32(bytes.data() + body + 13, 2); break;
			case 8: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7f800000); break;
			case 9: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7fc00000); break;
			case 10: WRITE_LE_UINT32(bytes.data() + body + 1, 0xbf800000); break;
			case 11: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7f7fffff); break;
			case 12: memberName = "other.chore"; break;
			case 13: bytes.resize(8 + 17 * 12 + 4); break;
			}
			ChoreDefinition parsed{memberName, bytes};
			Diagnostic error;
			float length = 3.5f;
			TS_ASSERT(!ChoreReader::playbackLength(parsed, length, error));
			TS_ASSERT_EQUALS(length, 3.5f);
			TS_ASSERT(!error.code.empty());
		}
	}
	void test_playback_length_from_observed_chore_layouts() {
		for (const auto &name : {"ui_dialog_choiceDeselect.chore", "ui_dialog_choiceSelect.chore"}) {
			Diagnostic error;
			ChoreDefinition chore;
			const ByteBuffer bytes = playableChore(name);
			TS_ASSERT_EQUALS(bytes.size(), Common::String(name).contains("Deselect") ? 570u : 568u);
			TS_ASSERT(ChoreReader::parse(bytes, chore, error));
			float length = -1;
			TS_ASSERT(ChoreReader::playbackLength(chore, length, error));
			TS_ASSERT_EQUALS(length, 0.10000000149011612f);
			TS_ASSERT(error.code.empty());
		}
		Diagnostic error;
		ChoreDefinition different;
		TS_ASSERT(ChoreReader::parse(playableChore("Different.chore", 0x3fa00000), different, error));
		float length = -1;
		TS_ASSERT(ChoreReader::playbackLength(different, length, error));
		TS_ASSERT_EQUALS(length, 1.25f);
	}

	void test_playback_length_rejects_invalid_layout_transactionally() {
		const ByteBuffer good = playableChore("ui_dialog_choiceDeselect.chore");
		for (uint variation = 0; variation < 11; ++variation) {
			ByteBuffer bytes = good;
			const uint body = 210;
			switch (variation) {
			case 0: WRITE_LE_UINT32(bytes.data() + 4, 13); break;
			case 1: bytes[8 + 5 * 12] ^= 1; break;
			case 2: bytes[8 + 5 * 12 + 8] ^= 1; break;
			case 3: bytes.resize(body + 4); break;
			case 4: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7f800000); break;
			case 5: WRITE_LE_UINT32(bytes.data() + body + 1, 0xbf800000); break;
			case 6: bytes[body] = 0; break;
			case 7: bytes.resize(8 + 12 * 14 + 4); break;
			case 8: bytes.resize(body + 359); break;
			case 9: WRITE_LE_UINT32(bytes.data() + body + 9, 0); break;
			case 10: WRITE_LE_UINT32(bytes.data() + body + 1, 0x7fc00000); break;
			}
			ChoreDefinition chore;
			Diagnostic error;
			chore.filename = "ui_dialog_choiceDeselect.chore";
			chore.bytes = bytes;
			float length = 3.5f;
			TS_ASSERT(!ChoreReader::playbackLength(chore, length, error));
			TS_ASSERT_EQUALS(length, 3.5f);
			TS_ASSERT(!error.code.empty());
		}
	}

	void test_four_observed_descriptor_counts_preserve_opaque_bytes() {
		static const uint32 counts[] = {17, 17, 22, 22};
		static const char *const names[] = {"FadeA.chore", "FadeB.chore", "RevealA.chore", "RevealB.chore"};
		for (uint i = 0; i < ARRAYSIZE(counts); ++i) {
			Diagnostic error;
			ChoreDefinition result;
			ByteBuffer bytes = chore(names[i], counts[i]);
			TS_ASSERT(ChoreReader::parse(bytes, result, error));
			TS_ASSERT_EQUALS(result.filename, names[i]);
			TS_ASSERT(result.bytes == bytes);
		}
	}

	void test_load_accepts_mixed_case_and_retains_internal_name() {
		Store store;
		Diagnostic error;
		ChoreDefinition result;
		const ByteBuffer bytes = chore();
		TS_ASSERT(store.add("authored.chore", bytes, error));
		TS_ASSERT(ChoreReader::load(store, "AuThOrEd.ChOrE", result, error));
		TS_ASSERT_EQUALS(result.filename, "Authored.chore");
		TS_ASSERT(result.bytes == bytes);
	}

	void test_rejects_header_type_and_fingerprint_independently() {
		Diagnostic error;
		ChoreDefinition result;
		for (uint offset : {0u, 8u, 16u}) {
			ByteBuffer bytes = chore();
			bytes[offset] ^= 1;
			TS_ASSERT(!ChoreReader::parse(bytes, result, error));
			TS_ASSERT_EQUALS(error.code, "unsupported_chore");
		}
	}

	void test_rejects_invalid_descriptor_counts_and_truncated_table() {
		Diagnostic error;
		ChoreDefinition result;
		for (uint32 count : {0u, 65u, 0xffffffffu}) {
			ByteBuffer bytes = chore();
			WRITE_LE_UINT32(bytes.data() + 4, count);
			TS_ASSERT(!ChoreReader::parse(bytes, result, error));
			TS_ASSERT_EQUALS(error.code, "chore_descriptor_count");
		}
		ByteBuffer bytes = chore();
		bytes.resize(211);
		TS_ASSERT(!ChoreReader::parse(bytes, result, error));
		TS_ASSERT_EQUALS(error.code, "chore_descriptor_count");
	}

	void test_rejects_truncated_name_length_and_contents() {
		Diagnostic error;
		ChoreDefinition result;
		for (uint size : {6u, 214u, 224u}) {
			ByteBuffer bytes = chore();
			bytes.resize(size);
			TS_ASSERT(!ChoreReader::parse(bytes, result, error));
			TS_ASSERT_EQUALS(error.code, "truncated_chore");
		}
	}

	void test_rejects_invalid_request_and_internal_filenames() {
		Store store;
		Diagnostic error;
		ChoreDefinition result;
		static const Common::String invalid[] = {
			"", ".chore", "..chore", "...chore", "plain", "s.any", "../s.chore", "a\\s.chore", "a:s.chore",
			Common::String("a\0b.chore", 9)
		};
		for (const auto &name : invalid) {
			TS_ASSERT(!ChoreReader::parse(chore(name), result, error));
			TS_ASSERT_EQUALS(error.code, "invalid_chore_name");
			TS_ASSERT(!ChoreReader::load(store, name, result, error));
			TS_ASSERT_EQUALS(error.code, "invalid_chore_name");
		}
		Common::String longName;
		for (uint i = 0; i < 250; ++i)
			longName += 'a';
		longName += ".chore";
		TS_ASSERT(!ChoreReader::parse(chore(longName), result, error));
		TS_ASSERT_EQUALS(error.code, "invalid_chore_name");
		TS_ASSERT(!ChoreReader::load(store, longName, result, error));
		TS_ASSERT_EQUALS(error.code, "invalid_chore_name");
	}

	void test_enforces_size_limit_at_parse_and_resource_read() {
		Store store;
		Diagnostic error;
		ChoreDefinition result;
		ByteBuffer bytes = chore();
		bytes.resize(1024 * 1024);
		TS_ASSERT(ChoreReader::parse(bytes, result, error));
		bytes.push_back(0);
		TS_ASSERT(!ChoreReader::parse(bytes, result, error));
		TS_ASSERT_EQUALS(error.code, "chore_size");
		TS_ASSERT(store.add("authored.chore", bytes, error));
		TS_ASSERT(!ChoreReader::load(store, "authored.chore", result, error));
		TS_ASSERT_EQUALS(error.code, "member_size");
	}

	void test_failed_parse_and_load_leave_prior_record_intact() {
		Store store;
		Diagnostic error;
		ChoreDefinition result;
		const ByteBuffer original = chore("Previous.chore");
		TS_ASSERT(ChoreReader::parse(original, result, error));
		TS_ASSERT(store.add("Different.chore", chore(), error));
		TS_ASSERT(!ChoreReader::load(store, "Different.chore", result, error));
		TS_ASSERT_EQUALS(error.code, "chore_name_mismatch");
		TS_ASSERT_EQUALS(error.resource, "Different.chore");
		TS_ASSERT_EQUALS(result.filename, "Previous.chore");
		TS_ASSERT(result.bytes == original);
		TS_ASSERT(!ChoreReader::load(store, "Missing.chore", result, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT_EQUALS(result.filename, "Previous.chore");
		TS_ASSERT(result.bytes == original);
		ByteBuffer invalid = chore();
		invalid[0] = 0;
		TS_ASSERT(!ChoreReader::parse(invalid, result, error));
		TS_ASSERT_EQUALS(result.filename, "Previous.chore");
		TS_ASSERT(result.bytes == original);
	}
};
