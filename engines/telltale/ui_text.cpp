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

#include "common/algorithm.h"
#include "common/endian.h"
#include "common/util.h"
#include "telltale/ui_text.h"

namespace Telltale {
namespace {

const uint32 kMaxDialogBytes = 256 * 1024;
const uint32 kMaxDatabaseBytes = 2 * 1024 * 1024;
const uint32 kMaxNodes = 4096;
const uint32 kMaxRows = 32768;
const uint32 kMaxName = 255;
const uint32 kMaxText = 4096;
const uint32 kNoText = 0xffffffff;
const uint32 kMinNodeBytes = 46; // Two index entries, fixed fields and a one-byte key.
const uint32 kMinRowBytes = 31;  // Two IDs, four empty strings, three booleans and flags.
const char kDatabase[] = "english.langdb";

struct Descriptor {
	uint64 type;
	uint32 version;
};

const Descriptor kDialogTypes[] = {
	{0x2889e11388057333ULL, 0xf282d961}, {0x1c60016d94ab64b0ULL, 0x9ef3e0bc},
	{0xa8dbc2eed698f1f7ULL, 0xb014c00c}, {0x84283cb979d71641ULL, 0x1d4adba7},
	{0x642be32f4f601913ULL, 0xe11333b3}
};

const Descriptor kDatabaseTypes[] = {
	{0x2d0ec64e3f776c29ULL, 0xe773ecff}, {0xbe89eb598ebb294dULL, 0xa262115c},
	{0x84283cb979d71641ULL, 0x1d4adba7}
};

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

bool validIdentifier(const Common::String &name) {
	for (char c : name) {
		if (!c || !Common::isAscii(c))
			return false;
	}
	return !name.empty();
}

class Cursor {
public:
	explicit Cursor(const ByteBuffer &bytes) : _bytes(bytes) {}
	uint32 remaining() const { return _bytes.size() - _pos; }

	const byte *take(uint32 n) {
		if (n > remaining())
			return nullptr;
		const byte *data = _bytes.data() + _pos;
		_pos += n;
		return data;
	}

	bool expectByte(byte value) {
		const byte *data = take(1);
		return data && *data == value;
	}

	bool word(uint32 &value) {
		const byte *data = take(4);
		if (!data)
			return false;
		value = READ_LE_UINT32(data);
		return true;
	}

	bool expect(uint32 value, uint32 count = 1) {
		for (uint32 i = 0; i < count; ++i) {
			uint32 actual;
			if (!word(actual) || actual != value)
				return false;
		}
		return true;
	}

	bool string(uint32 limit, Common::String *result, bool metadata = false) {
		uint32 size;
		if (!word(size) || size > limit)
			return false;
		const byte *data = take(size);
		if (!data || memchr(data, 0, size))
			return false;
		if (metadata) {
			for (uint i = 0; i < size; ++i) {
				if (data[i] < 32 || data[i] >= 127)
					return false;
			}
		}
		if (result && (size || !result->empty()))
			*result = Common::String((const char *)data, size);
		return true;
	}

