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

#include "common/crc.h"
#include "common/endian.h"
#include "common/util.h"
#include "telltale/dialog_graph.h"

namespace Telltale {
namespace {

const uint32 kMaxBytes = 512 * 1024;
const uint32 kMaxNodes = 4096;
const uint32 kMaxLinks = 1024;
const uint32 kMaxScript = 4096;
const uint32 kNoId = 0xffffffff;

enum PropertyType : uint64 {
	kBool = 0x9004c5587575d6c0ULL,
	kInt = 0x99d7c52ea7f0f97dULL,
	kString = 0xcd9c6e605f5af4b4ULL,
	kAnimOrChore = 0xa5b4e0529a022754ULL,
	kWalkBoxes = 0x471a8a4511f0cca6ULL,
	kTexture = 0x52a09151f1c3f2c7ULL
};

const uint64 kWalkEyesKey = 0xd55f4f3330ea8c1dULL;
const uint64 kIdleKey = 0x1a23907d9f49150bULL;
const uint64 kVisibleKey = 0x9c3c5c9dcb9e790eULL;
const uint64 kSelectableKey = 0xaab30d105f8b30beULL;
const uint64 kWalkBoxesKey = 0xcd44104758afdc7fULL;
const uint64 kItemTextureKey = 0xa4bf13ac9a8d1f4eULL;
const uint64 kUseableTextNameKey = 0x11a1b37ee961fe9eULL;
const uint64 kItemTextNameKey = 0x2bf0c60f5ea97cb3ULL;

struct Descriptor {
	uint64 type;
	uint32 version;
};

// Scene files can contain both the text table and conversation records.
const Descriptor kDescriptors[] = {
	{0x2889e11388057333ULL, 0xf282d961}, {0x21a8fc5dae03ec53ULL, 0x17c7d017},
	{0xa8dbc2eed698f1f7ULL, 0xb014c00c}, {0x84283cb979d71641ULL, 0x1d4adba7},
	{0x642be32f4f601913ULL, 0xe11333b3}, {0x2b7b462f08600b16ULL, 0x2f18d0de},
	{0x004f023463d89fb0ULL, 0x8472f3d3}, {0x5549d9efe67060e1ULL, 0x9a047531},
	{0x114636e822613a22ULL, 0x74ea7e43}, {0xb705c1a4e971420eULL, 0x5f488530},
	{0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7}, {kAnimOrChore, 0xe1bc3af9},
	{0x5e8e668fa8fb358aULL, 0xe9706a56}, {0x8334108bb349af70ULL, 0xf6d56858},
	{0x611f82638f3b907eULL, 0xe7504a8f}, {0x4bd04e27e6716ea0ULL, 0xb5de5a2f},
	{0x94f2381a8bf90242ULL, 0x572681fd}, {0x48588668f74fed9fULL, 0xdd92e1db},
	{0x256cb1262a9a3996ULL, 0xd01a93e0}, {0x94c4526cf9f79ac5ULL, 0x40294055},
	{0x8dfbe8814110bb35ULL, 0x8a727482}, {0x1c60016d94ab64b0ULL, 0x9ef3e0bc},
	{0x15872bfc583bb75dULL, 0x374093c3}, {0xa109b32c60da96d0ULL, 0xc00d8f3b}
};

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

bool identifier(const Common::String &name, uint32 max = 255) {
	if (name.empty() || name.size() > max)
		return false;
	for (byte c : name)
		if (c < ' ' || c > '~')
			return false;
	return true;
}

bool resource(const Common::String &name, const char *extension) {
	if (name.size() <= strlen(extension) || name.size() > 255 || name[0] == '.')
		return false;
	for (byte c : name) {
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		      (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return name.hasSuffixIgnoreCase(extension);
}

bool heading(const Common::String &name) {
	return name.hasPrefix("==") && name.hasSuffix("==");
}

bool validId(uint32 id) {
	return id && id != kNoId;
}

bool validPropertyType(uint64 key, uint64 type) {
	switch (key) {
	case kIdleKey:
	case kWalkEyesKey:
		return type == kAnimOrChore;
	case kVisibleKey:
	case kSelectableKey:
		return type == kBool;
	case kWalkBoxesKey:
		return type == kWalkBoxes;
	case kItemTextureKey:
		return type == kTexture;
	case kUseableTextNameKey:
	case kItemTextNameKey:
		return type == kString;
	default:
		return type != kAnimOrChore;
	}
}

} // End of anonymous namespace

class DialogGraph::Reader {
public:
	Reader(const ByteBuffer &bytes, DialogGraph &graph) : _bytes(bytes), _graph(graph) {}

	bool read(Diagnostic &error);

private:
	using Index = Common::HashMap<uint32, uint32>;

	const ByteBuffer &_bytes;
	DialogGraph &_graph;
	uint32 _pos = 0;
	bool _anim = false, _interactive = false, _hasText = false, _indexed = false;
	uint32 _previousUid = 0;
	Common::HashMap<uint32, bool> _uids;

	uint32 remaining() const { return _bytes.size() - _pos; }

	const byte *take(uint32 n) {
		if (n > remaining())
			return nullptr;
		const byte *p = _bytes.data() + _pos;
		_pos += n;
		return p;
	}

	bool word(uint32 &value) {
		const byte *p = take(4);
		if (!p)
			return false;
		value = READ_LE_UINT32(p);
		return true;
	}

	bool symbol(uint64 &value) {
		const byte *p = take(8);
		if (!p)
			return false;
		value = READ_LE_UINT64(p);
		return true;
	}

	bool expect(uint32 value, uint32 count = 1) {
		uint32 actual;
		while (count--)
			if (!word(actual) || actual != value)
				return false;
		return true;
	}

	bool flag(byte value) {
		const byte *p = take(1);
		return p && *p == value;
	}

	bool boolean(bool &value) {
		const byte *p = take(1);
		if (!p || (*p != '0' && *p != '1'))
			return false;
		value = *p == '1';
		return true;
	}

	bool string(Common::String &out, uint32 limit = 255) {
		uint32 size;
		if (!word(size) || size > limit)
			return false;
		const byte *p = take(size);
		if (!p || memchr(p, 0, size))
			return false;
		out = Common::String((const char *)p, size);
		return true;
	}

	bool script(Common::String &out) {
		if (!string(out, kMaxScript))
			return false;
		for (byte c : out)
			if ((c < ' ' && c != '\r' && c != '\n' && c != '\t') || c > '~')
				return false;
		return true;
	}

	bool descriptors();
	bool order(Index &index, uint32 last, bool allowEmpty = false);
	bool links(Common::Array<uint32> &list, Index &index, uint32 last);
	bool conversations(const Index &roots, Index &items, uint32 dialogMax, uint32 branchMax, uint32 itemMax, uint32 count);
	bool display(uint32 &language, uint32 &transition);
	bool table(Common::Array<uint32> &ids, uint32 count, uint32 last);
	bool property(uint64 type, DialogProperty &out);
	bool agent(DialogGroup &group, bool condition);
	bool group(DialogGroup &out, uint32 kind, bool child = false);
	bool node(uint32 type, DialogNode &out, Common::String &chore, Common::String &label);
	bool item(DialogItem &out, Index &exchanges, uint32 last);
	bool notes(uint32 count);
	bool exchange(DialogExchange &out, Index &lines, uint32 last);
};

bool DialogGraph::Reader::descriptors() {
	const byte *magic = take(4);
	uint32 count;
	if (!magic || memcmp(magic, "ERTM", 4) || !word(count) || count < 18 || count > ARRAYSIZE(kDescriptors))
		return false;
	// The optional animation handle is listed at its first use. Strip it
	// and the trailing text descriptor before matching the record groups.
	byte layout[ARRAYSIZE(kDescriptors)];
	uint size = 0;
	for (uint i = 0; i < count; ++i) {
		uint64 type;
		if (!symbol(type))
			return false;
		uint id = 0;
		while (id < ARRAYSIZE(kDescriptors) && kDescriptors[id].type != type)
			++id;
		if (id == ARRAYSIZE(kDescriptors) || !expect(kDescriptors[id].version))
			return false;
		if (id == 11) {
			if (_anim || (i != 11 && i != 13 && i != 19))
				return false;
			_anim = true;
		} else if (id == 21) {
			if (i + 1 != count)
				return false;
			_hasText = true;
		} else {
			layout[size++] = id;
		}
	}
	static const byte solo[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17, 18, 19, 20};
	static const byte conversation[] = {0, 22, 2, 3, 23, 1, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17, 18, 19, 20};
	static const byte reordered[] = {0, 22, 2, 3, 23, 1, 7, 8, 9, 10, 6, 4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 20};
	static const byte simple[] = {0, 22, 2, 3, 23, 1, 4, 5, 6, 12, 13, 14, 15, 16, 17, 18, 19, 20};
	_interactive = (size == sizeof(conversation) && (!memcmp(layout, conversation, size) || !memcmp(layout, reordered, size))) ||
	               (size == sizeof(simple) && !_anim && !memcmp(layout, simple, size));
	return _interactive || (_hasText && size == sizeof(solo) && !memcmp(layout, solo, size));
}

bool DialogGraph::Reader::order(Index &index, uint32 last, bool allowEmpty) {
	uint32 count;
	if (!word(count) || (!allowEmpty && !count) || count > kMaxNodes || count > remaining() / 4)
		return false;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id;
		if (!word(id) || !id || id > last || index.contains(id))
			return false;
		index[id] = i;
	}
	return true;
}

bool DialogGraph::Reader::table(Common::Array<uint32> &ids, uint32 count, uint32 last) {
	_previousUid = 0;
	ids.clear();
	if (!count || count > kMaxNodes || count > remaining() / 37) // Map key, node header and language ID.
		return false;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id;
		if (!word(id) || !id || id > last || (!ids.empty() && id <= ids.back()))
			return false;
		ids.push_back(id);
	}
	return true;
}

bool DialogGraph::Reader::property(uint64 type, DialogProperty &out) {
	if (!symbol(out.key) || !out.key || !validPropertyType(out.key, type))
		return false;
	auto &v = out.value;
	switch (type) {
	case kBool: {
		bool value;
		if (!boolean(value))
			return false;
		v.type = PropertyValue::kBool;
		v.integer = value;
		return true;
	}
	case kInt: {
		uint32 value;
		if (!word(value))
			return false;
		v.type = PropertyValue::kInt;
		v.integer = (int32)value;
		return true;
	}
	case kString:
		v.type = PropertyValue::kString;
		return string(v.string) && identifier(v.string);
	case kAnimOrChore:
		v.type = PropertyValue::kAnimOrChore;
		return _anim && expect(0) && string(v.secondary) &&
		       ((v.secondary.empty() && out.key == kWalkEyesKey) || resource(v.secondary, ".chore"));
	case kWalkBoxes:
		v.type = PropertyValue::kWalkBoxesHandle;
		return string(v.string) && resource(v.string, ".wbox");
	case kTexture:
		v.type = PropertyValue::kTextureHandle;
		return string(v.string) && resource(v.string, ".d3dtx");
	default:
		return false;
	}
}

bool DialogGraph::Reader::agent(DialogGroup &out, bool condition) {
	Common::String name;
	uint32 size, count;
	if (!string(name) || !identifier(name) || !expect(1) || !expect(0, 2) ||
	    !word(size) || size < 8 || size - 4 > remaining())
		return false;
	for (const auto &entry : out.properties)
		if (entry.agent.equalsIgnoreCase(name))
			return false;

	const uint32 end = _pos + size - 4;
	if (!word(count) || !count || count > 2)
		return false;
	uint64 previous = 0;
	Common::HashMap<uint64, uint> keys;
	for (uint32 i = 0; i < count; ++i) {
		uint64 type;
		uint32 entries;
		if (!symbol(type) || type == previous || !word(entries) || !entries || entries > 16)
			return false;
		previous = type;
		for (uint32 j = 0; j < entries; ++j) {
			DialogProperty entry;
			entry.agent = name;
			if (!property(type, entry) || keys.contains(entry.key))
				return false;
			keys[entry.key] = out.properties.size();
			out.properties.push_back(Common::move(entry));
		}
	}

	// The second key map can use a different order from the grouped values.
	Common::String repeat;
	if (_pos != end || !string(repeat) || repeat != name || !expect(keys.size()))
		return false;
	while (!keys.empty()) {
		uint64 key;
		bool negate;
		if (!symbol(key) || !keys.contains(key) || !boolean(negate) || (negate && !condition))
			return false;
		out.properties[keys[key]].negate = negate;
		keys.erase(key);
	}
	return true;
}

bool DialogGraph::Reader::group(DialogGroup &out, uint32 kind, bool child) {
	uint32 count;
	if (!word(out.mode) || !word(count) || count > 32 || (child && !count) ||
	    (out.mode != 1 && !(out.mode == 2 && kind == 1 && count)))
		return false;
	for (uint32 i = 0; i < count; ++i)
		if (!agent(out, kind == 1))
			return false;

	if (!word(count) || (count && (child || count < 2 || count > 10 || !out.properties.empty())))
		return false;
	for (uint32 i = 0; i < count; ++i) {
		DialogGroup nested;
		if (!group(nested, kind, true))
			return false;
		out.children.push_back(Common::move(nested));
	}
	Common::String label;
	return word(out.childMode) && (out.childMode == 1 || (out.childMode == 2 && kind == 1 && count)) &&
	       expect(kind) && string(label, 2) &&
	       // Editor labels can skip or repeat a digit. Evaluation follows serialized order.
	       (child ? label.size() == 2 && label[0] == '0' && label[1] >= '0' && label[1] <= '9' : label == "0");
}

bool DialogGraph::Reader::node(uint32 type, DialogNode &out, Common::String &chore, Common::String &label) {
	uint32 uid, rules, tag;
	Common::String description;
	if (!expect(type) || !word(uid) || uid <= _previousUid || uid == kNoId || _uids.contains(uid) ||
	    !string(chore) || (!chore.empty() && ((type != 2 && type != 3 && type != 4) || !resource(chore, ".chore"))) ||
	    !flag('0') || !expect(0) || !string(description, kMaxScript) || !word(rules) || rules > 1)
		return false;
	_previousUid = uid;
	_uids[uid] = true;
	if (rules) {
		DialogGroup alternate;
		const Common::String prefix = _graph._filename + ":";
		if ((type != 1 && type != 2) || !word(tag) || (tag && (!_indexed || tag == kNoId)) ||
		    !string(label, kMaxScript) ||
		    !identifier(label, kMaxScript) || !label.hasPrefixIgnoreCase(prefix) ||
		    !expect(7) || !group(out.conditions, 1) || !group(out.actions, 2) ||
		    !group(alternate, 2) || !alternate.empty())
			return false;
	}
	return word(tag) && (!tag || (_indexed && tag != kNoId));
}

bool DialogGraph::Reader::display(uint32 &language, uint32 &transition) {
	if (!word(language) || !word(transition) || transition > 2 || !language)
		return false;
	if (language == kNoId)
		language = 0;
	return _interactive || !transition;
}

bool DialogGraph::Reader::item(DialogItem &out, Index &exchanges, uint32 last) {
	Common::String label;
	uint32 count;
	if (!node(2, out, out.backgroundChore, label) || !word(count) || count > kMaxLinks || count > remaining() / 4)
		return false;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id;
		if (!word(id) || !id || id > last || exchanges.size() >= kMaxNodes || exchanges.contains(id))
			return false;
		exchanges[id] = out.id;
		out.exchangeIds.push_back(id);
	}

