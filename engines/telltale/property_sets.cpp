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


#include "telltale/property_sets.h"
#include "telltale/preferences.h"
#include "common/endian.h"

namespace Telltale {

namespace {

const uint32 kMember = 65536;
const uint32 kTotal = 1024 * 1024;
const uint32 kFiles = 32;
const uint32 kDepth = 16;
const uint32 kEntries = 1024;
const uint32 kParents = 16;

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

uint64 hash(const char *name) {
	return Preferences::hash(name, strlen(name));
}

bool validAssetName(const Common::String &name, const char *suffix) {
	if (name.size() <= strlen(suffix) || name.size() > 255 || name[0] == '.' ||
			!name.hasSuffixIgnoreCase(suffix))
		return false;
	for (uint i = 0; i < name.size(); ++i) {
		byte c = name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
				(c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return true;
}

bool validSound(const Common::String &name) {
	return validAssetName(name, ".wav") || validAssetName(name, ".mid");
}

class Cursor {
public:
	explicit Cursor(const ByteBuffer &bytes) : _bytes(bytes) {}

	uint32 remaining() const { return _bytes.size() - _position; }

	const byte *take(uint32 n) {
		if (n > remaining())
			return nullptr;
		const byte *p = _bytes.data() + _position;
		_position += n;
		return p;
	}

	bool word(uint32 &v) {
		const byte *p = take(4);
		if (!p)
			return false;
		v = READ_LE_UINT32(p);
		return true;
	}

	bool symbol(uint64 &v) {
		const byte *p = take(8);
		if (!p)
			return false;
		v = READ_LE_UINT64(p);
		return true;
	}

	bool string(Common::String &v, uint32 max = 4096) {
		uint32 n;
		if (!word(n) || n > max)
			return false;
		const byte *p = take(n);
		if (!p)
			return false;
		v = Common::String((const char *)p, n);
		return true;
	}

	bool resource(Common::String &v, const char *suffix) {
		return string(v, 255) && (v.empty() || validAssetName(v, suffix));
	}

	bool components(PropertyValue &v, uint count) {
		for (uint i = 0; i < count; ++i) {
			uint32 bits;
			if (!word(bits) || (bits & 0x7f800000) == 0x7f800000)
				return false;
			memcpy(&v.components[i], &bits, 4);
		}
		return true;
	}

private:
	const ByteBuffer &_bytes;
	uint32 _position = 0;
};

struct WireType {
	PropertyValue::Type type;
	uint64 symbol;
	// A non-zero value requires this descriptor in the member's ERTM header.
	uint32 fingerprint;
};

const WireType *findType(uint64 symbol) {
	using V = PropertyValue;
	static const WireType types[] = {
		{V::kBool, hash("bool"), 0},
		{V::kInt, hash("int"), 0},
		{V::kFloat, hash("float"), 0},
		{V::kString, hash("String"), 0},
		{V::kVector3, hash("Vector3"), 0},
		{V::kStringArray, hash("DCArray<String>"), 0},
		{V::kSoundHandle, hash("Handle<SoundData>"), 0},
		{V::kColor, hash("Color"), 0xbda12e25},
		{V::kChoreHandle, hash("Handle<Chore>"), 0},
		{V::kInputMapperHandle, hash("Handle<InputMapper>"), 0},
		{V::kWalkBoxesHandle, hash("Handle<WalkBoxes>"), 0},
		{V::kTextAlignment, hash("TextAlignmentType"), 0xc540c5fc},
		{V::kVector2, hash("Vector2"), 0x6dfc6c4c},
		{V::kFontHandle, hash("Handle<Font>"), 0},
		{V::kDialogResourceHandle, hash("Handle<DialogResource>"), 0},
		{V::kTextureHandle, hash("Handle<T3Texture>"), 0},
		{V::kD3DMeshHandle, hash("Handle<D3DMesh>"), 0},
		{V::kOpaqueRenderableA, 0x037e2fee893983c9ULL, 0xefc83bdc},
		{V::kOpaqueRenderableB, 0xe89ebe3cd9fbd25aULL, 0x7d7db64f},
		{V::kStringMap, hash("Map<String,String,less<String>>"), 0},
		{V::kSkeletonHandle, hash("Handle<Skeleton>"), 0},
		{V::kAnimOrChore, hash("AnimOrChore"), 0xe1bc3af9},
		{V::kPropertySetHandle, hash("Handle<PropertySet>"), 0},
		{V::kPhonemeTableHandle, hash("Handle<PhonemeTable>"), 0},
		{V::kChoreArray, hash("DCArray<Handle<Chore>>"), 0},
		{V::kSoundArray, hash("DCArray<Handle<SoundData>>"), 0},
		{V::kStringSet, 0x2fd428e74998c3f7ULL, 0},
		{V::kNavMode, 0x0fdc0365eabbd69eULL, 0x2f18d0de},
		{V::kNavTriple, 0xf0181c2bfd4ea8d6ULL, 0x0eb43cf0},
		{V::kLipData, 0x7c3b4835ac024c7eULL, 0xa66d764e},
		{V::kLightType, 0xe00cb3bd8bd8ace7ULL, 0xf68eb6ef},
		{V::kRange, 0xf0205400d4c83ebcULL, 0x0c60b735},
		{V::kRect, hash("Rect"), 0xcb8abb04},
		{V::kChoicePresentation, 0xd5c86012bf6b91caULL, 0xd4dc7782},
		{V::kLookAtLimits, 0xb5d28db9aa796f18ULL, 0x9146fcaa}
	};
	for (const auto &wire : types)
		if (wire.symbol == symbol)
			return &wire;
	return nullptr;
}

// Chapter 1 writes descriptors in first-use order. Both the primitive prefix
// and the known compound type sequences are checked before decoding groups.
bool readDescriptors(Cursor &c, uint32 count, bool *declared) {
	using V = PropertyValue;
	static const uint64 symbols[] = {hash("PropertySet"), hash("Flags"), hash("Symbol")};
	static const uint32 versions[] = {0x4a2ac9d7, 0x1d4adba7, 0x8472f3d3};
	if (count < 2 || count > 6)
		return false;
	V::Type extra[3] = {};
	for (uint i = 0; i < count; ++i) {
		uint64 symbol;
		uint32 version;
		if (!c.symbol(symbol) || !c.word(version))
			return false;
		if (i < ARRAYSIZE(symbols)) {
			if (symbol != symbols[i] || version != versions[i])
				return false;
		} else {
			// An array carries its element descriptor in the header.
			if (symbol == 0xb5d28db9aa796f18ULL)
				return false;
			const WireType *type = findType(symbol == 0x599c62c7a01a35e3ULL ? 0xb5d28db9aa796f18ULL : symbol);
			if (!type || !version || type->fingerprint != version || declared[type->type])
				return false;
			declared[type->type] = true;
			extra[i - 3] = type->type;
		}
	}
	if (count <= 3)
		return true;
	if (count == 4)
		return extra[0] != V::kOpaqueRenderableA && extra[0] != V::kOpaqueRenderableB &&
		       extra[0] != V::kNavTriple && extra[0] != V::kLightType;
	if (count == 5)
		return (extra[0] == V::kOpaqueRenderableA && extra[1] == V::kOpaqueRenderableB) ||
		       (extra[0] == V::kColor && (extra[1] == V::kTextAlignment || extra[1] == V::kLightType)) ||
		       (extra[0] == V::kAnimOrChore && extra[1] == V::kColor) ||
		       (extra[0] == V::kRange && (extra[1] == V::kColor || extra[1] == V::kAnimOrChore));
	return (extra[0] == V::kColor && extra[1] == V::kVector2 && (extra[2] == V::kTextAlignment || extra[2] == V::kRect)) ||
	       (extra[0] == V::kAnimOrChore && extra[1] == V::kNavTriple && extra[2] == V::kNavMode);
}

bool readList(Cursor &c, PropertyValue &v) {
	uint32 size;
	if (!c.word(size) || size > kEntries || size > c.remaining() / 4)
		return false;
	for (uint i = 0; i < size; ++i) {
		Common::String text;
		if (!c.string(text))
			return false;
		if (v.type == PropertyValue::kSoundArray && !validSound(text))
			return false;
		if (v.type == PropertyValue::kChoreArray && !validAssetName(text, ".chore"))
			return false;
		if (v.type == PropertyValue::kStringSet) {
			for (const auto &s : v.strings)
				if (s == text)
					return false;
		}
		v.strings.push_back(text);
	}
	return true;
}

bool readMap(Cursor &c, PropertyValue &v) {
	uint32 size;
	if (!c.word(size) || size > kEntries || size > c.remaining() / 8)
		return false;
	if (v.type == PropertyValue::kEmptyStringMap)
		return size == 0;
	if (v.type == PropertyValue::kTextureOverrides && (!size || size > 64))
		return false;

	for (uint i = 0; i < size; ++i) {
		Common::String key, value;
		if (!c.string(key) || !c.string(value))
			return false;
		if (v.type == PropertyValue::kTextureOverrides) {
			if (!validAssetName(key, ".d3dtx") || !validAssetName(value, ".d3dtx"))
				return false;
			for (const auto &pair : v.textureOverrides)
				if (pair.source.equalsIgnoreCase(key))
					return false;
			v.textureOverrides.push_back({key, value});
		} else {
			for (const auto &s : v.keys)
				if (s == key)
					return false;
			v.keys.push_back(key);
			v.strings.push_back(value);
		}
	}
	return true;
}

bool readValue(Cursor &c, PropertyValue &v) {
	using V = PropertyValue;
	uint32 bits;
	switch (v.type) {
	case V::kBool: {
		const byte *p = c.take(1);
		if (!p || (*p != '0' && *p != '1'))
			return false;
		v.integer = *p == '1';
		return true;
	}
	case V::kTextAlignment:
	case V::kInt:
	case V::kOpaqueRenderableA:
	case V::kOpaqueRenderableB:
	case V::kLightType:
	case V::kChoicePresentation:
	case V::kNavMode:
		if (!c.word(bits))
			return false;
		v.integer = static_cast<int32>(bits);
		return true;
	case V::kFloat:
		return c.components(v, 1);
	case V::kRange:
	case V::kVector2:
		return c.components(v, 2);
	case V::kNavTriple:
	case V::kVector3:
		return c.components(v, 3);
	case V::kColor:
		return c.components(v, 4);
	case V::kLipData:
		return c.symbol(v.symbol) && c.components(v, 4);
	case V::kChoreHandle:
	case V::kInputMapperHandle:
	case V::kWalkBoxesHandle:
	case V::kFontHandle:
	case V::kDialogResourceHandle:
	case V::kString:
		return c.string(v.string);
	case V::kStringArray:
	case V::kStringSet:
	case V::kChoreArray:
	case V::kSoundArray:
		return readList(c, v);
	case V::kTextureHandle:
		return c.resource(v.string, ".d3dtx");
	case V::kSoundHandle:
		return c.string(v.string, 255) && (v.string.empty() || validSound(v.string));
	case V::kD3DMeshHandle:
		return c.resource(v.string, ".d3dmesh");
	case V::kSkeletonHandle:
		return c.resource(v.string, ".skl");
	case V::kPropertySetHandle:
		return c.resource(v.string, ".prop");
	case V::kPhonemeTableHandle:
		return c.resource(v.string, ".ptable");
	case V::kAnimOrChore:
		return c.resource(v.string, ".anm") && c.resource(v.secondary, ".chore");
	case V::kStringMap:
	case V::kEmptyStringMap:
	case V::kTextureOverrides:
		return readMap(c, v);
	case V::kRect:
		for (int32 &edge : v.rect) {
			if (!c.word(bits))
				return false;
			edge = static_cast<int32>(bits);
		}
		return true;
	case V::kLookAtLimits: {
		uint32 count;
		if (!c.word(count) || count > 256 || count > c.remaining() / 24)
			return false;
		for (uint i = 0; i < count * 6; ++i) {
			if (!c.word(bits) || (bits & 0x7f800000) == 0x7f800000)
				return false;
			float limit;
			memcpy(&limit, &bits, 4);
			v.limits.push_back(limit);
		}
		return true;
	}
	case V::kSymbol:
		return c.symbol(v.symbol);
	case V::kQuaternion:
		return c.components(v, 4);
	default:
		break;
	}
	return false;
}

struct Budget {
	uint32 files = 0, bytes = 0;
	Common::Array<Common::String> path;
};

bool loadOne(const ResourceStore &r, const Common::String &name, PropertySet &merged, Budget &b, Diagnostic &e) {
	if (!validAssetName(name, ".prop"))
		return fail(e, "property_parent_name", "Invalid property filename");
	if (b.path.size() >= kDepth || b.files >= kFiles)
		return fail(e, "property_budget", "Property graph depth or file limit exceeded");
	for (const auto &ancestor : b.path)
		if (ancestor.equalsIgnoreCase(name))
			return fail(e, "property_cycle", "Cyclic property parent");
	ByteBuffer bytes;
	Common::String archive;
	if (!r.read(Common::Path(name), bytes, archive, e, kMember))
		return false;
	if (bytes.size() > kTotal - b.bytes)
		return fail(e, "property_budget", "Property graph byte limit exceeded");
	b.bytes += bytes.size();
	++b.files;
	PropertySet local;
	if (!PropertySetReader::parse(bytes, local, e)) {
		e.resource = name;
		return false;
	}
	merged.sources.push_back(name);
	b.path.push_back(name);
	for (const auto &source : local.parents) {
		PropertySet parent;
		if (!loadOne(r, source, parent, b, e))
			return false;
		merged.sources.push_back(parent.sources);
		for (const auto &it : parent.entries) {
			if (merged.entries.contains(it._key))
				continue;
			if (merged.entries.size() >= kEntries)
				return fail(e, "property_budget", "Property entry limit exceeded");
			merged.entries[it._key] = it._value;
		}
	}
	b.path.pop_back();
	for (const auto &it : local.entries) {
		if (merged.entries.size() >= kEntries && !merged.entries.contains(it._key))
			return fail(e, "property_budget", "Property entry limit exceeded");
		merged.entries[it._key] = it._value;
	}
	return true;
}

} // End of anonymous namespace

bool PropertySetReader::parse(const ByteBuffer &bytes, PropertySet &result, Diagnostic &error) {
	using V = PropertyValue;
	error.clear();
	if (bytes.size() < 52 || bytes.size() > kMember)
		return fail(error, "property_size", "Property member outside size limit");
	Cursor c(bytes);
	const byte *magic = c.take(4);
	if (!magic || memcmp(magic, "ERTM", 4))
		return fail(error, "property_format", "Expected ERTM header");
	uint32 count, version, flags, parents, block, groups;
	bool declared[V::kTypeCount] = {};
	if (!c.word(count) || !readDescriptors(c, count, declared))
		return fail(error, "property_format", "Unsupported descriptor sequence");
	if (!c.word(version) || version != 1 || !c.word(flags) || (flags != 0 && flags != 0x100) ||
			!c.word(parents) || parents > kParents || parents > c.remaining() / 4)
		return fail(error, "property_format", "Unsupported version, flags or parent count");
	PropertySet staged;
	for (uint i = 0; i < parents; ++i) {
		Common::String parent;
		if (!c.string(parent, 255) || !validAssetName(parent, ".prop"))
			return fail(error, "property_parent_name", "Invalid parent filename");
		staged.parents.push_back(parent);
	}
	const uint32 remaining = c.remaining();
	if (!c.word(block) || block != remaining || !c.word(groups) || groups > V::kTypeCount)
		return fail(error, "property_format", "Invalid property block");
	if (count == 2 && (flags || groups))
		return fail(error, "property_format", "Invalid parent-only property set");

	const uint64 textureKey = hash("Render Texture Overrides");
	const uint64 skeletonKey = hash("Skeleton File");
	bool seen[V::kTypeCount] = {};
	for (uint i = 0; i < groups; ++i) {
		uint64 type;
		uint32 items;
		if (!c.symbol(type))
			return fail(error, "property_format", "Truncated group");
		const WireType *wire = findType(type);
		if (!wire || (wire->fingerprint && !declared[wire->type]))
			return fail(error, "property_type", "Unsupported property type");
		if (seen[wire->type])
			return fail(error, "property_duplicate", "Duplicate type group");
		seen[wire->type] = true;
		if (!c.word(items) || items > kEntries - staged.entries.size())
			return fail(error, "property_budget", "Property entry limit exceeded");
		if (wire->type == V::kSkeletonHandle && items != 1)
			return fail(error, "property_type", "Unsupported skeleton group");
		for (uint k = 0; k < items; ++k) {
			uint64 key;
			if (!c.symbol(key))
				return fail(error, "property_format", "Truncated property hash");
			if (staged.entries.contains(key))
				return fail(error, "property_duplicate", "Duplicate property hash");
			PropertyValue v;
			v.type = wire->type;
			if (v.type == V::kStringMap) {
				if (declared[V::kOpaqueRenderableA])
					v.type = V::kEmptyStringMap;
				else if (key == textureKey && parents && !flags)
					v.type = V::kTextureOverrides;
				else if (key != 0x75b067212f5922a9ULL && key != 0x3435fb2792f3ebecULL)
					return fail(error, "property_type", "Unsupported string map");
			}
			if ((key == textureKey && v.type != V::kTextureOverrides && v.type != V::kEmptyStringMap) ||
					((v.type == V::kSkeletonHandle) != (key == skeletonKey)))
				return fail(error, "property_type", "Unsupported property key for group");
			if (!readValue(c, v))
				return fail(error, "property_value", "Invalid property value");
			if (v.type == V::kSkeletonHandle && (v.string.empty() ? (flags || parents) : !parents))
				return fail(error, "property_value", "Unsupported skeleton reference");
			staged.entries[key] = v;
		}
	}
	if (c.remaining())
		return fail(error, "property_format", "Trailing property bytes");
	result = staged;
	return true;
}

bool PropertySetReader::load(const ResourceStore &resources, const Common::String &filename, PropertySet &result, Diagnostic &error) {
	error.clear();
	PropertySet staged;
	Budget budget;
	if (!loadOne(resources, filename, staged, budget, error))
		return false;
	result = staged;
	return true;
}

} // End of namespace Telltale
