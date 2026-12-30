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
#include "telltale/ui_text.h"

class TelltaleUITextTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using UITextReader = Telltale::UITextReader;

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;

	public:
		~Store() { close(); }

		bool add(const ByteBuffer &dialog, const ByteBuffer &database, Diagnostic &error,
		         const char *second = "English.langdb") {
			ByteBuffer table;
			TelltaleFixtures::word(table, 0);
			TelltaleFixtures::word(table, 2);
			TelltaleFixtures::record(table, "Sample.dlg", 0, dialog.size());
			TelltaleFixtures::record(table, second, dialog.size(), database.size());
			for (uint32 n : {7u, 0u, 2u, 1u, 0u, dialog.size() + database.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				TelltaleFixtures::word(_archive, n);
			_archive.push_back(table);
			_archive.push_back(dialog);
			_archive.push_back(database);
			return mount("Authored", TelltaleFixtures::open(_archive, error), error);
		}
	};

	static void type(ByteBuffer &bytes, uint64 hash, uint32 version) {
		TelltaleFixtures::word(bytes, (uint32)hash);
		TelltaleFixtures::word(bytes, (uint32)(hash >> 32));
		TelltaleFixtures::word(bytes, version);
	}

	static void string(ByteBuffer &bytes, const Common::String &text) {
		TelltaleFixtures::word(bytes, text.size());
		bytes.push_back(ByteBuffer((const byte *)text.c_str(), text.size()));
	}

	static void node(ByteBuffer &bytes, uint32 id, const Common::String &label, uint32 ref) {
		TelltaleFixtures::word(bytes, 5);
		TelltaleFixtures::word(bytes, id);
		TelltaleFixtures::word(bytes, 0);
		bytes.push_back('0');
		for (uint i = 0; i < 4; ++i)
			TelltaleFixtures::word(bytes, 0);
		string(bytes, label);
		TelltaleFixtures::word(bytes, ref);
	}

	enum DialogVariant { kNormal, kDescendingIndex, kDescendingRecords, kHighBitPath };

	static ByteBuffer dialog(const Common::String &second = "Quiet", uint32 ref = 0x100, DialogVariant variant = kNormal) {
		ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, 5);
		type(bytes, 0x2889e11388057333ULL, 0xf282d961);
		type(bytes, 0x1c60016d94ab64b0ULL, 0x9ef3e0bc);
		type(bytes, 0xa8dbc2eed698f1f7ULL, 0xb014c00c);
		type(bytes, 0x84283cb979d71641ULL, 0x1d4adba7);
		type(bytes, 0x642be32f4f601913ULL, 0xe11333b3);
		for (uint32 n : {1, 1, 1, 1, 1, 15, 1, 0, 0, 4, 11, 15, 7, 13, 56})
			TelltaleFixtures::word(bytes, n);
		string(bytes, variant == kHighBitPath ? "dialogs\\S\xa9mple.dlg" : "dialogs\\Sample.dlg");
		for (uint32 n : {0, 0, 0, 0, 0, 0, 4, 7, variant == kDescendingIndex ? 13 : 11,
		                 variant == kDescendingIndex ? 11 : 13, 15})
			TelltaleFixtures::word(bytes, n);
		node(bytes, 0x700, "Signal", 0x180);
		node(bytes, variant == kDescendingRecords ? 0x800 : 0x780, "== Group ==", 0xffffffff);
		node(bytes, variant == kDescendingRecords ? 0x780 : 0x800, "== Group ==", 0xffffffff);
		node(bytes, 0x880, second, ref);
		return bytes;
	}

	static void row(ByteBuffer &bytes, uint32 id, uint32 record, const Common::String &text,
	                const Common::String &speaker = "Voice", const Common::String &animation = "test.anm",
	                const Common::String &voice = "test.wav") {
		TelltaleFixtures::word(bytes, id);
		TelltaleFixtures::word(bytes, record);
		string(bytes, speaker);
		string(bytes, text);
		string(bytes, animation);
		string(bytes, voice);
		bytes.push_back('1');
		bytes.push_back('0');
		bytes.push_back('0');
		TelltaleFixtures::word(bytes, 8);
	}

	static ByteBuffer database(uint32 middle = 0x180, uint32 last = 0x200,
	                           const char *speaker = "Voice", const char *animation = "test.anm", const char *voice = "test.wav") {
		ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, 3);
		type(bytes, 0x2d0ec64e3f776c29ULL, 0xe773ecff);
		type(bytes, 0xbe89eb598ebb294dULL, 0xa262115c);
		type(bytes, 0x84283cb979d71641ULL, 0x1d4adba7);
		TelltaleFixtures::word(bytes, 3);
		row(bytes, 0x100, 0x100, "");
		row(bytes, middle, 0x100, "Raw \xa9\nNext");
		row(bytes, last, last, "Tail", speaker, animation, voice);
		return bytes;
	}

	void reject(const ByteBuffer &dlg, const ByteBuffer &db, const char *resource, const char *code = nullptr) {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add(dlg, db, error));
		Common::String result = "Prior";
		TS_ASSERT(!UITextReader::lookup(store, "sample.dlg", "Signal", result, error));
		TS_ASSERT_EQUALS(result, "Prior");
		TS_ASSERT_EQUALS(error.resource, resource);
		TS_ASSERT(!error.code.empty());
		if (code)
			TS_ASSERT_EQUALS(error.code, code);
	}

