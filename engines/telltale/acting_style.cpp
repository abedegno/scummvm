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
#include "telltale/acting_style.h"
#include "telltale/resources.h"

namespace Telltale {
namespace {

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "acting_style";
	error.resource = name;
	error.detail = detail;
	return false;
}

bool filename(const Common::String &name, const char *suffix) {
	return name.size() > strlen(suffix) && name.size() <= 255 && name[0] != '.' &&
	       name.hasSuffixIgnoreCase(suffix) && Internal::isAsciiResourceName(name);
}

template<typename T>
bool addUnique(Common::Array<T> &values, T value) {
	if (!value || Common::find(values.begin(), values.end(), value) != values.end())
		return false;
	values.push_back(value);
	return true;
}

class Cursor {
public:
	Cursor(const byte *p, uint32 size) : _next(p), _left(size) {}
	bool done() const { return !_left; }

	const byte *take(uint32 size) {
		if (size > _left)
			return nullptr;
		const byte *p = _next;
		_next += size;
		_left -= size;
		return p;
	}

	bool word(uint32 &value, uint32 limit = 0xffffffff) {
		const byte *p = take(4);
		if (!p)
			return false;
		value = READ_LE_UINT32(p);
		return value <= limit;
	}

	bool expect(uint32 value) {
		const byte *p = take(4);
		return p && READ_LE_UINT32(p) == value;
	}

	bool text(Common::String &out, bool allowEmpty = false) {
		uint32 size;
		if (!word(size, 255) || (!size && !allowEmpty))
			return false;
		const byte *p = take(size);
		if (!p)
			return false;
		for (uint i = 0; i < size; ++i)
			if (p[i] < 32 || p[i] > 126)
				return false;
		out = Common::String((const char *)p, size);
		return true;
	}

	bool numbers(uint count) {
		for (uint i = 0; i < count; ++i) {
			uint32 bits;
			if (!word(bits) || (bits & 0x7f800000) == 0x7f800000)
				return false;
		}
		return true;
	}

	bool reference(Common::String &out, bool optional) {
		Common::String anim, chore;
		if (!text(anim, true) || !text(chore, true))
			return false;
		out = anim.empty() ? chore : anim;
		if (anim.empty())
			return (optional && chore.empty()) || filename(chore, ".chore");
		return chore.empty() && filename(anim, ".anm");
	}

	bool properties(bool nested = false);

private:
	bool property(uint64 type, bool nested);