	if (!string(out.name) || (!out.name.empty() && !identifier(out.name)) ||
	    (!_interactive && (out.name.empty() || (!label.empty() && !label.equalsIgnoreCase(_graph._filename + ":" + out.name)))) ||
	    !word(out.displayId) || !out.displayId ||
	    !word(out.mode) || out.mode > 3 || !script(out.beginScript) || !script(out.endScript) ||
	    !word(out.transition) || out.transition > 2 || !string(out.destination) ||
	    (!out.destination.empty() && !identifier(out.destination)) ||
	    (!_interactive && (out.transition || !out.destination.empty())))
		return false;
	if (out.displayId == kNoId)
		out.displayId = 0;
	return boolean(out.flag) && flag('0') && expect(0) && flag('0') &&
	       flag('1') && flag(!_interactive && out.displayId ? '1' : '0') && expect(0) && symbol(out.symbol);
}

bool DialogGraph::Reader::notes(uint32 count) {
	if (!expect(count + 1) || !expect(count))
		return false;
	uint32 owner = 0;
	for (uint32 i = 1; i <= count; ++i) {
		uint32 id;
		Common::String text;
		if (!word(id) || !validId(id) || (owner && id != owner) || !expect(i) ||
		    !expect(0) || !expect(1, 2) || !string(text) || !identifier(text))
			return false;
		owner = id;
		const byte *stamp = take(10);
		if (!stamp || stamp[0] > 59 || stamp[1] > 59 || stamp[2] > 23 || !stamp[3] || stamp[3] > 31 ||
		    stamp[4] > 11 || stamp[6] > 6 || READ_LE_UINT16(stamp + 7) > 365 || stamp[9] > 1 ||
		    !string(text) || !identifier(text) || !string(text, kMaxScript))
			return false;
	}
	return true;
}