public:
	void test_choice_and_subtitle_hide_performance_directions() {
		Telltale::LanguageEntry entry;
		entry.text = "{Surprise} A message[turns] for me?";
		Common::String text;
		TS_ASSERT(entry.displayText(text));
		TS_ASSERT_EQUALS(text, "A message for me?");
		TS_ASSERT_EQUALS(entry.text, "{Surprise} A message[turns] for me?");
		entry.text = "Unfinished [direction";
		TS_ASSERT(!entry.displayText(text));
	}

	void test_catalog_retains_raw_metadata_by_map_id_and_accepts_empty_fields() {
		Telltale::LanguageCatalog catalog;
		Store store;
		Diagnostic error;
		TS_ASSERT(!catalog.find(0x180));
		TS_ASSERT(store.add(dialog(), database(0x180, 0x200, "", "", ""), error));
		error.code = "old";
		TS_ASSERT(catalog.load(store, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(error.resource.empty());
		TS_ASSERT_EQUALS(catalog.size(), 3U);
		for (uint32 id : {0U, 0xffU, 0x170U, 0x201U, 0xffffffffU})
			TS_ASSERT(!catalog.find(id));
		const auto *entry = catalog.find(0x180);
		TS_ASSERT(entry && catalog.find(0x100) && catalog.find(0x200));
		if (!entry || !catalog.find(0x100) || !catalog.find(0x200))
			return;
		TS_ASSERT_EQUALS(entry->id, 0x180U);
		TS_ASSERT_EQUALS(entry->record, 0x100U);
		TS_ASSERT_EQUALS(entry->speaker, "Voice");
		TS_ASSERT_EQUALS(entry->text, "Raw \xa9\nNext");
		TS_ASSERT_EQUALS(entry->animation, "test.anm");
		TS_ASSERT_EQUALS(entry->voice, "test.wav");
		TS_ASSERT_EQUALS(entry->flags, 8U);
		TS_ASSERT(entry->tags[0] && !entry->tags[1] && !entry->tags[2]);
		TS_ASSERT(catalog.find(0x100)->text.empty());
		TS_ASSERT(catalog.find(0x200)->speaker.empty());
		TS_ASSERT(catalog.find(0x200)->animation.empty());
		TS_ASSERT(catalog.find(0x200)->voice.empty());
	}

	void test_catalog_replacement_is_transactional_through_eof_and_missing_resource() {
		Telltale::LanguageCatalog catalog;
		Diagnostic error;
		TS_ASSERT(catalog.parse(database(), error));
		const auto *entry = catalog.find(0x180);
		TS_ASSERT(entry);
		ByteBuffer bytes = database(0x140);
		for (uint i = 0; i < bytes.size(); ++i) {
			TS_ASSERT(!catalog.parse(ByteBuffer(bytes.data(), i), error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT_EQUALS(error.resource, "english.langdb");
		}
		bytes.push_back(0);
		TS_ASSERT(!catalog.parse(bytes, error));
		TS_ASSERT(!catalog.parse(database(0x140, 0x140), error));
		bytes.resize(2 * 1024 * 1024 + 1);
		TS_ASSERT(!catalog.parse(bytes, error));
		Store empty;
		TS_ASSERT(!catalog.load(empty, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT(catalog.find(0x180) == entry);
		TS_ASSERT(!catalog.find(0x140));
		TS_ASSERT(catalog.parse(database(0x140), error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(error.resource.empty());
		TS_ASSERT(!catalog.find(0x180));
		TS_ASSERT(catalog.find(0x140));
	}

	void test_rejects_invalid_language_metadata_even_after_the_requested_entry() {
		for (const char *name : {"../a.anm", "a\\b.anm", "a.wav", ".anm", "\xff.anm", "a:.anm", ""})
			reject(dialog(), database(0x180, 0x200, "Voice", name), "english.langdb", "ui_langdb_record");
		for (const char *name : {"../a.wav", "a\\b.wav", "a.anm", ".wav", "\xff.wav", "a:.wav", ""})
			reject(dialog(), database(0x180, 0x200, "Voice", "test.anm", name), "english.langdb", "ui_langdb_record");
		reject(dialog(), database(0x180, 0x200, "\x80"), "english.langdb", "ui_langdb_record");
	}

	void test_resolves_case_insensitive_keys_by_language_map_id_and_retains_encoding() {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add(dialog(), database(), error));
		Common::String text;
		error.code = "old";
		TS_ASSERT(UITextReader::lookup(store, "SaMPle.DLG", "siGnaL", text, error));
		TS_ASSERT_EQUALS(text, "Raw \xa9\nNext");
		TS_ASSERT(error.code.empty());
		TS_ASSERT(error.resource.empty());
		TS_ASSERT(UITextReader::lookup(store, "sample.dlg", "Quiet", text, error));
		TS_ASSERT(text.empty());
	}

	void test_rejects_invalid_names_missing_resources_and_nontext_keys() {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add(dialog(), database(), error, "other.langdb"));
		Common::String text = "Prior";
		for (const char *name : {"../sample.dlg", ".dlg", "word.txt", "a\\b.dlg"}) {
			TS_ASSERT(!UITextReader::lookup(store, name, "Signal", text, error));
			TS_ASSERT_EQUALS(error.code, "ui_dialog_name");
		}
		for (const char *key : {"", "Absent", "== Group =="}) {
			TS_ASSERT(!UITextReader::lookup(store, "sample.dlg", key, text, error));
			TS_ASSERT_EQUALS(error.code, "ui_text_key");
		}
		TS_ASSERT(!UITextReader::lookup(store, "sample.dlg", Common::String("Signal\0X", 8), text, error));
		TS_ASSERT_EQUALS(error.code, "ui_text_key");
		TS_ASSERT(!UITextReader::lookup(store, "absent.dlg", "Signal", text, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT_EQUALS(error.resource, "absent.dlg");
		TS_ASSERT(!UITextReader::lookup(store, "sample.dlg", "Signal", text, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT_EQUALS(error.resource, "english.langdb");
		TS_ASSERT_EQUALS(text, "Prior");
	}

	void test_rejects_duplicate_and_dangling_keys_even_after_a_match() {
		reject(dialog("siGNal"), database(), "sample.dlg");
		reject(dialog(Common::String("A\0B", 3)), database(), "sample.dlg");
		reject(dialog("Quiet", 0xffffffff), database(), "sample.dlg");
		reject(dialog("Quiet", 0x300), database(), "english.langdb", "ui_text_reference");
		reject(database(), dialog(), "sample.dlg");
		reject(dialog(), database(0x180, 0x180), "english.langdb", "ui_langdb_record");
		reject(dialog(), database(0x140), "english.langdb", "ui_text_reference");
	}

	void test_rejects_high_bit_identifiers_before_resource_lookup_and_case_folding() {
		Store store;
		Diagnostic error;
		Common::String text = "Prior";
		for (const char *name : {"\x80test.dlg", "sa\xa9mple.dlg", "sample.\x81lg"}) {
			TS_ASSERT(!UITextReader::lookup(store, name, "Signal", text, error));
			TS_ASSERT_EQUALS(error.code, "ui_dialog_name");
		}
		for (const char *key : {"\x80ignal", "Sig\xa9nal"}) {
			TS_ASSERT(!UITextReader::lookup(store, "sample.dlg", key, text, error));
			TS_ASSERT_EQUALS(error.code, "ui_text_key");
			reject(dialog(key), database(), "sample.dlg", "ui_dialog_record");
		}
		reject(dialog("Quiet", 0x100, kHighBitPath), database(), "sample.dlg", "ui_dialog_format");
		TS_ASSERT_EQUALS(text, "Prior");
	}

	void test_rejects_descending_distinct_indices_record_ids_and_language_keys() {
		reject(dialog("Quiet", 0x100, kDescendingIndex), database(), "sample.dlg", "ui_dialog_index");
		reject(dialog("Quiet", 0x100, kDescendingRecords), database(), "sample.dlg", "ui_dialog_record");
		reject(dialog(), database(0x200, 0x180), "english.langdb", "ui_langdb_record");
	}

	void test_rejects_malformed_headers_indices_lengths_and_flags() {
		const uint dialogHeader = 8 + 5 * 12;
		const uint databaseHeader = 8 + 3 * 12;
		for (uint offset : {0u, 4u, 8u, 16u, dialogHeader + 20, dialogHeader + 36, dialogHeader + 40,
		                    dialogHeader + 60, dialogHeader + 64}) {
			ByteBuffer bytes = dialog();
			WRITE_LE_UINT32(bytes.data() + offset, 0xffffffff);
			reject(bytes, database(), "sample.dlg");
		}
		for (uint offset : {0u, 4u, 8u, 16u, databaseHeader, databaseHeader + 12, databaseHeader + 21}) {
			ByteBuffer bytes = database();
			WRITE_LE_UINT32(bytes.data() + offset, 0xffffffff);
			reject(dialog(), bytes, "english.langdb");
		}
		ByteBuffer bad = dialog();
		WRITE_LE_UINT32(bad.data() + dialogHeader + 40, 15);
		reject(bad, database(), "sample.dlg");
		bad = database();
		bad[bad.size() - 7] = '2';
		reject(dialog(), bad, "english.langdb");
		bad = database();
		bad.back() = 1;
		reject(dialog(), bad, "english.langdb");
	}

	void test_enforces_resource_read_limits() {
		ByteBuffer oversized;
		oversized.resize(256 * 1024 + 1);
		reject(oversized, database(), "sample.dlg", "member_size");
		oversized.resize(2 * 1024 * 1024 + 1);
		reject(dialog(), oversized, "english.langdb", "member_size");
	}

	void test_rejects_every_truncated_prefix_and_trailing_bytes() {
		ByteBuffer dlg = dialog(), db = database();
		for (uint i = 0; i < dlg.size(); ++i)
			reject(ByteBuffer(dlg.data(), i), db, "sample.dlg");
		for (uint i = 0; i < db.size(); ++i)
			reject(dlg, ByteBuffer(db.data(), i), "english.langdb");
		dlg.push_back(0);
		db.push_back(0);
		reject(dlg, database(), "sample.dlg");
		reject(dialog(), db, "english.langdb");
	}
};
