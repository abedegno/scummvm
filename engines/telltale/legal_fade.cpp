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
#include "telltale/chores.h"
#include "telltale/legal_fade.h"

namespace Telltale {
namespace {

const char kLegalScene[] = "ui_legal.scene";
const char kOverlayFadeIn[] = "ui_overlay_fadein.chore";
const char kOverlayFadeOut[] = "ui_overlay_fadeout.chore";
const char kOverlay[] = "ui_overlay";
const float kTimeTolerance = 0.000002f;

enum Track { kLegal, kFadeIn, kFadeOut };

struct Descriptor {
	uint64 type;
	uint32 version;
};

const Descriptor kOverlayTypes[] = {
	{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
	{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
	{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
	{0xd713bf2f0eef6fe0ULL, 0x34f09fe2}, {0x954b47e44a5ffa6eULL, 0x303ea0ee},
	{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
	{0xcd9b448f1003e791ULL, 0x87b9d52b}, {0xca874e09192e2598ULL, 0x303ea0ee},
	{0xc16762f7763d62abULL, 0xbda12e25}, {0x0a5030be2c2b62c7ULL, 0xe4710e29},
	{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
	{0x849bd029b8fb3c04ULL, 0x973dc2c4}
};

bool fail(Diagnostic &error, const Common::String &resource, const char *detail) {
	error.code = "unsupported_chore_track";
	error.resource = resource;
	error.detail = detail;
	return false;
}

class Cursor {
public:
	Cursor() = default;
	explicit Cursor(const ByteBuffer &bytes) : _next(bytes.data()), _remaining(bytes.size()) {}
	bool done() const { return !_remaining; }

	const byte *take(uint32 n) {
		if (n > _remaining)
			return nullptr;
		const byte *data = _next;
		_remaining -= n;
		_next += n;
		return data;
	}

	bool tags(const char *expected) {
		const uint length = strlen(expected);
		const byte *data = take(length);
		return data && !memcmp(data, expected, length);
	}

	bool word(uint32 expected, uint count = 1) {
		for (uint i = 0; i < count; ++i) {
			const byte *data = take(4);
			if (!data || READ_LE_UINT32(data) != expected)
				return false;
		}
		return true;
	}

	bool type(uint64 hash, uint32 value) {
		const byte *data = take(8);
		return data && READ_LE_UINT64(data) == hash && word(value);
	}

	bool name(const char *expected) {
		const uint length = strlen(expected);
		if (!word(length))
			return false;
		const byte *data = take(length);
		return data && !scumm_strnicmp((const char *)data, expected, length);
	}

	bool readFloat(float &value) {
		const byte *data = take(4);
		// Fast-math can assume finite operands in floating-point comparisons.
		if (!data || (READ_LE_UINT32(data) & 0x7f800000) == 0x7f800000)
			return false;
		value = READ_LE_FLOAT32(data);
		return true;
	}

	bool scalar(float expected) {
		float value;
		return readFloat(value) && value == expected;
	}

	bool duration(float &seconds) {
		return readFloat(seconds) && seconds > 0 && seconds <= 24 * 60 * 60;
	}

	bool key(float &time, uint kind, float limit) {
		return readFloat(time) && time >= 0 && time <= limit && tags("1") && word(kind);
	}

	bool record(uint64 id, Cursor &payload) {
		if (!word(1) || !word(0) || !type(id, 0))
			return false;
		const byte *length = take(4);
		if (!length)
			return false;
		const uint32 size = READ_LE_UINT32(length);
		const byte *data = take(size);
		if (!data)
			return false;
		payload._next = data;
		payload._remaining = size;
		return true;
	}

private:
	const byte *_next = nullptr;
	uint32 _remaining = 0;
};

bool header(Cursor &c, Track kind, float &duration) {
	// ChoreReader already checked the full descriptor table for the legal card.
	const bool child = kind != kLegal;
	if (!c.tags("ERTM") || !c.word(17))
		return false;
	if (child) {
		for (const Descriptor &entry : kOverlayTypes)
			if (!c.type(entry.type, entry.version))
				return false;
	} else if (!c.take(17 * 12)) {
		return false;
	}
	const uint count = child ? 1 : 2;
	const char *name = kind == kLegal ? "ui_legal.chore" : kind == kFadeIn ? kOverlayFadeIn : kOverlayFadeOut;
	return c.name(name) && c.tags("0") && c.duration(duration) &&
	       c.word(count, 2) && c.word(1) && c.word(0, 2) && c.word(8) && c.word(0) &&
	       c.tags("01") && c.name(child ? "default.scene" : kLegalScene) && c.tags("0") &&
	       c.word(0) && c.type(0x87148a6c74762518ULL, 1);
}

bool trailer(Cursor &c, bool nested) {
	return c.tags(nested ? "00101100" : "00111100") && c.word(1) && c.word(4) &&
	       c.word(0) && c.word(8) && c.word(0, 3);
}

bool target(Cursor &c, const char *name, uint index) {
	return c.name(name) && c.word(0) && c.word(1) && c.word(index) && c.tags("0") &&
	       c.word(0, 8) && c.scalar(1) && c.tags("10") && c.word(0, 4);
}

bool readIntervals(Cursor &c, float duration, float &ramp) {
	Cursor track;
	if (!c.name(kOverlayFadeIn) || !c.scalar(1) || !c.word(1) || !c.word(0, 2) ||
	    !c.name(kOverlayFadeIn) || !c.record(0x7ee81fd774639ebfULL, track) ||
	    !track.word(2) || !track.word(1) || !track.type(0x6b070125830ef084ULL, 2))
		return false;

	float times[4];
	if (!track.type(0x4bd6a30fa6dcd355ULL, 0x01000000) || !track.scalar(0) ||
	    !track.scalar(1) || !track.word(4))
		return false;
	for (uint i = 0; i < 4; ++i) {
		if (!track.key(times[i], 2, duration) || !track.scalar(i == 1 || i == 2 ? 1 : 0) ||
		    (i && times[i] <= times[i - 1]))
			return false;
	}
	// The serialized endpoint and the parent length differ by two float ULPs.
	if (times[0] != 0 || duration - times[3] > kTimeTolerance ||
	    fabs(times[3] - times[2] - times[1]) > kTimeTolerance)
		return false;

	// The companion keys are inset by 0.00001 or 0.0001 seconds.
	if (!track.type(0x9bd341586e7fb5f6ULL, 0x02000000) || !track.scalar(0) ||
	    !track.scalar(1) || !track.word(4))
		return false;
	float previous = 0;
	for (uint i = 0; i < 4; ++i) {
		float time;
		if (!track.key(time, 2, duration) || !track.scalar(1) || time <= previous ||
		    (i % 2 ? time >= times[i] : time <= times[i]) || fabs(time - times[i]) > 0.0002f)
			return false;
		previous = time;
	}
	if (!track.word(2) || !track.done())
		return false;
	for (uint i = 0; i < 4; i += 2) {
		if (!c.scalar(times[i]) || !c.scalar(times[i + 1]) || !c.tags("0") || !c.scalar(1))
			return false;
	}
	ramp = times[1];
	return trailer(c, true);
}

// The scene and overlay share a flag track. The scene key has unknown
// meaning, so only check its encoding and range.
bool readFlags(Cursor &c, Track kind, float duration, Cursor &track) {
	const bool child = kind != kLegal;
	const uint count = child ? 2 : 1;
	const uint64 id = kind == kFadeOut ? 0x308ca8b19e654e19ULL :
	                  child ? 0x1fe7cb34cc3db66eULL : 0x6c93dd380e97d4eeULL;
	float time;
	if (!c.name(child ? kOverlay : kLegalScene) || !c.scalar(child ? 2 : 1) ||
	    !c.word(100000) || !c.word(8) || !c.word(0, 2) ||
	    !c.record(id, track) ||
	    !track.word(count, 2) || !track.type(0xd713bf2f0eef6fe0ULL, 1) ||
	    !track.type(0x9c3c5c9dcb9e790eULL, 0x05000020) || !track.tags("11") ||
	    !track.word(kind == kFadeIn ? 2 : 1) || !track.key(time, 1, duration) || !track.tags("1"))
		return false;
	if (!child)
		return true;
	if (time != 0)
		return false;
	// Only fade-in turns the overlay off at the last key.
	return kind == kFadeOut || (track.key(time, 1, duration) && time == duration && track.tags("0"));
}

bool readOverlay(Cursor &c, Track kind, float &ramp) {
	Cursor track;
	if (!header(c, kind, ramp) || !readFlags(c, kind, ramp, track) ||
	    !track.type(0xcd9b448f1003e791ULL, 1) || !track.type(0x7d913146e3037ec4ULL, 0x05000020))
		return false;
	for (uint i = 0; i < 2; ++i) {
		if (!track.word(0, 3) || !track.scalar(1))
			return false;
	}
	if (!track.word(2))
		return false;
	for (uint i = 0; i < 2; ++i) {
		float time;
		const float alpha = kind == kFadeOut ? i : 1 - i;
		if (!track.key(time, 4, ramp) || time != (i ? ramp : 0) ||
		    !track.word(0, 3) || !track.scalar(alpha))
			return false;
	}
	return track.word(0) && track.done() && trailer(c, false) && target(c, kOverlay, 0) && c.done();
}

// Kind-4 endpoints match the measured smoothstep on the legal card.
float smoothStep(float elapsed, float length) {
	if (!(elapsed > 0))
		return 0;
	if (elapsed >= length)
		return 1;
	const float u = elapsed / length;
	return u * u * (3 - 2 * u);
}

} // End of anonymous namespace

bool OverlayFade::parse(const ChoreDefinition &chore, Diagnostic &error) {
	error.clear();
	const Common::String &name = chore.filename;
	const bool in = name.size() == strlen(kOverlayFadeIn) && name.equalsIgnoreCase(kOverlayFadeIn);
	const bool out = name.size() == strlen(kOverlayFadeOut) && name.equalsIgnoreCase(kOverlayFadeOut);
	if (!in && !out)
		return fail(error, name, "Expected an overlay fade chore");

	Cursor c(chore.bytes);
	float length;
	if (!readOverlay(c, out ? kFadeOut : kFadeIn, length))
		return fail(error, name, "Invalid overlay fade track or target");
	_duration = length;
	_fadeOut = out;
	return true;
}

float OverlayFade::brightness(float elapsed) const {
	if (!_duration)
		return 0;
	const float level = smoothStep(elapsed, _duration);
	return _fadeOut ? 1 - level : level;
}

bool LegalFade::load(const ResourceStore &store, const Common::String &chore, Diagnostic &error) {
	error.clear();
	if (chore.size() != strlen("ui_legal") || !chore.equalsIgnoreCase("ui_legal"))
		return fail(error, chore, "Expected the legal card chore");

	ChoreDefinition parent, child;
	if (!ChoreReader::load(store, "ui_legal.chore", parent, error))
		return false;
	float length, ramp;
	if (!ChoreReader::playbackLength(parent, length, error)) {
		error.resource = parent.filename;
		return false;
	}

	Cursor c(parent.bytes), scene;
	float headerLength;
	if (!header(c, kLegal, headerLength) || headerLength != length || !readIntervals(c, length, ramp))
		return fail(error, parent.filename, "Invalid legal overlay intervals");
	if (!c.word(1) || !readFlags(c, kLegal, length, scene) || !scene.word(0) || !scene.done() ||
	    !trailer(c, false) || !target(c, kOverlay, 0) || !target(c, kLegalScene, 1) || !c.done())
		return fail(error, parent.filename, "Invalid legal scene track or targets");

	if (!ChoreReader::load(store, kOverlayFadeIn, child, error))
		return false;
	OverlayFade overlay;
	if (!overlay.parse(child, error) || overlay.duration() != ramp)
		return fail(error, child.filename, "Inconsistent nested overlay fade");

	_duration = length;
	_fadeLength = ramp;
	return true;
}

float LegalFade::brightness(float seconds) const {
	if (!(seconds > 0 && seconds < _duration))
		return 0;

	return smoothStep(MIN(seconds, _duration - seconds), _fadeLength);
}

} // End of namespace Telltale