bool DialogGraph::Reader::exchange(DialogExchange &out, Index &lines, uint32 last) {
	Common::String empty, label;
	uint32 count;
	if (!node(1, out, empty, label) || !word(count) || count > kMaxLinks || count > remaining() / 8)
		return false;
	uint32 noteCount = 0;
	for (uint32 i = 0; i < count; ++i) {
		uint32 id, type;
		if (!word(id) || !word(type))
			return false;
		if (type == 2) {
			if (id != ++noteCount)
				return false;
		} else if (type == 1) {
			if (!id || id > last || lines.size() >= kMaxNodes || lines.contains(id))
				return false;
			lines[id] = out.id;
			out.languageIds.push_back(id);
		} else {
			return false;
		}
	}
	return string(out.destination) && (out.destination.empty() || (_interactive && identifier(out.destination))) &&
	       script(out.beginScript) && script(out.endScript) && display(out.displayId, out.transition) &&
	       string(out.chore) && (out.chore.empty() || resource(out.chore, ".chore")) &&
	       (label.size() != _graph._filename.size() + 1 || (noteCount == count && count)) &&
	       expect(0) && notes(noteCount);
}

bool DialogGraph::Reader::links(Common::Array<uint32> &list, Index &index, uint32 last) {
	uint32 count;
	if (!word(count) || count > kMaxLinks || count > remaining() / 4 || index.size() + count > kMaxNodes)
		return false;
	for (uint i = 0; i < count; ++i) {
		uint32 id;
		if (!word(id) || !id || id > last || index.contains(id))
			return false;
		const uint position = index.size();
		index[id] = position;
		list.push_back(id);
	}
	return true;
}

