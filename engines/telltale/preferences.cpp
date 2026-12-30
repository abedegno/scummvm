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


#include "telltale/preferences.h"
#include "common/endian.h"

namespace Telltale {

uint64 Preferences::hash(const char *text, uint size) {
	uint64 crc = 0;
	for (uint i = 0; i < size; ++i) {
		byte c = text[i];
		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
		crc ^= uint64(c) << 56;
		for (int bit = 0; bit < 8; ++bit)
			crc = (crc << 1) ^ ((crc >> 63) ? 0x42f0e1eba9ea3693ULL : 0);
	}
	return crc;
}

namespace {
class Cursor {
public:
	explicit Cursor(const ByteBuffer &bytes) : _bytes(bytes) {}
	uint remaining() const { return _bytes.size() - _offset; }
	const byte *take(uint n) {
		if (n > remaining()) {
			valid = false;
			return nullptr;
		}
		const byte *p = _bytes.begin() + _offset;
		_offset += n;
		return p;
	}
	uint32 word() { const byte *p = take(4); return p ? READ_LE_UINT32(p) : 0; }
	uint64 symbol() { const byte *p = take(8); return p ? READ_LE_UINT64(p) : 0; }
	bool string(Common::String &s) {
		uint n = word();
		if (!valid || n > 4096)
			return false;
		const byte *p = take(n);
		if (p)
			s = Common::String(reinterpret_cast<const char *>(p), n);
		return p != nullptr;
	}
	bool valid = true;
private:
	const ByteBuffer &_bytes;
	uint _offset = 0;
};

const char *const names[] = {"bool", "int", "float", "String", "Vector2", "TRange<float>", "Color", "Rect",
	"Handle<PropertySet>", "Handle<DialogResource>", "Handle<SoundData>", "DCArray<String>",
	"Set<String,less<String>>", "Map<String,String,less<String>>"};

bool readValue(Cursor &c, Preference &v) {
	switch (v.type) {
	case Preference::kBool: {
		const byte *p = c.take(1);
		if (!p || (*p != '0' && *p != '1'))
			return false;
		v.integer = *p == '1';
		break;
	}
	case Preference::kInt:
		v.integer = int32(c.word());
		break;
	case Preference::kString:
	case Preference::kDialogHandle:
	case Preference::kPropertyHandle:
	case Preference::kSoundHandle:
		return c.string(v.string);
	case Preference::kRect:
		return c.take(16) != nullptr;
	case Preference::kArray:
	case Preference::kSet:
		return c.word() == 0 && c.valid;
	case Preference::kMap: {
		uint count = c.word();
		if (count > 256)
			return false;
		Common::HashMap<Common::String, bool> keys;
		Common::String key, value;
		for (uint i = 0; i < count; ++i) {
			if (!c.string(key) || !c.string(value) || keys.contains(key))
				return false;
			keys[key] = true;
		}
		break;
	}
	default: {
		uint count = v.type == Preference::kFloat ? 1 : v.type == Preference::kColor ? 4 : 2;
		for (uint i = 0; i < count; ++i) {
			uint32 bits = c.word();
			memcpy(&v.components[i], &bits, sizeof(bits));
		}
	}
	}
	return c.valid;
}
} // End of anonymous namespace

bool Preferences::parse(const ByteBuffer &bytes, Entries &entries) {
	if (bytes.size() < 8 || bytes.size() > 65536)
		return false;
	Cursor c(bytes);
	if (memcmp(c.take(4), "ERTM", 4))
		return false;
	static const struct { const char *name; uint32 version; } descriptors[] = {
		{"PropertySet", 0x4a2ac9d7}, {"Flags", 0x1d4adba7}, {"Symbol", 0x8472f3d3},
		{"TRange<float>", 0x0c60b735}, {"Color", 0xbda12e25}, {"Vector2", 0x6dfc6c4c}, {"Rect", 0xcb8abb04}
	};
	uint count = c.word(), descriptorMask = 0;
	if (count < 3 || count > ARRAYSIZE(descriptors))
		return false;
	for (uint i = 0; i < count; ++i) {
		uint64 type = c.symbol();
		uint32 version = c.word();
		uint j = 0;
		for (; j < ARRAYSIZE(descriptors); ++j)
			if (type == hash(descriptors[j].name, strlen(descriptors[j].name)))
				break;
		if (j == ARRAYSIZE(descriptors) || version != descriptors[j].version ||
		    (i < 3 && i != j) || (descriptorMask & (1U << j)))
			return false;
		descriptorMask |= 1U << j;
	}
	if (c.word() != 1)
		return false;
	uint flags = c.word();
	if ((flags && flags != 0x100) || c.word() != 0)
		return false;
	uint blockSize = c.remaining();
	if (c.word() != blockSize)
		return false;
	uint groups = c.word(), groupMask = 0;
	if (groups > ARRAYSIZE(names))
		return false;
	Entries staged;
	for (uint i = 0; i < groups; ++i) {
		uint64 type = c.symbol();
		uint j = 0;
		for (; j < ARRAYSIZE(names); ++j)
			if (type == hash(names[j], strlen(names[j])))
				break;
		if (j == ARRAYSIZE(names) || (groupMask & (1U << j)))
			return false;
		groupMask |= 1U << j;
		if (j >= Preference::kVector && j <= Preference::kRect) {
			const uint indices[] = {5, 3, 4, 6};
			if (!(descriptorMask & (1U << indices[j - Preference::kVector])))
				return false;
		}
		uint items = c.word();
		if (items > 1024 || entries.size() + staged.size() + items > 1024)
			return false;
		for (uint k = 0; k < items; ++k) {
			uint64 key = c.symbol();
			Preference value;
			value.type = Preference::Type(j);
			if (entries.contains(key) || staged.contains(key) || !readValue(c, value))
				return false;
			staged[key] = value;
		}
	}
	if (!c.valid || c.remaining())
		return false;
	for (const auto &entry : staged)
		entries[entry._key] = entry._value;
	return true;
}

bool Preferences::load(const ResourceStore &resources, Diagnostic &error) {
	static const char *const files[] = {"prefs_audio.prop", "prefs_auto_acting.prop", "prefs_control_mouse.prop",
		"prefs_dlg.prop", "prefs_episode.prop", "prefs_gamewindow.prop", "prefs_general.prop", "prefs_lang.prop",
		"prefs_language.prop", "prefs_project.prop", "prefs_treasure_hunt.prop", "prefs_usage.prop"};
	Entries staged;
	for (const char *name : files) {
		ByteBuffer bytes;
		Common::String archive;
		if (!resources.read(Common::Path(name), bytes, archive, error, 65536))
			return false;
		if (!parse(bytes, staged)) {
			error.resource = name;
			error.code = "preferences.format";
			error.detail = "Invalid or unsupported preference property set";
			return false;
		}
	}
	entries = staged;
	return true;
}
} // End of namespace Telltale
