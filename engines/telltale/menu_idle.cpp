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

#include "common/endian.h"
#include "common/util.h"
#include "telltale/menu_idle.h"

namespace Telltale {
namespace {

enum Kind { kFlame, kGlow, kLight, kSpark1, kSpark2 };

struct Profile {
	const char *filename;
	Kind kind;
	float duration;
	uint keys;
};

const Profile kProfiles[] = {
	{"fx_candleflamenowick_idle.chore", kFlame, .25f, 5},
	{"ui_menu_content_idle_candleglow.chore", kGlow, 1, 6},
	{"ui_menu_content_idlecandlelight.chore", kLight, 2, 22},
	{"ui_menu_candlespark_idle1.chore", kSpark1, 4.5f, 5},
	{"ui_menu_candlespark_idle2.chore", kSpark2, 2, 3}
};

const uint64 kFloatTrack = 0x6b070125830ef084ULL;
const uint64 kBoolTrack = 0xd713bf2f0eef6fe0ULL;
const uint64 kStringTrack = 0x72d57a55d36d2c57ULL;
const uint64 kVectorTrack = 0xf6f394af6e4003adULL;
const uint64 kQuaternionTrack = 0x1019453eb19c1abdULL;
const uint64 kAlpha = 0xf8407c48dbd6b349ULL;
const uint64 kAbsoluteNode = 0xe469742866da9111ULL;
const uint64 kContribution = 0x9bd341586e7fb5f6ULL;
const uint64 kTexture = 0xc6f21f4fefdd1000ULL;
const char kImage[] = "fx_candleflamenowick.d3dtx";

struct Descriptor {
	uint64 type;
	uint32 version;
};

const Descriptor kTypes[] = {
	{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
	{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
	{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
	{kFloatTrack, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
	{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
	{kQuaternionTrack, 0x54b491b4}, {0x918069bee7bda403ULL, 0x303ea0ee},
	{0x9c5798c4acdcdefeULL, 0xe249caa5}, {kVectorTrack, 0x6765f631},
	{0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee}, {0x6e9b3398f0b327afULL, 0x57e3ea67},
	{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
	{0x849bd029b8fb3c04ULL, 0x973dc2c4}, {kBoolTrack, 0x34f09fe2},
	{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {kStringTrack, 0x522ca8df},
	{0xe0fdb8250ad3923dULL, 0x303ea0ee}
};

const byte kFlameOrder[] = {0, 1, 2, 3, 4, 5, 19, 20, 8, 6, 7, 9, 21, 22, 16, 17, 18};
const byte kAlphaOrder[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 17, 18};

class Cursor {
public:
	Cursor(const byte *p, uint32 n) : _next(p), _left(n) {}
	bool done() const { return !_left; }

	const byte *take(uint32 n) {
		if (n > _left)
			return nullptr;
		const byte *p = _next;
		_next += n;
		_left -= n;
		return p;
	}

	bool tags(const char *s) {
		const uint n = strlen(s);
		const byte *p = take(n);
		return p && !memcmp(p, s, n);
	}

	bool word(uint32 expected, uint count = 1) {
		for (uint i = 0; i < count; ++i) {
			const byte *p = take(4);
			if (!p || READ_LE_UINT32(p) != expected)
				return false;
		}
		return true;
	}

	bool symbol(uint64 id) {
		const byte *p = take(8);
		return p && READ_LE_UINT64(p) == id;
	}

	bool type(uint64 id, uint32 n) { return symbol(id) && word(n); }

	bool name(const char *s) {
		const uint n = strlen(s);
		if (!word(n))
			return false;
		const byte *p = take(n);
		return p && !scumm_strnicmp((const char *)p, s, n);
	}

	bool scalar(float &out) {
		const byte *p = take(4);
		if (!p)
			return false;
		// Check the exponent before optimized floating-point comparisons.
		const volatile uint32 bits = READ_LE_UINT32(p);
		if ((bits & 0x7f800000) == 0x7f800000 || ((bits & 0x7fffffff) && !(bits & 0x7f800000)))
			return false;
		out = READ_LE_FLOAT32(p);
		return true;
	}

	bool number(float expected) {
		byte bytes[4];
		WRITE_LE_FLOAT32(bytes, expected);
		return word(READ_LE_UINT32(bytes));
	}

private:
	const byte *_next;
	uint32 _left;
};

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "unsupported_chore_track";
	error.resource = name;
	error.detail = detail;
	return false;
}

} // End of anonymous namespace

class MenuIdle::Reader {
public:
	Reader(MenuIdle &idle, const Profile &profile) : _idle(idle), _profile(profile) {}

	bool header(Cursor &c) {
		const bool flame = _profile.kind == kFlame;
		const uint count = flame ? ARRAYSIZE(kFlameOrder) : spark() ? 19 : ARRAYSIZE(kAlphaOrder);
		if (!c.tags("ERTM") || !c.word(count))
			return false;
		for (uint i = 0; i < count; ++i) {
			const Descriptor &d = kTypes[flame ? kFlameOrder[i] : spark() ? i : kAlphaOrder[i]];
			if (!c.type(d.type, d.version))
				return false;
		}
		_idle._texture = flame;
		return c.name(_profile.filename) && c.tags("0") && c.scalar(_idle._duration) &&
		       _idle._duration == _profile.duration && c.word(spark() ? 2 : 1) && c.word(1, 2) &&
		       c.word(0, 2) && c.word(8) && c.word(0) && c.tags("01") &&
		       c.name(flame ? "temp_preview.scene" : "ui_menu_base.scene") &&
		       c.tags("0") && c.word(0) && c.symbol(0x87148a6c74762518ULL);
	}

	bool resources(Cursor &c) {
		if (_profile.kind == kSpark1 && !resource(c, true))
			return false;
		if (!resource(c, false))
			return false;
		return _profile.kind != kSpark2 || resource(c, true);
	}

	bool target(Cursor &c) const {
		return c.name(targetName()) && c.word(0) && c.word(spark() ? 2 : 1) && c.word(0) &&
		       (!spark() || c.word(1)) && c.tags("0") && c.word(0, 8) && c.number(1) &&
		       c.tags("10") && c.word(0, 4) && c.done();
	}

private:
	MenuIdle &_idle;
	const Profile &_profile;

	bool spark() const { return _profile.kind == kSpark1 || _profile.kind == kSpark2; }
	const char *targetName() const {
		return _profile.kind == kLight ? "ui_menu_content_backgroundHilight" : "default";
	}

	bool resource(Cursor &c, bool pose) {
		const bool flame = _idle._texture;
		const char *label = flame ? kImage : pose ? "default blocking" : targetName();
		// The resource ID is opaque. The target refers to the resource by index.
		if (!c.word(1) || !c.name(label) || !c.number(flame ? -1 : 2) || !c.word(flame ? 1 : 100000) ||
		    !c.word(flame ? 0 : pose ? 16 : 8) || !c.word(0) || !(flame ? c.name(kImage) : c.word(0)) ||
		    !c.word(1) || !c.word(0) || !c.take(8) || !c.word(0))
			return false;
		const byte *size = c.take(4);
		if (!size)
			return false;
		const uint32 length = READ_LE_UINT32(size);
		const byte *bytes = c.take(length);
		if (!bytes)
			return false;
		Cursor data(bytes, length);
		if (!(flame ? texture(data) : pose ? blocking(data) : alpha(data)) || !data.word(0) || !data.done())
			return false;
		return c.tags(flame ? "00101100" : pose ? "00110100" : "00111100") &&
		       c.word(1) && c.word(4) && c.word(0) && c.word(8) && c.word(0, 3);
	}

	bool curve(Cursor &c) {
		const uint n = _profile.keys;
		if (!c.number(0) || !c.number(1) || !c.word(n))
			return false;
		for (uint i = 0; i < n; ++i) {
			Key key;
			if (!c.scalar(key.time) || key.time < 0 || key.time > _idle._duration ||
			    (i && key.time <= _idle._curve.back().time) || !c.tags("1"))
				return false;
			key.tangent = 2;
			if (_idle._texture && i + 1 < n)
				key.tangent = 1;
			if (_profile.kind == kSpark1 && i)
				key.tangent = i + 1 == n ? 4 : 3;
			if (_profile.kind == kSpark2 && i == 1)
				key.tangent = 4;
			if (!c.word(key.tangent) || !c.scalar(key.value[0]) || key.value[0] < 0 || key.value[0] > 1)
				return false;
			if (_idle._texture && key.value[0] != i * .25f)
				return false;
			if (spark() && (!i || i + 1 == n) && key.value[0] != 0)
				return false;
			_idle._curve.push_back(key);
		}
		if (spark())
			return true;
		return _idle._curve.front().time == 0 &&
		       (_profile.kind == kGlow || _idle._curve.back().time == _idle._duration);
	}

	bool texture(Cursor &c) {
		// Only the U offset is keyed. Other texture controls retain their ranges.
		if (!c.word(7) || !c.word(3) || !c.type(kBoolTrack, 1) || !c.type(kTexture, 0x17000000) ||
		    !c.tags("11") || !c.word(0) || !c.type(kFloatTrack, 5) || !c.type(kTexture, 0x11000000) ||
		    !curve(c))
			return false;
		const float bounds[][2] = {{-1, 1}, {0, 2}, {0, 2}, {-180, 180}};
		for (uint i = 0; i < ARRAYSIZE(bounds); ++i)
			if (!c.type(kTexture, (0x12 + i) << 24) || !c.number(bounds[i][0]) ||
			    !c.number(bounds[i][1]) || !c.word(0))
				return false;
		return c.type(kStringTrack, 1) && c.type(kTexture, 0x16000000) && c.word(0, 3);
	}

	bool alpha(Cursor &c) {
		return c.word(1, 2) && c.type(kFloatTrack, 1) && c.type(kAlpha, 0x05000020) && curve(c);
	}

	bool blocking(Cursor &c) {
		if (!c.word(3, 2) || !c.type(kFloatTrack, 1) || !c.type(kContribution, 0x02000000) ||
		    !c.number(0) || !c.number(1) || !c.word(1) || !c.number(-1) || !c.tags("1") ||
		    !c.word(1) || !c.number(1))
			return false;

		// Each position has a matching identity quaternion at the same time.
		if (!c.type(kQuaternionTrack, 1) || !c.type(kAbsoluteNode, 0x04000100) ||
		    !c.word(0, 3) || !c.number(1) || !c.word(0, 3) || !c.number(1) || !c.word(4))
			return false;
		for (uint i = 0; i < 4; ++i) {
			Key key;
			key.tangent = _profile.kind == kSpark2 && i == 3 ? 2 : 3;
			if (!c.scalar(key.time) || key.time < 0 || key.time > _idle._duration ||
			    (i && key.time <= _idle._positions.back().time) || !c.tags("1") || !c.word(key.tangent) ||
			    !c.word(0, 3) || !c.number(1))
				return false;
			_idle._positions.push_back(key);
		}
		_idle._rotation.w = 1;

		if (!c.type(kVectorTrack, 1) || !c.type(kAbsoluteNode, 0x04000100) || !c.word(0, 6) || !c.word(4))
			return false;
		for (Key &key : _idle._positions) {
			if (!c.number(key.time) || !c.tags("1") || !c.word(key.tangent) ||
			    !c.scalar(key.value[0]) || fabs(key.value[0]) > 1 ||
			    !c.scalar(key.value[1]) || fabs(key.value[1]) > 2 || !c.number(0))
				return false;
		}
		return true;
	}
};

bool MenuIdle::parse(const ChoreDefinition &chore, Diagnostic &error) {
	error.clear();
	const Common::String &name = chore.filename;
	for (const Profile &profile : kProfiles) {
		if (name.size() != strlen(profile.filename) || !name.equalsIgnoreCase(profile.filename))
			continue;
		MenuIdle staged;
		Reader reader(staged, profile);
		Cursor c(chore.bytes.data(), chore.bytes.size());
		if (chore.bytes.size() > 4096 || !reader.header(c))
			return fail(error, name, "Invalid menu idle header");
		if (!reader.resources(c))
			return fail(error, name, "Invalid menu idle resources or keyframes");
		if (!reader.target(c))
			return fail(error, name, "Invalid menu idle target or trailing data");
		*this = Common::move(staged);
		return true;
	}
	return fail(error, name, "Unsupported menu idle chore");
}

float MenuIdle::interpolate(const Common::Array<Key> &keys, float t, uint axis) {
	uint i = 0;
	while (i + 1 < keys.size() && t >= keys[i + 1].time)
		++i;
	const Key &a = keys[i];
	const float x = a.value[axis];
	if (t <= a.time || i + 1 == keys.size() || a.tangent == 1)
		return x;
	const Key &b = keys[i + 1];
	// The difference of two normal float timestamps can flush to zero.
	const double startTime = a.time;
	const float u = (float)((t - startTime) / (b.time - startTime));
	const float y = b.value[axis];
	const float delta = y - x;
	if (a.tangent == 2 && b.tangent == 2)
		return x + u * delta;

	// Smooth spark endpoints have only one neighbour. Use the segment slope
	// there and the central difference on interior keys.
	float start = a.tangent == 4 ? 0 : delta;
	float end = b.tangent == 4 ? 0 : delta;
	if (a.tangent == 3 && i)
		start = (y - keys[i - 1].value[axis]) * .5f;
	if (b.tangent == 3 && i + 2 < keys.size())
		end = (keys[i + 2].value[axis] - x) * .5f;
	return x + u * (start + u * (3 * delta - 2 * start - end + u * (start + end - 2 * delta)));
}

bool MenuIdle::sample(float seconds, MenuIdleSample &out) const {
	byte bytes[4];
	WRITE_LE_FLOAT32(bytes, seconds);
	const volatile uint32 bits = READ_LE_UINT32(bytes);
	// Reject negative elapsed values, including denormals on flush-to-zero builds.
	if (_curve.empty() || (bits & 0x7f800000) == 0x7f800000 || bits > 0x80000000U)
		return false;
	const float t = fmod(seconds, _duration);
	MenuIdleSample v;
	const float value = interpolate(_curve, t, 0);
	if (_texture)
		v.offsetU = value;
	else
		v.alpha = CLIP(value, 0.f, 1.f);
	if (!_positions.empty()) {
		v.transform = true;
		v.position.x = interpolate(_positions, t, 0);
		v.position.y = interpolate(_positions, t, 1);
		v.rotation = _rotation;
	}
	out = v;
	return true;
}

} // End of namespace Telltale