bool DialogGraph::Reader::conversations(const Index &roots, Index &items, uint32 dialogMax,
                                        uint32 branchMax, uint32 itemMax, uint32 count) {
	Common::Array<uint32> ids;
	if (!table(ids, roots.size(), dialogMax))
		return false;
	_graph._conversations.resize(roots.size());
	Index branches;
	for (uint32 id : ids) {
		if (!roots.contains(id))
			return false;
		auto &dialog = _graph._conversations[roots[id]];
		dialog.id = id;
		Common::String label;
		if (!node(4, dialog, dialog.idleChore, label) || !string(dialog.name) || !identifier(dialog.name) ||
		    !links(dialog.branches, branches, branchMax) || dialog.branches.empty())
			return false;
	}
	if (branches.size() != count || !table(ids, count, branchMax))
		return false;
	for (uint32 id : ids) {
		if (!branches.contains(id))
			return false;
		auto &branch = _graph._branches[id];
		branch.id = id;
		Common::String label;
		bool enabled;
		if (!node(3, branch, branch.idleChore, label) || !string(branch.name) || !identifier(branch.name) ||
		    !links(branch.choices, items, itemMax) || !expect(0, 2) ||
		    !links(branch.enter, items, itemMax) || !links(branch.exit, items, itemMax) ||
		    !script(branch.beginScript) || !script(branch.endScript) || !boolean(enabled) || !enabled)
			return false;
	}
	return true;
}

