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

class TelltaleArchiveTestSuite : public CxxTest::TestSuite {
	using Buffer = Telltale::ByteBuffer;
	Telltale::Diagnostic error;
	void reject(Buffer data, Telltale::ReadLimits limits = Telltale::ReadLimits()) {
		Common::ScopedPtr<Telltale::TtarchArchive> archive(TelltaleFixtures::open(data, error, limits));
		TS_ASSERT(!archive.get());
		TS_ASSERT(!error.code.empty());
	}
	void rejectFinalBlock(const byte *replacement, uint32 size) {
		Buffer b = TelltaleFixtures::compressed();
		const uint32 firstSize = READ_LE_UINT32(b.data() + 20);
		const uint32 finalSize = READ_LE_UINT32(b.data() + 24);
		b.resize(b.size() - finalSize);
		b.push_back(Buffer(replacement, size));
		WRITE_LE_UINT32(b.data() + 24, size);
		WRITE_LE_UINT32(b.data() + 28, firstSize + size);
		Common::ScopedPtr<Telltale::TtarchArchive> archive(TelltaleFixtures::open(b, error));
		TS_ASSERT(archive.get());
		if (!archive)
			return;
		Common::ScopedPtr<Common::SeekableReadStream> stream(archive->createReadStreamForMember("Cross"));
		TS_ASSERT(stream.get());
		if (!stream)
			return;
		byte output[5];
		TS_ASSERT_EQUALS(stream->read(output, sizeof(output)), 2u);
		TS_ASSERT(stream->err());
	}

