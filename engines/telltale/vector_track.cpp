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

#include "common/bitstream.h"
#include "common/endian.h"
#include "telltale/vector_track.h"

#include <float.h>

namespace Telltale {

const float VectorTrack::kVectorRanges[] = {0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8, 10};

namespace {

const uint kMaxKeys = 9;
const uint kButtonPayloadSize = 15;
const uint64 kCompressedVector3Keys2 = 0xf8e76ec13e469046ULL;
const uint64 kNonProportionalTextScale = 0x9808c3612c17497cULL;
const float kInitialStep = 1.0f / 30;

const float kSingleRanges[] = {1, 1.5f, 2};
const float kTimeRanges[] = {0.1f, 1.0f / 6, 1.0f / 3, 0.5f, 2.0f / 3, 1, 2};

using Bits = Common::BitStreamMemory8LSB;

// Common's bit stream zero-extends reads. Reject overreads and extra bytes.
bool finished(Bits &bits) {
	return bits.pos() <= bits.size() && bits.size() - bits.pos() < 8 &&
	       !bits.getBits(bits.size() - bits.pos());
}

float readRange(Bits &bits, uint width, float maximum) {
	return width ? (float)(maximum * (double)bits.getBits(width) / ((1U << width) - 1)) : maximum;
}

float component(uint value, uint width, float maximum) {
	return width ? (float)(maximum * (2.0 * value / ((1U << width) - 1) - 1)) : 0;
}

bool fail(Diagnostic &error, const Common::String &resource, const char *detail) {
	error.code = "unsupported_chore_track";
	error.resource = resource;
	error.detail = detail;
	return false;
}

class ButtonCursor {
public:
	ButtonCursor(const byte *data, uint32 size) : _next(data), _remaining(size) {}

	const byte *take(uint count) {
		if (count > _remaining)
			return nullptr;
		const byte *p = _next;
		_next += count;
		_remaining -= count;
		return p;
	}

	bool tags(const char *text, bool labeled = false) {
		const uint length = strlen(text);
		if (labeled && !word(length))
			return false;
		const byte *p = take(length);
		return p && !memcmp(p, text, length);
	}

	bool word(uint32 value, uint repeat = 1) {
		for (uint i = 0; i < repeat; ++i) {
			const byte *p = take(4);
			if (!p || READ_LE_UINT32(p) != value)
				return false;
		}
		return true;
	}

	bool hash(uint64 value) {
		const byte *p = take(8);
		return p && READ_LE_UINT64(p) == value;
	}

	bool resource() {
		return word(0, 2) && word(8) && word(0) && tags("01") && tags("adv_flotsamTownDock.scene", true) &&
		       tags("0") && word(0) && hash(0x87148a6c74762518ULL) && word(1) && tags("default", true) &&
		       word(0x40000000) && word(100000) && word(8) && word(0, 2) && word(1) && word(0) &&
		       take(8) && word(0) && word(36 + kButtonPayloadSize) && word(1, 2) &&
		       hash(kCompressedVector3Keys2) && word(1) && hash(kNonProportionalTextScale) && word(0x05000020);
	}