	const byte *_next;
	uint32 _left;
};

bool Cursor::property(uint64 type, bool nested) {
	Common::String name;
	uint32 count;
	switch (type) {
	case 0x99d7c52ea7f0f97dULL: // int
		return word(count);
	case 0x7e3d4347720bf477ULL: // animation group weights
		if (nested || !word(count, 16))
			return false;
		for (uint i = 0; i < count; ++i)
			if (!text(name) || !numbers(1))
				return false;
		return true;
	case 0xf0205400d4c83ebcULL: // range
		return !nested && numbers(2);
	case 0xbae4cbd77f139a91ULL: // float
		return !nested && numbers(1);
	case 0xcd9c6e605f5af4b4ULL: // String
		return nested && text(name);
	case 0x9004c5587575d6c0ULL: { // bool
		const byte *p = take(1);
		return nested && p && (*p == '0' || *p == '1');
	}
	default:
		return false;
	}
}

// Style property sets have empty parent names. Flag 0x400 includes one
// additional property set inside the outer length, after its typed groups.
bool Cursor::properties(bool nested) {
	uint32 flags, parents, size, count;
	if (!expect(1) || !word(flags) || (flags && (nested || flags != 0x400)) || !word(parents, nested ? 0 : 64))
		return false;
	for (uint i = 0; i < parents; ++i)
		if (!expect(0))
			return false;
	if (!word(size, 4096) || size < 8)
		return false;
	const byte *p = take(size - 4);
	if (!p)
		return false;
	Cursor body(p, size - 4);
	if (!body.word(count, nested ? 3 : 4))
		return false;
	Common::Array<uint64> types, keys;
	for (uint i = 0; i < count; ++i) {
		const byte *group = body.take(12);
		if (!group)
			return false;
		const uint64 type = READ_LE_UINT64(group);
		const uint32 entries = READ_LE_UINT32(group + 8);
		if (!entries || entries > (nested ? 128u : 3u) || !addUnique(types, type))
			return false;
		for (uint j = 0; j < entries; ++j) {
			const byte *key = body.take(8);
			if (!key || !addUnique(keys, READ_LE_UINT64(key)) || !body.property(type, nested))
				return false;
		}
	}
	return (!flags || body.properties(true)) && body.done();
}

bool readHeader(Cursor &c, bool &withResources) {
	static const struct { uint64 type; uint32 version; } types[] = {
		{0x5a4ea6259bad5c4bULL, 0xd1b7bd0a}, {0x4bd04e27e6716ea0ULL, 0xb5de5a2f},
		{0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7}, {0x84283cb979d71641ULL, 0x1d4adba7},
		{0x004f023463d89fb0ULL, 0x8472f3d3}, {0x7e3d4347720bf477ULL, 0x5c609ab2},
		{0xf0205400d4c83ebcULL, 0x0c60b735}, {0xd1ef776f1befca35ULL, 0x766a4a71},
		{0x48588668f74fed9fULL, 0xdd92e1db}, {0x42dd5cd9e73b958cULL, 0xacbb5848},
		{0xa3a864e970b64e7cULL, 0x2f18d0de}, {0x5e8e43ad80a10ee7ULL, 0x2f18d0de},
		{0x3966f9db419371baULL, 0x3d696ad6}, {0xa5b4e0529a022754ULL, 0xe1bc3af9},
		{0x45d149740d9b1df0ULL, 0xf47ce23d}
	};
	const byte *p = c.take(8);
	if (!p || memcmp(p, "ERTM", 4))
		return false;
	const uint32 count = READ_LE_UINT32(p + 4);
	if (count != 14 && count != 15)
		return false;
	// Without ActingResource the first AnimOrChore is in ActingPaletteGroup.
	withResources = count == 15;
	for (uint i = 0; i < count; ++i) {
		const auto &d = types[!withResources && i == 12 ? 14 : i];
		p = c.take(12);
		if (!p || READ_LE_UINT64(p) != d.type || READ_LE_UINT32(p + 8) != d.version)
			return false;
	}
	return true;
}

bool readId(Cursor &c, uint32 limit, Common::Array<uint32> &ids) {
	uint32 id;
	return c.word(id) && id < limit && addUnique(ids, id);
}

bool readPalettes(Cursor &c, uint32 limit, bool &foundResources) {
	uint32 count;
	if (!c.expect(1) || !c.expect(1) || !c.word(count, 32) || !count)
		return false;
	Common::Array<uint32> ids;
	ids.push_back(1); // Reserved for the default palette group.
	Common::StringMap names;
	for (uint i = 0; i < count; ++i) {
		uint32 mode, transition, resources;
		Common::String name, member;
		if (!c.properties() || !readId(c, limit, ids) || !c.text(name) || names.contains(name) ||
		    !c.word(mode, 2) || !mode || !c.numbers(8) || !c.expect(1) || !c.expect(1) ||
		    !c.word(transition, 2) || !transition || !c.word(resources, 128))
			return false;
		names[name] = Common::String();
		for (uint j = 0; j < resources; ++j) {
			if (!c.properties() || !c.reference(member, false))
				return false;
			foundResources = true;
		}
	}
	return true;
}

// Every measured class ends in one group, with a possibly unbound idle.
bool readDefault(Cursor &c, Common::String &member) {
	Common::String name;
	return c.expect(1) && c.expect(1) && c.text(name) && name.equalsIgnoreCase("Default") &&
	       c.reference(member, true) && c.expect(0) && c.expect(0) && c.expect(0x3f800000) &&
	       c.expect(0) && c.expect(0) && c.expect(0) && c.expect(0) && c.expect(0xbf800000);
}

} // End of anonymous namespace

bool ActingStyle::parse(const ByteBuffer &source, const Common::String &name, Diagnostic &error) {
	error.clear();
	Cursor c(source.data(), source.size());
	bool withResources;
	uint32 limit, active, count;
	if (source.size() > 1024 * 1024 || !filename(name, ".style") || !readHeader(c, withResources) ||
	    !c.word(limit, 65535) || !c.properties() || !c.word(active))
		return fail(error, name, "Invalid style header");
	const byte *flag = c.take(1);
	if (!flag || *flag != '1' || !c.expect(1) || !c.expect(0) || !c.expect(0xffffffff) ||
	    !c.word(count, 64) || !count)
		return fail(error, name, "Invalid expression list");

	bool foundResources = false;
	Common::Array<uint32> ids;
	Common::StringMap idles;
	for (uint i = 0; i < count; ++i) {
		uint32 paletteLimit, aliases;
		Common::String expression, member;
		if (!c.word(paletteLimit, 65535) || !readId(c, limit, ids) || !c.properties() ||
		    !c.text(expression) || !c.word(aliases, 16))
			return fail(error, name, "Invalid expression");
		Common::Array<Common::String> names;
		names.push_back(expression);
		for (uint j = 0; j < aliases; ++j) {
			Common::String alias;
			if (!c.text(alias))
				return fail(error, name, "Invalid expression alias");
			names.push_back(alias);
		}
		if (!readPalettes(c, paletteLimit, foundResources) || !readDefault(c, member))
			return fail(error, name, "Invalid expression palette or idle");
		for (const auto &key : names) {
			if (idles.contains(key))
				return fail(error, name, "Ambiguous expression");
			idles[key] = member;
		}
	}
	if (!c.done() || foundResources != withResources || Common::find(ids.begin(), ids.end(), active) == ids.end())
		return fail(error, name, "Inconsistent style data");
	_idles = idles;
	return true;
}

bool ActingStyle::idle(const Common::String &expression, Common::String &out) const {
	if (expression.size() > 255 || expression.contains('\0'))
		return false;
	const auto it = _idles.find(expression);
	if (it == _idles.end() || it->_value.empty())
		return false;
	out = it->_value;
	return true;
}

} // End of namespace Telltale