bool DialogGraph::Reader::read(Diagnostic &error) {
	Index roots, items, texts, exchanges, lines;
	uint32 dialogMax, branchMax, itemMax, exchangeMax, lineMax, textMax, other;
	uint32 tag, branchCount, itemCount, exchangeCount, lineCount;
	Common::String path;
	if (!descriptors() || !word(dialogMax) || !validId(dialogMax) || !word(branchMax) || !validId(branchMax) ||
	    (!_interactive && (dialogMax != 1 || branchMax != 1)) ||
	    !word(itemMax) || !validId(itemMax) || !word(exchangeMax) || !validId(exchangeMax) ||
	    !word(lineMax) || !validId(lineMax) || !word(textMax) || !validId(textMax) || !word(other) || !validId(other) ||
	    !order(roots, dialogMax, !_interactive) || !order(items, itemMax, !_hasText) ||
	    !order(texts, textMax, !_hasText) || (!_interactive && !roots.empty()) ||
	    (!_hasText && (!items.empty() || !texts.empty())) ||
	    !expect(56) || !string(path, 263) || !identifier(path, 263) ||
	    !path.equalsIgnoreCase("dialogs\\" + _graph._filename) || !word(tag) || tag == kNoId ||
	    !expect(roots.size()) || !word(branchCount) || branchCount > kMaxNodes ||
	    !word(itemCount) || itemCount > kMaxNodes || !word(exchangeCount) || exchangeCount > kMaxNodes ||
	    !word(lineCount) || lineCount > kMaxNodes || !expect(texts.size()))
		return fail(error, "dialog_format", "Invalid dialog header or presentation index");
	_indexed = tag != 0;
	_graph._soloCount = items.size();
	if (_interactive ? !conversations(roots, items, dialogMax, branchMax, itemMax, branchCount) : branchCount != 0)
		return fail(error, "dialog_branch", "Invalid conversation or branch index");
	if (itemCount != items.size())
		return fail(error, "dialog_index", "Invalid dialog item count");
	_graph._itemIndices = items;

	// Each section starts with its sorted map keys. A node's UID is a separate identifier.
	Common::Array<uint32> ids;
	if (!table(ids, items.size(), itemMax))
		return fail(error, "dialog_index", "Invalid item index");
	_graph._items.resize(items.size());
	for (uint32 id : ids) {
		if (!items.contains(id))
			return fail(error, "dialog_index", "Unknown item in record table");
		auto &entry = _graph._items[items[id]];
		entry.id = id;
		if (!item(entry, exchanges, exchangeMax))
			return fail(error, "dialog_item", "Invalid dialog item or rule");
	}

	if (exchanges.size() != exchangeCount || !table(ids, exchangeCount, exchangeMax))
		return fail(error, "dialog_index", "Invalid exchange index");
	for (uint32 id : ids) {
		if (!exchanges.contains(id))
			return fail(error, "dialog_index", "Unreferenced exchange");
		auto &entry = _graph._exchanges[id];
		entry.id = id;
		if (!exchange(entry, lines, lineMax))
			return fail(error, "dialog_exchange", "Invalid exchange, line or note");
	}

	if (lines.size() != lineCount || !table(ids, lineCount, lineMax))
		return fail(error, "dialog_index", "Invalid line index");
	for (uint32 id : ids) {
		DialogNode entry;
		Common::String empty, label;
		uint32 language;
		if (!lines.contains(id) || !node(0xfeedface, entry, empty, label) || !word(language) || !validId(language))
			return fail(error, "dialog_line", "Invalid dialog line or language reference");
		lines[id] = language;
	}
	for (auto &it : _graph._exchanges)
		for (uint32 &id : it._value.languageIds)
			id = lines[id];

	if (texts.empty())
		return !remaining() || fail(error, "dialog_format", "Trailing conversation data");
	if (!table(ids, texts.size(), textMax))
		return fail(error, "dialog_index", "Invalid text index");
	for (uint32 id : ids) {
		DialogNode entry;
		Common::String empty, label, name;
		uint32 language;
		if (!texts.contains(id) || !node(5, entry, empty, label) || !string(name) || !identifier(name) || !word(language))
			return fail(error, "dialog_text", "Invalid dialog text entry");
		// Unassigned text records include both headings and unnamed editor slots.
		if (language == kNoId)
			continue;
		if (!validId(language) || _graph._texts.contains(name))
			return fail(error, "dialog_text", "Missing language reference or duplicate text label");
		_graph._texts[name] = language;
	}
	return !remaining() || fail(error, "dialog_format", "Trailing dialog data");
}