	bool header(const Descriptor *types, uint count) {
		const byte *magic = take(4);
		if (!magic || memcmp(magic, "ERTM", 4) || !expect(count))
			return false;
		for (uint i = 0; i < count; ++i) {
			const byte *entry = take(12);
			if (!entry || READ_LE_UINT64(entry) != types[i].type || READ_LE_UINT32(entry + 8) != types[i].version)
				return false;
		}
		return true;
	}

private:
	const ByteBuffer &_bytes;
	uint32 _pos = 0;
};

using IdSet = Common::HashMap<uint32, bool>;

struct TextRequest {
	IdSet pending;
	uint32 wanted = 0;
};

bool readDialog(const ByteBuffer &bytes, const Common::String &name, const Common::String &key,
                TextRequest &request, Diagnostic &error) {
	Cursor c(bytes);
	uint32 last, count;
	if (!c.header(kDialogTypes, ARRAYSIZE(kDialogTypes)) || !c.expect(1, 5) || !c.word(last) ||
	    last == kNoText || !c.expect(1) || !c.expect(0, 2) || !c.word(count) ||
	    !count || count > kMaxNodes || count > c.remaining() / kMinNodeBytes)
		return fail(error, "ui_dialog_format", "Invalid UI dialog header or node count");

	// The same node IDs appear first in presentation order, then in record order.
	IdSet nodes;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id;
		if (!c.word(id) || !id || id > last || nodes.contains(id))
			return fail(error, "ui_dialog_index", "Invalid or duplicate dialog node ID");
		nodes[id] = true;
	}
	Common::String path;
	if (!c.expect(56) || !c.string(kMaxName + 8, &path) || !validIdentifier(path) ||
	    !path.equalsIgnoreCase("dialogs\\" + name) || !c.expect(0, 6) || !c.expect(count))
		return fail(error, "ui_dialog_format", "Invalid internal path or record table");
	uint32 previous = 0;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id;
		if (!c.word(id) || id <= previous || !nodes.contains(id))
			return fail(error, "ui_dialog_index", "Unsorted or inconsistent dialog node IDs");
		previous = id;
	}

	Common::HashMap<Common::String, uint32, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> keys;
	previous = 0;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id, ref;
		Common::String label;
		if (!c.expect(5) || !c.word(id) || id <= previous || id == kNoText || !c.expect(0) ||
		    !c.expectByte('0') || !c.expect(0, 4) || !c.string(kMaxName, &label) ||
		    !validIdentifier(label) || !c.word(ref))
			return fail(error, "ui_dialog_record", "Malformed dialog text node");
		previous = id;
		// Section headings have no language entry and may occur more than once.
		if (ref == kNoText && label.hasPrefix("==") && label.hasSuffix("=="))
			continue;
		if (!ref || ref == kNoText || keys.contains(label))
			return fail(error, "ui_dialog_record", "Missing text reference or duplicate dialog key");
		keys[label] = ref;
		request.pending[ref] = true;
	}
	if (c.remaining())
		return fail(error, "ui_dialog_format", "Trailing UI dialog data");
	auto match = keys.find(key);
	if (match == keys.end())
		return fail(error, "ui_text_key", "Unknown UI text key");
	request.wanted = match->_value;
	return true;
}

bool validReference(const Common::String &name, const char *suffix) {
	return name.size() > 4 && name.hasSuffixIgnoreCase(suffix) &&
	       Internal::isFlatResourceName(name.substr(0, name.size() - 4));
}

bool readDatabase(const ByteBuffer &bytes, Common::Array<LanguageEntry> &entries, Diagnostic &error,
                  TextRequest *request = nullptr) {
	Cursor c(bytes);
	uint32 count;
	if (bytes.size() > kMaxDatabaseBytes || !c.header(kDatabaseTypes, ARRAYSIZE(kDatabaseTypes)) || !c.word(count) || !count ||
	    count > kMaxRows || count > c.remaining() / kMinRowBytes)
		return fail(error, "ui_langdb_format", "Invalid language database header or count");

	// A UI lookup still validates every row, but needs only one result.
	entries.reserve(request ? 1 : count);
	uint32 previous = 0;
	LanguageEntry entry;
	for (uint32 row = 0; row < count; ++row) {
		if (!c.word(entry.id) || entry.id <= previous || entry.id == kNoText ||
		    !c.word(entry.record) || !entry.record || entry.record == kNoText)
			return fail(error, "ui_langdb_record", "Invalid language entry ID");
		const bool keep = !request || entry.id == request->wanted;
		if (!c.string(kMaxName, keep ? &entry.speaker : nullptr, true) || !c.string(kMaxText, keep ? &entry.text : nullptr) ||
		    !c.string(kMaxName, &entry.animation, true) || !c.string(kMaxName, &entry.voice, true))
			return fail(error, "ui_langdb_record", "Invalid language entry string");
		// The measured database has either two empty fields or a pair of overrides.
		if ((!entry.animation.empty() || !entry.voice.empty()) &&
		    (!validReference(entry.animation, ".anm") || !validReference(entry.voice, ".wav")))
			return fail(error, "ui_langdb_record", "Invalid language media reference");
		const byte *tags = c.take(3);
		if (!tags || (tags[0] != '0' && tags[0] != '1') || (tags[1] != '0' && tags[1] != '1') ||
		    tags[2] != '0' || !c.word(entry.flags) || (entry.flags & ~0xeU) || (entry.flags && !(entry.flags & 8)))
			return fail(error, "ui_langdb_record", "Invalid language entry flags");
		for (uint i = 0; i < ARRAYSIZE(entry.tags); ++i)
			entry.tags[i] = tags[i] == '1';
		previous = entry.id;
		if (request)
			request->pending.erase(entry.id);
		if (keep)
			entries.push_back(Common::move(entry));
	}
	if (c.remaining())
		return fail(error, "ui_langdb_format", "Trailing language data");
	if (request && (!request->pending.empty() || entries.empty()))
		return fail(error, "ui_text_reference", "Missing language entry for dialog key");
	return true;
}

} // End of anonymous namespace