	class ProbeStream : public Common::MemoryReadStream {
	public:
		ProbeStream(const Buffer &b, bool &destroyed) : Common::MemoryReadStream(b.data(), b.size()), _destroyed(destroyed) {}
		~ProbeStream() { _destroyed = true; }
		uint32 read(void *dst, uint32 n) override {
			++reads;
			if (truncate && n) --n;
			return Common::MemoryReadStream::read(dst, n);
		}
		uint32 reads = 0;
		bool truncate = false;
	private:
		bool &_destroyed;
	};

public:
	void test_unsupported_mode() {
		Buffer b = TelltaleFixtures::fixture();
		WRITE_LE_UINT32(b.data() + 12, 3);
		reject(b);
		TS_ASSERT_EQUALS(error.code, "unsupported_archive");
	}
	void test_unsupported_version() {
		Buffer b = TelltaleFixtures::fixture();
		WRITE_LE_UINT32(b.data(), 9);
		reject(b);
		TS_ASSERT_EQUALS(error.code, "unsupported_archive");
	}
	void test_version8_uncompressed_table_and_payload() {
		Buffer data = TelltaleFixtures::version8Fixture();
		Common::ScopedPtr<Telltale::TtarchArchive> archive(TelltaleFixtures::open(data, error));
		TS_ASSERT(archive.get());
		if (!archive)
			return;
		Common::ScopedPtr<Common::SeekableReadStream> stream(archive->createReadStreamForMember("Alpha"));
		TS_ASSERT(stream.get());
		if (!stream)
			return;
		char output[3];
		TS_ASSERT_EQUALS(stream->read(output, sizeof(output)), sizeof(output));
		TS_ASSERT_SAME_DATA(output, "abc", sizeof(output));
	}
	void test_version8_compressed_table_and_block() {
		Buffer data = TelltaleFixtures::version8CompressedFixture();
		Common::ScopedPtr<Telltale::TtarchArchive> archive(TelltaleFixtures::open(data, error));
		TS_ASSERT(archive.get());
		if (!archive)
			return;
		Common::ScopedPtr<Common::SeekableReadStream> stream(archive->createReadStreamForMember("End"));
		TS_ASSERT(stream.get());
		if (!stream)
			return;
		char output[3];
		TS_ASSERT_EQUALS(stream->read(output, sizeof(output)), sizeof(output));
		TS_ASSERT_SAME_DATA(output, "BCD", sizeof(output));
	}
	void test_version8_reserved_header_fields_are_strict() {
		for (uint32 offset : {32u, 36u, 40u, 44u, 45u}) {
			Buffer data = TelltaleFixtures::version8Fixture();
			if (offset == 44)
				data[offset] = 1;
			else if (offset == 45)
				WRITE_LE_UINT32(data.data() + offset, 0xffffffff);
			else
				WRITE_LE_UINT32(data.data() + offset, 1);
			reject(data);
		}
	}
	void test_version8_requires_a_complete_table_and_payload() {
		for (Buffer data : {TelltaleFixtures::version8Fixture(), TelltaleFixtures::version8CompressedFixture()}) {
			while (!data.empty()) {
				data.resize(data.size() - 1);
				reject(data);
			}
		}
	}
	void test_version_fields_are_not_interchangeable() {
		Buffer v7 = TelltaleFixtures::fixture();
		Buffer v8 = TelltaleFixtures::version8Fixture();
		WRITE_LE_UINT32(v7.data(), 8);
		WRITE_LE_UINT32(v8.data(), 7);
		reject(v7);
		reject(v8);
	}
	void test_invalid_directory_count_has_a_specific_diagnostic() {
		Buffer data = TelltaleFixtures::version8Fixture();
		// A small count can also exceed the physical capacity of this table.
		for (uint32 count : {10u, 0xffffffffu}) {
			WRITE_LE_UINT32(data.data() + 49, count);
			reject(data);
			TS_ASSERT_EQUALS(error.code, "invalid_archive_table");
			TS_ASSERT_EQUALS(error.detail, "Invalid directory count");
		}
	}
	void test_short_block_read() {
		Buffer b = TelltaleFixtures::compressed();
		bool destroyed = false;
		ProbeStream source(b, destroyed);
		Common::ScopedPtr<Telltale::TtarchArchive> a(Telltale::TtarchArchive::open(&source, DisposeAfterUse::NO, Telltale::ReadLimits(), error));
		TS_ASSERT(a.get());
		if (!a) return;
		Common::ScopedPtr<Common::SeekableReadStream> s(a->createReadStreamForMember("Cross"));
		source.truncate = true;
		byte dst[5];
		TS_ASSERT_EQUALS(s->read(dst, sizeof(dst)), 0u);
		TS_ASSERT(s->err());
	}
	void test_lru_cache_budget() {
		for (uint32 blocks = 0; blocks <= 2; ++blocks) {
			Buffer b = TelltaleFixtures::compressed();
			bool destroyed = false;
			ProbeStream source(b, destroyed);
			Telltale::ReadLimits limits;
			limits.maxCacheBytes = blocks * 1024;
			Common::ScopedPtr<Telltale::TtarchArchive> a(Telltale::TtarchArchive::open(&source, DisposeAfterUse::NO, limits, error));
			TS_ASSERT(a.get());
			if (!a) return;
			Common::ScopedPtr<Common::SeekableReadStream> s(a->createReadStreamForMember("Cross"));
			byte dst[5];
			TS_ASSERT_EQUALS(s->read(dst, sizeof(dst)), 5u);
			const uint32 reads = source.reads;
			TS_ASSERT(s->seek(0));
			TS_ASSERT_EQUALS(s->read(dst, sizeof(dst)), 5u);
			TS_ASSERT_EQUALS(source.reads - reads, blocks == 2 ? 0u : 2u);
		}
	}
	void test_failed_factory_ownership() {
		Buffer bad;
		bad.push_back(0);
		for (int owned = 0; owned <= 1; ++owned) {
			bool destroyed = false;
			auto *s = new ProbeStream(bad, destroyed);
			TS_ASSERT(!Telltale::TtarchArchive::open(s, owned ? DisposeAfterUse::YES : DisposeAfterUse::NO, Telltale::ReadLimits(), error));
			TS_ASSERT_EQUALS(destroyed, owned != 0);
			if (!destroyed) delete s;
		}
	}
	void test_overlapping_spans() {
		for (uint32 offset = 0; offset < 2; ++offset) {
			Buffer b = TelltaleFixtures::fixture();
			WRITE_LE_UINT32(b.data() + b.size() - 11, offset);
			WRITE_LE_UINT32(b.data() + b.size() - 7, offset ? 2 : 3);
			reject(b);
		}
	}
	void test_independent_member_streams_survive_archive() {
		Buffer data = TelltaleFixtures::fixture();
		Common::ScopedPtr<Telltale::TtarchArchive> archive(TelltaleFixtures::open(data, error));
		TS_ASSERT(archive.get());
		if (!archive) return;
		Common::ArchiveMemberList list;
		TS_ASSERT_EQUALS(archive->listMembers(list), 2);
		Common::ScopedPtr<Common::SeekableReadStream> a(archive->createReadStreamForMember("Alpha"));
		Common::ScopedPtr<Common::SeekableReadStream> b(archive->createReadStreamForMember("Alpha"));
		archive.reset();
		TS_ASSERT(a.get() && b.get());
		if (!a || !b) return;
		TS_ASSERT(a->seek(-1, SEEK_END));
		TS_ASSERT_EQUALS(a->readByte(), 'c');
		TS_ASSERT_EQUALS(b->readByte(), 'a');
	}
	void test_two_distinct_members() {
		Buffer b = TelltaleFixtures::fixture("First", "Second", 0, 1);
		WRITE_LE_UINT32(b.data() + b.size() - 11, 1);
		WRITE_LE_UINT32(b.data() + b.size() - 7, 2);
		Common::ScopedPtr<Telltale::TtarchArchive> a(TelltaleFixtures::open(b, error));
		TS_ASSERT(a.get());
		if (!a) return;
		Common::ScopedPtr<Common::SeekableReadStream> first(a->createReadStreamForMember("First"));
		Common::ScopedPtr<Common::SeekableReadStream> second(a->createReadStreamForMember("Second"));
		TS_ASSERT(first.get() && second.get());
		if (!first || !second) return;
		TS_ASSERT_EQUALS(second->readByte(), 'b');
		TS_ASSERT_EQUALS(first->readByte(), 'a');
		TS_ASSERT_EQUALS(second->readByte(), 'c');
	}
	void test_oversized_header_counts() {
		Buffer b = TelltaleFixtures::compressed();
		WRITE_LE_UINT32(b.data() + 16, 0xffffffff);
		reject(b);
		b = TelltaleFixtures::fixture();
		WRITE_LE_UINT32(b.data() + 44, 0xffffffff);
		reject(b);
	}
	void test_empty_member() {
		Buffer data = TelltaleFixtures::fixture();
		Common::ScopedPtr<Telltale::TtarchArchive> archive(TelltaleFixtures::open(data, error));
		TS_ASSERT(archive.get());
		if (!archive) return;
		Common::ScopedPtr<Common::SeekableReadStream> s(archive->createReadStreamForMember("empty"));
		TS_ASSERT(s.get());
		if (s) TS_ASSERT_EQUALS(s->size(), 0);
	}
	void test_truncated_table() { Buffer b = TelltaleFixtures::fixture(); b.resize(52); reject(b); }
	void test_count_overflow() { Buffer b = TelltaleFixtures::fixture(); WRITE_LE_UINT32(b.data()+52, 0xffffffff); reject(b); }
	void test_offset_plus_size_overflow() { reject(TelltaleFixtures::fixture("Alpha", "Empty", 0xffffffff)); }
	void test_table_name_limit() { Telltale::ReadLimits l; l.maxNameBytes = 4; reject(TelltaleFixtures::fixture(), l); }
	void test_duplicate_normalized_name() { reject(TelltaleFixtures::fixture("Alpha", "ALPHA")); }
	void test_block_output_limit() { Telltale::ReadLimits l; l.maxBlockBytes = 1023; reject(TelltaleFixtures::compressed(), l); }
	void test_plaintext_compressed_table() {
		Buffer b = TelltaleFixtures::compressed();
		const uint32 tableOffset = 60;
		const uint32 storedSize = READ_LE_UINT32(b.data() + 56);
		const uint32 payloadOffset = tableOffset + storedSize;
		Buffer payload(b.data() + payloadOffset, b.size() - payloadOffset);
		Buffer table;
		TelltaleFixtures::word(table, 0);
		TelltaleFixtures::word(table, 1);
		TelltaleFixtures::record(table, "Cross", 1022, 5);
		b.resize(tableOffset);
		WRITE_LE_UINT32(b.data() + 56, table.size());
		b.push_back(table);
		b.push_back(payload);
		reject(b);
	}
	void test_plaintext_compressed_block() {
		const byte plain[] = {'B', 'C', 'D'};
		rejectFinalBlock(plain, sizeof(plain));
	}
	void test_gzip_compressed_block() {
		// gzip member containing BCD.
		const byte gzip[] = {
			0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0xff, 0x73, 0x72,
			0x76, 0x01, 0x00, 0xf3, 0x19, 0xba, 0x26, 0x03, 0x00, 0x00, 0x00
		};
		rejectFinalBlock(gzip, sizeof(gzip));
	}
	void test_actual_expansion_exceeds_block_size() {
		// A valid zlib stream encoding 1025 A bytes in a 1024-byte archive block.
		const byte oversized[] = {
			0x78, 0x9c, 0x73, 0x74, 0x1c, 0x05, 0xa3, 0x60, 0x14, 0x8c,
			0x58, 0x00, 0x00, 0xa8, 0xc9, 0x04, 0x51
		};
		rejectFinalBlock(oversized, sizeof(oversized));
	}
	void test_cross_block_and_bad_checksum() {
		for (int corrupt = 0; corrupt < 2; ++corrupt) {
			Buffer b = TelltaleFixtures::compressed();
			if (corrupt) b.back() ^= 1;
			Common::ScopedPtr<Telltale::TtarchArchive> a(TelltaleFixtures::open(b, error));
			TS_ASSERT(a.get());
			if (!a) return;
			Common::ScopedPtr<Common::SeekableReadStream> s(a->createReadStreamForMember("Cross"));
			TS_ASSERT(s.get());
			if (!s) return;
			char out[5];
			TS_ASSERT_EQUALS(s->read(out, 5), corrupt ? 2u : 5u);
			TS_ASSERT_EQUALS(s->err(), corrupt != 0);
			if (!corrupt) TS_ASSERT_SAME_DATA(out, "AABCD", 5);
		}
	}
};