bool DialogGraph::load(const ResourceStore &store, const Common::String &filename, Diagnostic &error) {
	error.clear();
	error.resource = filename;
	if (!resource(filename, ".dlg"))
		return fail(error, "dialog_name", "Expected a flat .dlg filename");
	ByteBuffer bytes;
	Common::String archive;
	return store.read(Common::Path(filename), bytes, archive, error, kMaxBytes) && parse(bytes, filename, error);
}

bool DialogGraph::parse(const ByteBuffer &bytes, const Common::String &filename, Diagnostic &error) {
	error.clear();
	error.resource = filename;
	if (!resource(filename, ".dlg"))
		return fail(error, "dialog_name", "Expected a flat .dlg filename");
	if (bytes.size() > kMaxBytes)
		return fail(error, "dialog_size", "Dialog exceeds read limit");

	DialogGraph staged;
	staged._filename = filename;
	if (!Reader(bytes, staged).read(error))
		return false;
	*this = Common::move(staged);
	error.clear();
	return true;
}

const DialogExchange *DialogGraph::exchange(uint32 id) const {
	auto it = _exchanges.find(id);
	return it == _exchanges.end() ? nullptr : &it->_value;
}

bool DialogGraph::exists(const Common::String &name) const {
	if (!_soloCount || !identifier(name) || heading(name))
		return false;
	for (uint i = 0; i < _soloCount; ++i)
		if (_items[i].name.equalsIgnoreCase(name))
			return true;
	return false;
}

bool DialogGraph::textId(const Common::String &name, uint32 &out) const {
	if (!identifier(name))
		return false;
	auto it = _texts.find(name);
	if (it == _texts.end())
		return false;
	out = it->_value;
	return true;
}

static void appendActions(const DialogGroup &group, Common::Array<DialogProperty> &actions) {
	actions.push_back(group.properties);
	for (const auto &child : group.children)
		appendActions(child, actions);
}

Common::String DialogItem::playbackEndScript(const Common::String &filename) const {
	// The PC Act 2 intro omits the closing quote of the music cue. Match
	// the exact damaged command and keep the archived text available.
	if (id != 182 || name != "cs_introToAct2" || !filename.equalsIgnoreCase("env_flotsamtowndock.dlg") ||
	    endScript.size() != 51 || endScript[31] != ',' ||
	    Common::CRC32().crcFast((const byte *)endScript.c_str(), endScript.size()) != 0x2742a7c8)
		return endScript;

	Common::String script = endScript;
	script.insertChar('"', 31);
	return script;
}

void DialogGraph::buildPlan(const DialogItem &item, const DialogExchange &entry, DialogPlan &out) const {
	DialogPlan result;
	result.itemId = item.id;
	result.exchangeId = entry.id;
	result.backgroundChore = item.backgroundChore;
	result.beginScript = item.beginScript;
	result.endScript = item.playbackEndScript(_filename);
	result.chore = entry.chore;
	result.symbol = item.symbol;
	result.displayId = item.displayId ? item.displayId : entry.displayId;
	result.transition = entry.transition ? entry.transition : item.transition;
	result.destination = entry.destination.empty() ? item.destination : entry.destination;
	result.exchangeBegin = entry.beginScript;
	result.exchangeEnd = entry.endScript;
	appendActions(entry.actions, result.actions);
	appendActions(item.actions, result.actions);
	result.languageIds = entry.languageIds;
	out = Common::move(result);
}

bool DialogGraph::plan(const Common::String &name, DialogPlan &out, Diagnostic &error) const {
	error.clear();
	error.resource = _filename;
	const DialogItem *item = nullptr;
	if (identifier(name) && !heading(name)) {
		for (uint i = 0; i < _soloCount; ++i) {
			const auto &candidate = _items[i];
			if (!candidate.name.equalsIgnoreCase(name))
				continue;
			if (item)
				return fail(error, "dialog_selection", "Several solo items share this name");
			item = &candidate;
		}
	}
	if (!item)
		return fail(error, "dialog_missing", "Unknown solo dialog item");
	if (item->mode > 1 || !item->flag || item->symbol || item->exchangeIds.size() != 1 ||
	    !item->conditions.empty() || !item->actions.children.empty() || item->actions.mode != 1)
		return fail(error, "dialog_selection", "Unsupported solo item mode, condition or exchange selection");
	const DialogExchange *entry = exchange(item->exchangeIds[0]);
	if (!entry || entry->chore.empty() || !entry->conditions.empty() || !entry->actions.empty() ||
	    !entry->beginScript.empty() || !entry->endScript.empty())
		return fail(error, "dialog_selection", "Unsupported exchange rule, script or missing chore");

	buildPlan(*item, *entry, out);
	error.clear();
	return true;
}