bool LanguageEntry::displayText(Common::String &out) const {
	out.clear();
	// Stage directions and expression changes remain in the raw entry.
	char close = 0;
	for (char c : text) {
		if (c == '[' || c == '{') {
			if (close)
				return false;
			close = c == '[' ? ']' : '}';
		} else if (c == ']' || c == '}') {
			if (c != close)
				return false;
			close = 0;
		} else if (!close) {
			out += c;
		}
	}
	out.trim();
	return !close;
}

bool LanguageCatalog::parse(const ByteBuffer &bytes, Diagnostic &error) {
	error.clear();
	Common::Array<LanguageEntry> entries;
	if (!readDatabase(bytes, entries, error)) {
		error.resource = kDatabase;
		return false;
	}
	_entries.swap(entries);
	return true;
}

bool LanguageCatalog::load(const ResourceStore &store, Diagnostic &error) {
	ByteBuffer bytes;
	Common::String archive;
	return store.read(Common::Path(kDatabase), bytes, archive, error, kMaxDatabaseBytes) && parse(bytes, error);
}

const LanguageEntry *LanguageCatalog::find(uint32 id) const {
	auto it = Common::lowerBound(_entries.begin(), _entries.end(), id,
	                             [](const LanguageEntry &entry, uint32 key) { return entry.id < key; });
	return it != _entries.end() && it->id == id ? it : nullptr;
}

bool UITextReader::lookup(const ResourceStore &store, const Common::String &dialog, const Common::String &key,
                          Common::String &out, Diagnostic &error) {
	error.clear();
	error.resource = dialog;
	if (dialog.size() <= 4 || dialog.size() > kMaxName || !validIdentifier(dialog) ||
	    !dialog.hasSuffixIgnoreCase(".dlg") || !Internal::isFlatResourceName(dialog.substr(0, dialog.size() - 4)))
		return fail(error, "ui_dialog_name", "Expected a flat .dlg filename");
	if (key.size() > kMaxName || !validIdentifier(key))
		return fail(error, "ui_text_key", "Invalid UI text key");

	ByteBuffer bytes;
	Common::String archive;
	TextRequest request;
	if (!store.read(Common::Path(dialog), bytes, archive, error, kMaxDialogBytes))
		return false;
	if (!readDialog(bytes, dialog, key, request, error)) {
		error.resource = dialog;
		return false;
	}
	if (!store.read(Common::Path(kDatabase), bytes, archive, error, kMaxDatabaseBytes))
		return false;
	Common::Array<LanguageEntry> entries;
	if (!readDatabase(bytes, entries, error, &request)) {
		error.resource = kDatabase;
		return false;
	}
	out = Common::move(entries.front().text);
	return true;
}

} // End of namespace Telltale