	bool target() {
		return word(0) && tags("00111100") && word(1) && word(4) && word(0) && word(8) && word(0, 3) &&
		       tags("default", true) && word(0) && word(1) && word(0) && tags("0") && word(0, 8) &&
		       word(0x3f800000) && tags("10") && word(0, 4) && !_remaining;
	}

private:
	const byte *_next;
	uint32 _remaining;
};

} // End of anonymous namespace

bool VectorTrack::readPacked(const byte *data, uint32 size, bool cinematic) {
	if (size < 2 || data[0] > size - 2 || data[0] == 255)
		return false;
	const uint vectors = data[0], times = data[1 + vectors];
	if (times == 255 || size != 2 + vectors + times)
		return false;
	Common::BitStreamMemoryStream values(data + 1, vectors), stamps(data + 2 + vectors, times);
	Bits v(values), t(stamps);

	const uint count = v.getBits(10);
	const uint widths[3] = {v.getBits(3), v.getBits(3), v.getBits(3)};
	const uint rangeBits = v.getBits(4), index = v.getBits(4);
	const uint runBits = v.getBits(3) + 1;
	uint tangent = v.getBits(2) + 1;
	const bool perRun = v.getBit();
	if (count < 2 || count > kMaxKeys || rangeBits > (cinematic ? 5u : 4u) || index >= ARRAYSIZE(kVectorRanges) ||
	    runBits > 4 || (!cinematic && (runBits < 2 || tangent == 1)))
		return false;
	// Planar cinematic extents omit Z entirely, including its run widths.
	for (uint i = 0; i < ARRAYSIZE(widths); ++i)
		if (widths[i] > 4 || (!widths[i] && !(cinematic && i == 2)))
			return false;

	float delta[3] = {};
	Key key;
	while (_keys.size() < count) {
		const bool secondDifference = v.getBit();
		const uint bits[3] = {v.getBits(widths[0]), v.getBits(widths[1]), v.getBits(widths[2])};
		const uint run = v.getBits(runBits);
		if (!run || run > count - _keys.size())
			return false;
		const bool hasValues = bits[0] || bits[1] || bits[2];
		const float scale = hasValues ? readRange(v, rangeBits, kVectorRanges[index]) : 0;
		if (perRun)
			tangent = v.getBits(2) + 1;
		if ((!cinematic && tangent == 1) || (hasValues && !scale) || (!hasValues && _keys.empty()))
			return false;
		key.tangent = tangent;
		for (uint i = 0; i < run; ++i) {
			for (uint j = 0; j < 3; ++j) {
				const float change = component(v.getBits(bits[j]), bits[j], scale);
				delta[j] = secondDifference ? delta[j] + change : change;
				key.components[j] += delta[j];
			}
			_keys.push_back(key);
		}
	}
	if (!finished(v))
		return false;

	const uint width = t.getBits(3), lengthBits = t.getBits(3) + 1;
	const uint timeRangeBits = t.getBits(4), timeIndex = t.getBits(3);
	const bool explicitScale = cinematic && timeIndex == ARRAYSIZE(kTimeRanges);
	if ((width != 3 && !(cinematic && width == 4)) || lengthBits < 2 || lengthBits > (explicitScale ? 3u : 4u))
		return false;
	if (explicitScale ? timeRangeBits != 0 : timeRangeBits > 3 || timeIndex >= ARRAYSIZE(kTimeRanges))
		return false;

	// An escape index selects explicit scales. Scene tracks can also
	// use the same quantized time range table as menu tracks.
	float step = kInitialStep, time = -step;
	uint indexInTrack = 0;
	while (indexInTrack < count) {
		const bool secondDifference = t.getBit();
		const uint bits = t.getBits(width), run = t.getBits(lengthBits);
		if (!bits || !run || run > count - indexInTrack || (!indexInTrack && !secondDifference) ||
		    (!cinematic && run != count))
			return false;
		float scale;
		if (explicitScale) {
			const uint32 raw = t.getBits(32);
			// Admit only positive normal scales, independent of flush-to-zero mode.
			if (raw < 0x00800000U || raw >= 0x7f800000U)
				return false;
			byte bytes[4];
			WRITE_LE_UINT32(bytes, raw);
			scale = READ_LE_FLOAT32(bytes);
			if (scale > 86400)
				return false;
		} else {
			scale = readRange(t, timeRangeBits, kTimeRanges[timeIndex]);
			if (!scale)
				return false;
		}
		const uint maxValue = (1U << bits) - 1;
		for (uint i = 0; i < run; ++i) {
			const uint value = t.getBits(bits);
			const double code = secondDifference ? 2.0 * value - maxValue : value;
			double decoded = scale * code / maxValue;
			if (secondDifference) {
				// Preserve float rounding for normal differences. A subnormal change
				// must survive until addition even when flush-to-zero is enabled.
				if (fabs(decoded) >= FLT_MIN)
					decoded = (float)decoded;
				decoded += step;
			}
			// Check before narrowing. A step just below FLT_MIN can round up or flush.
			if (cinematic && decoded < FLT_MIN)
				return false;
			step = (float)decoded;
			const float next = time + step;
			if (next <= time || ((indexInTrack || explicitScale) && next < 0) || next > 86400)
				return false;
			time = next;
			_keys[indexInTrack++].time = time;
		}
	}
	return finished(t);
}

bool VectorTrack::parseCinematic(const byte *data, uint32 size, Diagnostic &error) {
	error.clear();
	VectorTrack parsed;
	if (!data || !parsed.readPacked(data, size, true))
		return fail(error, "", "Invalid cinematic vector keys");
	*this = Common::move(parsed);
	return true;
}

bool VectorTrack::parse(const byte *data, uint32 size, bool single, Diagnostic &error) {
	error.clear();
	VectorTrack parsed;
	if (!data)
		return fail(error, "", "Missing vector track");
	if (single) {
		if (size != 4 || (data[3] >> 6) >= ARRAYSIZE(kSingleRanges))
			return fail(error, "", "Invalid single vector value");
		const uint32 packed = READ_LE_UINT32(data);
		Key key;
		for (uint i = 0; i < 3; ++i)
			key.components[i] = component((packed >> (10 * i)) & 1023, 10, kSingleRanges[packed >> 30]);
		parsed._keys.push_back(key);
	} else if (!parsed.readPacked(data, size, false)) {
		return fail(error, "", "Invalid compressed vector keys");
	}
	*this = Common::move(parsed);
	return true;
}

bool VectorTrack::parseButton(const ChoreDefinition &chore, Diagnostic &error) {
	error.clear();
	const Common::String &name = chore.filename;
	const ByteBuffer &bytes = chore.bytes;
	float length;
	if (!((name.size() == strlen("ui_menu_text_select.chore") && name.equalsIgnoreCase("ui_menu_text_select.chore")) ||
	      (name.size() == strlen("ui_menu_text_deselect.chore") && name.equalsIgnoreCase("ui_menu_text_deselect.chore"))) ||
	    !ChoreReader::playbackLength(chore, length, error) || READ_LE_UINT32(bytes.data() + 4) != 9)
		return fail(error, name, "Invalid menu text chore header");

	// playbackLength checked the descriptors, name, flag, length and three scalar words.
	const uint start = 8 + 9 * 12 + 4 + name.size() + 1 + 4 * 4;
	if (start > bytes.size())
		return fail(error, name, "Truncated menu text chore");
	ButtonCursor c(bytes.data() + start, bytes.size() - start);
	if (!c.resource())
		return fail(error, name, "Expected one non-proportional text scale track");
	VectorTrack parsed;
	if (!parsed.parse(c.take(kButtonPayloadSize), kButtonPayloadSize, false, error) || !c.target() ||
	    parsed._keys.size() != 2 || parsed._keys.front().time > kInitialStep ||
	    parsed.duration() > length || length - parsed.duration() > kInitialStep)
		return fail(error, name, "Invalid menu text keys or target");
	for (const Key &key : parsed._keys) {
		if (key.tangent != 3 || key.components[0] <= 0 || key.components[1] <= 0 || key.components[2] <= 0)
			return fail(error, name, "Unsupported menu text scaling");
	}
	*this = Common::move(parsed);
	return true;
}

bool VectorTrack::sample(float seconds, SceneInlineVector &out) const {
	byte bytes[4];
	WRITE_LE_FLOAT32(bytes, seconds);
	// Keep the exponent test when fast-math assumes a finite float parameter.
	const volatile uint32 bits = READ_LE_UINT32(bytes);
	if (_keys.empty() || (bits & 0x7f800000) == 0x7f800000)
		return false;
	uint i = 0;
	while (i + 1 < _keys.size() && seconds >= _keys[i + 1].time)
		++i;
	const Key &a = _keys[i];
	float values[3] = {a.components[0], a.components[1], a.components[2]};
	if (seconds > a.time && i + 1 < _keys.size() && a.tangent != 1) {
		const Key &b = _keys[i + 1];
		// Rounding a normal step can still leave a subnormal gap between timestamps.
		const double startTime = a.time;
		const float u = (float)((seconds - startTime) / (b.time - startTime));
		// Mode 3 duplicates the endpoint when the previous or next key is absent.
		const Key &prev = i ? _keys[i - 1] : a;
		const Key &next = i + 2 < _keys.size() ? _keys[i + 2] : b;
		for (uint j = 0; j < 3; ++j) {
			const float x = a.components[j], y = b.components[j], delta = y - x;
			const float start = a.tangent == 4 ? 0 : a.tangent == 3 ? (y - prev.components[j]) * 0.5f : delta;
			const float end = b.tangent == 4 ? 0 : b.tangent == 3 ? (next.components[j] - x) * 0.5f : delta;
			values[j] = x + u * (start + u * (3 * delta - 2 * start - end + u * (start + end - 2 * delta)));
		}
	}
	out.x = values[0];
	out.y = values[1];
	out.z = values[2];
	return true;
}

} // End of namespace Telltale