static bool conditions(const DialogGroup &group, const PropertySet &logic, bool &matches) {
	matches = true;
	if (group.empty())
		return true;
	if (!group.children.empty()) {
		matches = group.childMode == 1;
		for (const auto &child : group.children) {
			bool childResult;
			if (!conditions(child, logic, childResult))
				return false;
			matches = group.childMode == 1 ? matches && childResult : matches || childResult;
		}
		return true;
	}
	matches = group.mode == 1;
	for (const auto &test : group.properties) {
		const auto found = logic.entries.find(test.key);
		if (!test.agent.equalsIgnoreCase("Game Logic") || found == logic.entries.end() || found->_value.type != test.value.type)
			return false;
		bool equal;
		switch (test.value.type) {
		case PropertyValue::kBool:
		case PropertyValue::kInt:
			equal = found->_value.integer == test.value.integer;
			break;
		case PropertyValue::kString:
			equal = found->_value.string == test.value.string;
			break;
		default:
			return false;
		}
		const bool result = equal != test.negate;
		matches = group.mode == 1 ? matches && result : matches || result;
	}
	return true;
}

bool DialogGraph::candidate(const DialogItem &item, const PropertySet &logic, uint32 draw, uint32 previous,
                            DialogPlan &out, Diagnostic &error) const {
	bool eligible;
	if (!conditions(item.conditions, logic, eligible))
		return fail(error, "dialog_condition", "Unknown agent, property or type in dialog condition");
	if (!eligible)
		return true;
	if (item.exchangeIds.empty()) {
		if (item.displayId || !item.beginScript.empty() || !item.endScript.empty() || !item.actions.empty() ||
		    item.transition || !item.destination.empty())
			buildPlan(item, DialogExchange(), out);
		return true;
	}
	Common::Array<const DialogExchange *> candidates;
	// Mode 2 consumes exchanges in authored order. Once consumed, a
	// greeting or topic stays out of subsequent presentations, even if
	// the preceding exchange's condition has changed in the meantime.
	uint first = 0;
	if (item.mode == 2 && previous) {
		for (uint i = 0; i < item.exchangeIds.size(); ++i)
			if (item.exchangeIds[i] == previous)
				first = i + 1;
	}
	for (uint i = first; i < item.exchangeIds.size(); ++i) {
		const uint32 id = item.exchangeIds[i];
		const DialogExchange *entry = exchange(id);
		if (!entry || !conditions(entry->conditions, logic, eligible))
			return fail(error, "dialog_condition", "Cannot evaluate exchange condition");
		if (eligible) {
			candidates.push_back(entry);
			if (item.mode == 0)
				break;
		}
	}
	if (candidates.empty())
		return true;
	// Random playback uses a caller-supplied draw so rewinding is
	// deterministic. Avoid repeating an exchange if another is available.
	if (item.mode == 3 && candidates.size() > 1 && previous) {
		for (uint i = 0; i < candidates.size(); ++i) {
			if (candidates[i]->id == previous) {
				candidates.remove_at(i);
				break;
			}
		}
	}
	uint index = item.mode == 3 ? draw % candidates.size() : 0;
	// Mode 1 stays on its last eligible response.
	if (item.mode == 1 && previous) {
		for (uint i = 0; i < candidates.size(); ++i) {
			if (candidates[i]->id == previous)
				index = MIN(i + 1, candidates.size() - 1);
		}
	}
	buildPlan(item, *candidates[index], out);
	return true;
}

bool DialogGraph::select(const Common::String &name, const PropertySet &logic, uint32 draw, uint32 previous,
                         DialogPlan &out, Diagnostic &error) const {
	error.clear();
	error.resource = _filename;
	if (!_soloCount || !identifier(name) || heading(name))
		return fail(error, "dialog_missing", "Expected a solo dialog item");

	// Several items can share a display name. Try them in presentation
	// order. The hint candidates precede the general ambient responses.
	for (uint i = 0; i < _soloCount; ++i) {
		const auto &item = _items[i];
		if (!item.name.equalsIgnoreCase(name))
			continue;
		DialogPlan plan;
		if (!candidate(item, logic, draw, previous, plan, error))
			return false;
		if (plan.itemId) {
			out = Common::move(plan);
			error.clear();
			return true;
		}
	}
	return fail(error, "dialog_unavailable", "No eligible exchange for this dialog item");
}

uint32 DialogGraph::findBranch(uint root, const Common::String &name) const {
	if (root >= _conversations.size())
		return 0;
	for (uint32 id : _conversations[root].branches)
		if (name.empty() || _branches[id].name.equalsIgnoreCase(name))
			return id;
	return 0;
}

Common::String DialogGraph::idleChore(const ConversationState &state) const {
	if (state.root >= _conversations.size() || !_branches.contains(state.branch))
		return Common::String();
	const auto &branch = _branches[state.branch];
	return branch.idleChore.empty() ? _conversations[state.root].idleChore : branch.idleChore;
}

bool DialogGraph::startConversation(const Common::String &name, const Common::String &branch, ConversationState &state,
                                    Diagnostic &error) const {
	error.clear();
	for (uint i = 0; i < _conversations.size(); ++i) {
		if (!_conversations[i].name.equalsIgnoreCase(name))
			continue;
		const uint32 id = findBranch(i, branch);
		if (!id)
			break;
		state = ConversationState();
		state.root = i;
		state.branch = id;
		state.phase = ConversationState::kEnter;
		return true;
	}
	error.resource = _filename;
	return fail(error, "dialog_missing", "Unknown conversation or branch");
}

bool DialogGraph::advance(ConversationState &state, uint response, const PropertySet &logic, uint32 draw,
                          Common::HashMap<uint32, uint32> &previous, DialogPlan &out, Diagnostic &error) const {
	using State = ConversationState;
	error.clear();
	error.resource = _filename;
	if (state.root >= _conversations.size() || !_branches.contains(state.branch) || state.phase == State::kFinished ||
	    (state.phase == State::kWaiting) != (response != 0) || response > state.choices.size())
		return fail(error, "dialog_choice", "No matching choice in the current branch");

	// The caller runs each returned script or chore before requesting the
	// next step. Thus branch conditions see mutations made by the greeting.
	auto choose = [&](uint32 id, DialogPlan &plan) {
		const auto it = _itemIndices.find(id);
		if (it == _itemIndices.end())
			return fail(error, "dialog_branch", "Unknown branch item");
		const auto &item = _items[it->_value];
		if (item.mode == 2 && item.exchangeIds.empty() && previous.contains(id))
			return true;
		return candidate(item, logic, draw, previous.contains(id) ? previous[id] : 0, plan, error);
	};
	for (uint step = 0; step < 16; ++step) {
		const auto &branch = _branches[state.branch];
		DialogPlan plan;
		switch (state.phase) {
		case State::kEnter:
			state.phase = State::kGreeting;
			if (branch.beginScript.empty())
				continue;
			plan.beginScript = branch.beginScript;
			break;
		case State::kGreeting:
		case State::kFarewell: {
			const bool entering = state.phase == State::kGreeting;
			for (uint32 id : entering ? branch.enter : branch.exit) {
				if (!choose(id, plan))
					return false;
				if (plan.itemId)
					break;
			}
			state.phase = entering ? State::kPresent : State::kLeave;
			if (!plan.itemId)
				continue;
			break;
		}
		case State::kPresent:
			for (uint32 id : branch.choices) {
				DialogPlan option;
				if (!choose(id, option))
					return false;
				if (option.itemId)
					state.choices.push_back(Common::move(option));
			}
			if (state.choices.empty()) {
				state.phase = State::kFarewell;
				continue;
			}
			state.phase = State::kWaiting;
			break;
		case State::kWaiting:
			plan = Common::move(state.choices[response - 1]);
			state.choices.clear();
			state.phase = State::kPresent;
			break;
		case State::kLeave:
			state.phase = State::kSwitch;
			if (branch.endScript.empty())
				continue;
			plan.endScript = branch.endScript;
			break;
		case State::kSwitch:
			if (!state.next) {
				state.phase = State::kFinished;
				break;
			}
			state.branch = state.next;
			state.next = 0;
			state.phase = State::kEnter;
			continue;
		case State::kFinished:
			return fail(error, "dialog_branch", "Conversation already finished");
		}
		if (plan.itemId) {
			previous[plan.itemId] = plan.exchangeId;
			if (plan.transition || !plan.destination.empty()) {
				state.next = 0;
				if (plan.transition == 1 && !state.history.empty()) {
					state.next = state.history.back();
					state.history.pop_back();
				} else if (!plan.destination.empty()) {
					state.next = findBranch(state.root, plan.destination);
					if (!state.next || state.history.size() >= 128)
						return fail(error, "dialog_branch", "Invalid destination or too many nested branches");
					state.history.push_back(state.branch);
				}
				if (state.phase != State::kLeave)
					state.phase = State::kFarewell;
			}
		}
		out = Common::move(plan);
		error.clear();
		return true;
	}
	return fail(error, "dialog_branch", "Too many empty branch transitions");
}

} // End of namespace Telltale
