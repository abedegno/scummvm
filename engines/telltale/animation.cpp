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


#include "telltale/animation.h"
#include "telltale/preferences.h"
#include "telltale/vector_track.h"
#include "common/bitstream.h"
#include "common/crc.h"
#include "common/endian.h"
#include "math/quat.h"

#include <float.h>

namespace Telltale {

namespace {

const uint64 kTransform = 0xe469742866da9111ULL;
const uint64 kAxisScale = 0x8535a38d15763109ULL;
const uint64 kRoot = 0x7dc5f26128ec8012ULL;

enum Group {
	kPackedRotation, kPackedPosition, kVisibility, kFieldOfView, kNeutral,
	kDirectRotation, kDirectPosition, kSingleRotation, kSinglePosition, kNoGroup
};

const uint64 kTypes[] = {
	0xb36577f91d1bf28cULL, 0xf8e76ec13e469046ULL,
	0xd713bf2f0eef6fe0ULL, 0x6b070125830ef084ULL, 0xda3d01bdbecede15ULL,
	0x1019453eb19c1abdULL, 0xf6f394af6e4003adULL,
	0x0684b3a160b2aed9ULL, 0x5f92f79d3fdcac13ULL
};

struct Descriptor {
	uint64 type;
	uint32 version;
};

const Descriptor kDescriptors[] = {
	{0x774cfa08ca715d06ULL, 0x05c681be}, {0x84283cb979d71641ULL, 0x1d4adba7},
	{0x004f023463d89fb0ULL, 0x8472f3d3}, {0x1019453eb19c1abdULL, 0x54b491b4},
	{0x918069bee7bda403ULL, 0x303ea0ee}, {0x88e2a4048b7cac53ULL, 0x09fcf001},
	{0x9c5798c4acdcdefeULL, 0xe249caa5}, {0xf6f394af6e4003adULL, 0x6765f631},
	{0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee}, {0x6e9b3398f0b327afULL, 0x57e3ea67}
};

bool match(const byte *&p, const Descriptor *descriptors, uint count) {
	for (uint i = 0; i < count; ++i, p += 12)
		if (READ_LE_UINT64(p) != descriptors[i].type || READ_LE_UINT32(p + 8) != descriptors[i].version)
			return false;
	return true;
}

// Property descriptors precede the transform descriptors. Their shared
// keyframed base is recorded only once, in the first group that uses it.
bool readDescriptors(const byte *&p, uint count, Group &property) {
	static const Descriptor neutral[] = {
		{kTypes[kNeutral], 0x7ef6455f}, {0x5ba42d3de8ef60abULL, 0x303ea0ee}, kDescriptors[5],
		{0x7c3b4835ac024c7eULL, 0xa66d764e}, {0x345ed4751ac4a74fULL, 0x87d3508d}
	};
	static const Descriptor visibility[] = {
		{kTypes[kVisibility], 0x34f09fe2}, {0x954b47e44a5ffa6eULL, 0x303ea0ee},
		kDescriptors[5], {0x5c7125ac81ed2bf7ULL, 0x07e47823}
	};
	static const Descriptor fieldOfView[] = {
		{kTypes[kFieldOfView], 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
		kDescriptors[5], {0xe2eb8a63e2065e7eULL, 0x07e47823}
	};
	property = kNoGroup;
	if (count == 7 && READ_LE_UINT64(p + 36) == kTypes[kVisibility]) {
		property = kVisibility;
		return match(p, kDescriptors, 3) && match(p, visibility, ARRAYSIZE(visibility));
	}
	if (count == 3 || count == 7 || count == 10)
		return match(p, kDescriptors, count);
	if ((count != 8 && count != 13) || !match(p, kDescriptors, 3))
		return false;
	if (count == 8) {
		property = kNeutral;
		return match(p, neutral, ARRAYSIZE(neutral));
	}
	property = READ_LE_UINT64(p) == kTypes[kVisibility] ? kVisibility : kFieldOfView;
	return match(p, property == kVisibility ? visibility : fieldOfView, 4) &&
	       match(p, kDescriptors + 3, 2) && match(p, kDescriptors + 6, 4);
}

bool invalid(Diagnostic &error, const Common::String &name, const char *reason) {
	error.code = "animation.format";
	error.resource = name;
	error.detail = reason;
	return false;
}

uint32 checksum(const ByteBuffer &data) {
	static const Common::CRC32 crc;
	return crc.crcFast(data.data(), data.size());
}

bool matchesName(const Common::String &name, uint64 symbol) {
	if (symbol == Preferences::hash(name.c_str(), name.size()))
		return true;

	// These LeChuckDemon members use LeChuck symbols in their headers.
	static const struct {
		const char *member;
		const char *header;
	} aliases[] = {
		{"lechuckdemon_headgesture_bob.anm", "lechuck_headgesture_bob.anm"},
		{"lechuckdemon_headgesture_lookdown.anm", "lechuck_headgesture_lookdown.anm"},
		{"lechuckdemon_headgesture_lookleft.anm", "lechuck_headgesture_lookleft.anm"},
		{"lechuckdemon_headgesture_lookright.anm", "lechuck_headgesture_lookright.anm"},
		{"lechuckdemon_headgesture_lookup.anm", "lechuck_headgesture_lookup.anm"},
		{"sk14_idle_lechuckdemon.anm", "sk14_idle_lechuck.anm"},
		{"sk14_lechuckdemon_fedup.anm", "sk14_lechuck_fedup.anm"}
	};
	for (const auto &alias : aliases)
		if (name.equalsIgnoreCase(alias.member))
			return symbol == Preferences::hash(alias.header, strlen(alias.header));
	// The two turn clips retain distinct symbols with no corresponding member.
	if (name.equalsIgnoreCase("sk14_move_lechuckdemonturnleft90.anm"))
		return symbol == 0x814f6db67db56425ULL;
	if (name.equalsIgnoreCase("sk14_move_lechuckdemonturnright90.anm"))
		return symbol == 0x4b33b690872706a1ULL;
	return false;
}

struct Value {
	float c[4] = {};

	Math::Quaternion rotation() const {
		return Math::Quaternion(c[0], c[1], c[2], c[3]);
	}

	void set(const Math::Quaternion &q) {
		c[0] = q.x();
		c[1] = q.y();
		c[2] = q.z();
		c[3] = q.w();
	}

	void interpolate(const Value &next, float u, bool quaternion) {
		if (quaternion) {
			set(rotation().slerpQuat(next.rotation(), u).normalize());
		} else {
			for (uint i = 0; i < 3; ++i)
				c[i] += u * (next.c[i] - c[i]);
		}
	}
};

using Bits = Common::BitStreamMemory8LSB;

bool finished(Bits &bits) {
	return bits.pos() <= bits.size() && bits.size() - bits.pos() < 8 &&
	       !bits.getBits(bits.size() - bits.pos());
}

float component(Bits &bits, uint width, float scale, bool signedValue) {
	if (!width)
		return 0;
	const double value = (double)bits.getBits(width) / ((1u << width) - 1);
	return scale * (signedValue ? 2 * value - 1 : value);
}

bool number(const byte *p, float &value) {
	const uint32 magnitude = READ_LE_UINT32(p) & 0x7fffffff;
	if (magnitude >= 0x7f800000 || (magnitude && magnitude < 0x00800000))
		return false;
	value = READ_LE_FLOAT32(p);
	return fabsf(value) <= 1000000;
}

// Both packed pose types use linear tangents, signed first or second
// differences and a shared scale per run. Their range tables differ.
bool packedValues(const byte *data, uint size, uint frames, bool quaternion, float frame, Value &out) {
	static const float rotationRanges[] = {0.01f, 0.05f, 0.1f, 0.5f, 0.7f, 0.8f, 1, 1.5f, 2, 2.5f, 3, 4, 5, 6};
	const uint dimensions = quaternion ? 4 : 3;
	Common::BitStreamMemoryStream stream(data, size);
	Bits bits(stream);
	if (bits.getBits(10) != frames)
		return false;
	uint widths[4];
	for (uint i = 0; i < dimensions; ++i) {
		widths[i] = bits.getBits(3);
		if (widths[i] > 5)
			return false;
	}
	const uint rangeBits = bits.getBits(4), index = bits.getBits(4);
	const uint runBits = bits.getBits(3) + 1;
	const bool literal = index == 15;
	const uint mode = bits.getBits(2);
	const bool perRun = bits.getBit();
	if (mode > 1 || (!mode && perRun) || (perRun && quaternion) || (literal && rangeBits) ||
	    (!literal && quaternion && index >= ARRAYSIZE(rotationRanges)))
		return false;
	const float range = literal ? 1 : quaternion ? rotationRanges[index] : VectorTrack::kVectorRanges[index];

	Value value, delta;
	if (quaternion)
		value.c[3] = 1;
	const uint first = (uint)frame;
	bool hold = false;
	uint key = 0;
	while (key < frames) {
		const bool second = bits.getBit();
		uint axisBits[4], total = 0;
		for (uint i = 0; i < dimensions; ++i) {
			axisBits[i] = bits.getBits(widths[i]);
			if (axisBits[i] > 17)
				return false;
			total += axisBits[i];
		}
		const uint run = bits.getBits(runBits);
		if (!run || run > frames - key)
			return false;
		float scale = range;
		if (total && literal) {
			byte raw[4];
			WRITE_LE_UINT32(raw, bits.getBits(32));
			if (!number(raw, scale))
				return false;
		} else if (total && rangeBits) {
			scale = range * bits.getBits(rangeBits) / ((1u << rangeBits) - 1);
		}
		const uint tangent = perRun ? bits.getBits(2) : mode;
		if (scale <= 0 || tangent > 1)
			return false;
		for (uint j = 0; j < run; ++j, ++key) {
			for (uint i = 0; i < dimensions; ++i) {
				const uint width = axisBits[i];
				const float change = component(bits, width, scale, true);
				delta.c[i] = second ? delta.c[i] + change : change;
				value.c[i] += delta.c[i];
			}
			if (quaternion) {
				// Feed the unit quaternion back to the next key, preserving
				// the original delta for second differences.
				Math::Quaternion q = value.rotation();
				const float norm = q.dotProduct(q);
				// At a sign flip the previous delta and a second
				// difference can reach 2 and 4 units respectively.
				if (norm < 0.0625f || norm > (second ? 50 : 10))
					return false;
				value.set(q.normalize());
			}
			if (key == first) {
				out = value;
				hold = tangent == 0;
			} else if (key == first + 1 && !hold) {
				out.interpolate(value, frame - first, quaternion);
			}
		}
	}
	return finished(bits);
}

bool packedTime(const byte *data, uint size, uint count, uint frames, float seconds, float &frame) {
	if (count == frames) {
		// Full tracks store zero second differences at 30 Hz. An eight-bit
		// run tops out at 255 keys, with the shorter run written first.
		frame = CLIP(seconds * 30, 0.0f, (float)(frames - 1));
		// A two-frame phoneme pose fits its entire run into 16 bits.
		if (frames == 2)
			return size == 2 && READ_LE_UINT16(data) == 0xa008;
		if (frames > 255)
			return size == 4 && frames <= 510 &&
			       READ_LE_UINT32(data) == (0x2038u | (frames - 255) << 14 | 1u << 22 | 255u << 23);
		uint bits = 0;
		for (uint n = frames; n > 1; n >>= 1)
			++bits;
		return size == 3 &&
		       (READ_LE_UINT16(data) | (uint)data[2] << 16) == (0x2000u | bits << 3 | frames << 14);
	}

	static const float ranges[] = {0.1f, 1.0f / 6, 1.0f / 3, 0.5f, 2.0f / 3, 1, 2};
	Common::BitStreamMemoryStream stream(data, size);
	Bits bits(stream);
	const uint width = bits.getBits(3), runBits = bits.getBits(3) + 1;
	const uint rangeBits = bits.getBits(4), index = bits.getBits(3);
	if (!width || width > 4 || runBits < 2 || (index == ARRAYSIZE(ranges) && rangeBits))
		return false;
	float step = 1.0f / 30, time = -step;
	frame = 0;
	uint key = 0;
	while (key < count) {
		const bool second = bits.getBit();
		const uint n = bits.getBits(width), run = bits.getBits(runBits);
		if (!run || run > count - key || n > 12 || (!second && (!key || !n)))
			return false;
		float scale = 0;
		if (n) {
			if (index == ARRAYSIZE(ranges)) {
				byte raw[4];
				WRITE_LE_UINT32(raw, bits.getBits(32));
				if (!number(raw, scale) || scale > frames / 30.0f)
					return false;
			} else {
				scale = rangeBits ? component(bits, rangeBits, ranges[index], false) : ranges[index];
			}
			if (scale <= 0)
				return false;
		}
		const uint maxValue = (1u << n) - 1;
		for (uint i = 0; i < run; ++i, ++key) {
			const uint value = bits.getBits(n);
			const double code = second ? 2.0 * value - maxValue : value;
			double decoded = n ? scale * code / maxValue : 0;
			if (second) {
				// Keep subnormal changes until addition, even in flush-to-zero mode.
				if (fabs(decoded) >= FLT_MIN)
					decoded = (float)decoded;
				decoded += step;
			}
			if (decoded < FLT_MIN)
				return false;
			step = (float)decoded;
			const float next = time + step;
			if (next <= time || (!key && fabsf(next) > 1.0f / 60) || (key && next < 0))
				return false;
			if (seconds >= next)
				frame = key;
			else if (key && seconds > time) {
				// The interval between rounded timestamps can itself be subnormal.
				const double start = time;
				frame = key - 1 + (float)((seconds - start) / (next - start));
			}
			time = next;
		}
	}
	return finished(bits) && fabsf(time - (frames - 1) / 30.0f) <= 1.0f / 60;
}

bool packedTrack(const ByteBuffer &data, uint &position, uint frames, bool quaternion, float seconds, Value &out) {
	if (position >= data.size())
		return false;
	uint size = data[position++];
	if (size == 255) {
		if (data.size() - position < 2)
			return false;
		size = READ_LE_UINT16(data.data() + position);
		position += 2;
		if (size < 255)
			return false;
	}
	if (size < 5 || size >= data.size() - position)
		return false;
	const byte *values = data.data() + position;
	position += size;
	const uint count = READ_LE_UINT16(values) & 1023;
	const uint times = data[position++];
	if (count < 2 || count > frames || !times || times == 255 || times > data.size() - position)
		return false;
	float frame;
	if (!packedTime(data.data() + position, times, count, frames, seconds, frame) ||
	    !packedValues(values, size, count, quaternion, frame, out))
		return false;
	position += times;
	return true;
}

// Splitting a take can shift even integral key times by a few float steps.
bool atFrame(float seconds, uint frame) {
	const float expected = frame / 30.0f;
	return frame ? fabsf(seconds - expected) <= 0.000002f : seconds == 0;
}

// Direct transforms and properties use sparse, independent keys on the 30 Hz grid.
bool sparseTrack(const ByteBuffer &data, uint &position, uint frames, Group group, float seconds, Value &out) {
	const bool quaternion = group == kDirectRotation;
	const bool pose = quaternion || group == kDirectPosition;
	const uint dimensions = quaternion ? 4 : pose ? 3 : 1;
	const uint size = group == kVisibility ? 1 : 4 * dimensions;
	if (data.size() - position < 2 * size + 4)
		return false;
	const byte *p = data.data() + position;
	if (group == kVisibility) {
		if (p[0] != '1' || p[1] != '1')
			return false;
		p += 2;
	} else {
		for (uint i = 0; i < 2 * dimensions; ++i, p += 4) {
			const bool one = pose ? i % dimensions == 3 : i == 1;
			if (READ_LE_UINT32(p) != (one ? 0x3f800000u : 0u))
				return false;
		}
	}
	const uint32 count = READ_LE_UINT32(p);
	p += 4;
	position += 2 * size + 4;
	const uint stride = 9 + size;
	if (!count || count > frames || count > (data.size() - position) / stride)
		return false;
	float previous = 0;
	bool step = false;
	for (uint i = 0; i < count; ++i, p += stride) {
		float time;
		if (!number(p, time) || time < 0 || time > frames / 30.0f ||
		    !atFrame(time, uint(time * 30 + 0.5f)) || (!i ? time != 0 : time <= previous))
			return false;
		const uint32 mode = READ_LE_UINT32(p + 5);
		if ((mode != 1 && mode != 2) || p[4] != (pose && mode == 1 ? '0' : '1'))
			return false;
		Value key;
		if (group == kVisibility) {
			if (mode != 1 || (p[9] != '0' && p[9] != '1'))
				return false;
			key.c[0] = p[9] == '1';
		} else {
			for (uint j = 0; j < dimensions; ++j)
				if (!number(p + 9 + j * 4, key.c[j]))
					return false;
			if (group == kFieldOfView && (key.c[0] <= 0 || key.c[0] >= 180))
				return false;
		}
		if (quaternion) {
			Math::Quaternion q = key.rotation();
			if (fabsf(q.dotProduct(q) - 1) > 0.0001f)
				return false;
			key.set(q.normalize());
		}
		if (!i || seconds >= time)
			out = key;
		else if (seconds > previous && !step)
			out.interpolate(key, (seconds - previous) / (time - previous), quaternion);
		step = mode == 1;
		previous = time;
	}
	position += count * stride;
	return count == 1 || atFrame(previous, frames - 1);
}

// The default face clips include two neutral defaults and a single identical
// lip key at time zero. Other lip profiles require their own reader.
bool neutralTrack(const ByteBuffer &data, uint &position) {
	if (data.size() - position < 85)
		return false;
	const byte *p = data.data() + position;
	for (uint i = 0; i < 3; ++i, p += 24) {
		if (i == 2) {
			if (READ_LE_UINT32(p) != 1 || READ_LE_UINT32(p + 4) || p[8] != '1' || READ_LE_UINT32(p + 9) != 1)
				return false;
			p += 13;
		}
		if (READ_LE_UINT64(p) != 0x5ca5959f3bc916c7ULL || READ_LE_UINT64(p + 8) ||
		    READ_LE_UINT32(p + 16) || READ_LE_UINT32(p + 20) != 0x3f800000)
			return false;
	}
	position += 85;
	return true;
}

bool singleRotation(uint32 code, Value &out) {
	// Three axis signs, eleven bits for sqrt(1 - w), then a point in
	// one octant. Row r contains 2r + 1 points and starts at r squared.
	const uint magnitude = (code >> 3) & 2047;
	const uint point = code >> 14;
	const uint row = (uint)sqrt((double)point);
	// Near-identity rotations can retain an axis on an octant boundary
	// after the angle quantizes to zero.
	if (row > 510 || (!magnitude && code && (!row || (point != row * row && point != row * row + 2 * row))))
		return false;
	const double polar = row * (M_PI / 2) / 510;
	const double azimuth = row ? (point - row * row) * (M_PI / 2) / (2 * row) : 0;
	const double a = magnitude / 2047.0;
	const double w = 1 - a * a;
	const double length = sqrt(1 - w * w);
	const double radius = length * sin(polar);
	out.c[0] = (code & 1 ? -radius : radius) * sin(azimuth);
	out.c[1] = (code & 2 ? -length : length) * cos(polar);
	out.c[2] = (code & 4 ? -radius : radius) * cos(azimuth);
	out.c[3] = w;
	return true;
}

bool readTrack(const ByteBuffer &data, uint &position, uint frames, Group group, float seconds, Value &out) {
	switch (group) {
	case kNeutral:
		return neutralTrack(data, position);
	case kVisibility:
	case kFieldOfView:
	case kDirectRotation:
	case kDirectPosition:
		return sparseTrack(data, position, frames, group, seconds, out);
	case kPackedRotation:
	case kPackedPosition:
		return packedTrack(data, position, frames, group == kPackedRotation, seconds, out);
	case kSingleRotation:
	case kSinglePosition: {
		if (data.size() - position < 4)
			return false;
		const byte *p = data.data() + position;
		position += 4;
		if (group == kSingleRotation)
			return singleRotation(READ_LE_UINT32(p), out);
		if (READ_LE_UINT32(p) == 0xffffffff) {
			// A vector outside the packed ranges follows as three floats.
			if (data.size() - position < 12)
				return false;
			for (uint i = 0; i < 3; ++i)
				if (!number(p + 4 + 4 * i, out.c[i]))
					return false;
			position += 12;
			return true;
		}
		VectorTrack track;
		Diagnostic error;
		SceneInlineVector value;
		if (!track.parse(p, 4, true, error) || !track.sample(seconds, value))
			return false;
		out.c[0] = value.x;
		out.c[1] = value.y;
		out.c[2] = value.z;
		return true;
	}
	case kNoGroup:
		break;
	}
	return false;
}

AnimationChannel *findChannel(Common::Array<AnimationChannel> &channels, uint64 joint) {
	for (auto &channel : channels)
		if (channel.joint == joint)
			return &channel;
	if (channels.size() >= 512)
		return nullptr;
	channels.emplace_back();
	channels.back().joint = joint;
	return &channels.back();
}

bool sampleRotation(const ByteBuffer &source, const AnimationChannel &channel, uint frames, float seconds,
                    SceneInlineQuaternion &rotation) {
	Value q;
	uint offset = channel.rotation;
	const Group group = channel.keyframed ? kDirectRotation : channel.staticRotation ? kSingleRotation : kPackedRotation;
	if (!channel.rotationBytes || !readTrack(source, offset, frames, group, seconds, q) ||
	    offset - channel.rotation != channel.rotationBytes)
		return false;
	rotation.x = q.c[0];
	rotation.y = q.c[1];
	rotation.z = q.c[2];
	rotation.w = q.c[3];
	return true;
}

bool samplePosition(const ByteBuffer &source, const AnimationChannel &channel, uint frames, float seconds,
                    SceneInlineVector &position) {
	Value v;
	uint offset = channel.translation;
	const Group group = channel.keyframed ? kDirectPosition : channel.staticTranslation ? kSinglePosition : kPackedPosition;
	if (!channel.translationBytes || !readTrack(source, offset, frames, group, seconds, v) ||
	    offset - channel.translation != channel.translationBytes)
		return false;
	position.x = v.c[0];
	position.y = v.c[1];
	position.z = v.c[2];
	return true;
}

} // End of anonymous namespace

bool AnimationClip::parse(const ByteBuffer &data, const Common::String &name, Diagnostic &error, NameSource source) {
	error.clear();
	if (data.size() < 76 || data.size() > 1024 * 1024 || name.size() <= 4 ||
			!name.hasSuffixIgnoreCase(".anm") || !Internal::isAsciiResourceName(name))
		return invalid(error, name, "Invalid animation size or name");

	const byte *b = data.data();
	const uint32 descriptors = READ_LE_UINT32(b + 4);
	if (memcmp(b, "ERTM", 4) || descriptors > (data.size() - 40) / 12)
		return invalid(error, name, "Unknown animation descriptor table");
	const byte *p = b + 8;
	Group property;
	if (!readDescriptors(p, descriptors, property))
		return invalid(error, name, "Invalid animation type or version");
	if (READ_LE_UINT32(p) != 1 || READ_LE_UINT32(p + 4) > 1 ||
	    !READ_LE_UINT64(p + 8) || (source == kHeaderName && !matchesName(name, READ_LE_UINT64(p + 8))))
		return invalid(error, name, "Unknown animation header or resource symbol");

	const bool speech = property == kNeutral && READ_LE_UINT32(p + 28) == 1;
	float duration;
	if (!number(p + 16, duration) || duration < 0 || duration > (speech ? 32 : 17))
		return invalid(error, name, "Duration outside animation profile");
	const uint frames = uint(duration * 30 + 0.5f) + 1;
	const uint32 groups = READ_LE_UINT32(p + 28);
	uint remaining = READ_LE_UINT32(p + 24);
	uint position = 40 + 12 * descriptors;
	// Some timed prop animations are empty, with only the clock present.
	const bool empty = descriptors == 3 && !remaining && !groups && duration > 0;
	const uint propertyGroups = property != kNoGroup;
	const bool standalone = groups == 1 && remaining == 1 && (speech || (property == kVisibility && descriptors == 7));
	// Flag 1 retains named joints as direct keys instead of compressing
	// each channel. The root can have only a rotation in this layout.
	const bool directJoints = READ_LE_UINT32(p + 4) == 1;
	if (directJoints && (descriptors != 10 || groups != 2))
		return invalid(error, name, "Invalid direct joint layout");
	const bool directClock = (descriptors == 10 || descriptors == 13) && groups <= propertyGroups + 3;
	// A constant pose has a single sample at time zero and no clock.
	if ((!speech && frames < 2 && (duration != 0 || descriptors != 3 || groups != 2)) ||
	    (!speech && !directClock && frames > 510) ||
	    !atFrame(duration, frames - 1) ||
	    (!empty && !standalone && (!remaining || groups < propertyGroups + 2 || groups > propertyGroups + 7)) || remaining > 1024 ||
	    READ_LE_UINT32(p + 20) != data.size() - (position - 12))
		return invalid(error, name, "Unsupported animation channel layout");

	Common::Array<AnimationChannel> channels;
	AnimationChannel root, axisScale;
	LipTrack lips;
	bool scaleOnly = false;
	uint propertyOffset = 0;
	uint next = 0;
	bool seen[ARRAYSIZE(kTypes)] = {};
	for (uint g = 0; g < groups; ++g) {
		if (data.size() - position < 12)
			return invalid(error, name, "Missing animation group");
		const uint64 type = READ_LE_UINT64(b + position);
		const uint count = READ_LE_UINT32(b + position + 8);
		position += 12;
		while (next < ARRAYSIZE(kTypes) && type != kTypes[next])
			++next;
		if (next == ARRAYSIZE(kTypes) || !count || count > remaining)
			return invalid(error, name, "Invalid animation encoding or count");
		const Group group = (Group)next++;
		seen[group] = true;
		remaining -= count;
		if (group == kVisibility || group == kFieldOfView || group == kNeutral) {
			const uint64 target = group == kVisibility ? 0x9c3c5c9dcb9e790eULL :
			                      group == kFieldOfView ? 0x284a26cda9e45d2dULL : 0x5838ddbed0b5f83dULL;
			// Some skeletal clips carry a pair of boolean attributes
			// instead of the actor visibility curve. They refer to distinct
			// symbols and must never override the whole model's visibility.
			if (property == group && group == kVisibility && count == 2) {
				uint64 previous = 0;
				for (uint i = 0; i < count; ++i) {
					if (data.size() - position < 28 || READ_LE_UINT32(b + position + 8) != 0x17000000)
						return invalid(error, name, "Invalid animation attribute");
					const uint64 symbol = READ_LE_UINT64(b + position);
					position += 12;
					Value value;
					if (!symbol || symbol == target || symbol == previous ||
					    !readTrack(data, position, frames, group, 0, value))
						return invalid(error, name, "Invalid animation attribute keys");
					previous = symbol;
				}
				continue;
			}
			if (property != group || count != 1 || data.size() - position < 12 ||
			    READ_LE_UINT64(b + position) != target || READ_LE_UINT32(b + position + 8) != 0x05000020)
				return invalid(error, name, "Invalid animation property");
			position += 12;
			propertyOffset = position;
			if (speech) {
				if (!lips.readAnimation(b + position, data.size() - position, duration))
					return invalid(error, name, "Invalid speech keys");
				position = data.size();
				continue;
			}
			Value value;
			if (!readTrack(data, position, frames, group, 0, value))
				return invalid(error, name, "Invalid animation property keys");
			continue;
		}
		// The scale property can occupy the first slot of the vector
		// group alongside ordinary bone translations.
		const bool scale = (group == kSinglePosition || group == kPackedPosition) &&
		                   data.size() - position >= 12 && READ_LE_UINT64(b + position) == kAxisScale;
		if (scale) {
			if (axisScale.translationBytes || READ_LE_UINT32(b + position + 8) != 0x05000020)
				return invalid(error, name, "Invalid axis scale channel");
			position += 12;
			axisScale.translation = position;
			axisScale.staticTranslation = group == kSinglePosition;
			Value value;
			if (!readTrack(data, position, frames, group, 0, value))
				return invalid(error, name, "Invalid axis scale keys");
			axisScale.translationBytes = position - axisScale.translation;
			if (count == 1) {
				scaleOnly = true;
				seen[group] = false;
				continue;
			}
		}
		const bool rotation = group == kPackedRotation || group == kDirectRotation || group == kSingleRotation;
		const bool direct = group == kDirectRotation || group == kDirectPosition;
		const uint32 flags = direct ? 0x04000000 : rotation ? 0x03000000 : 0x03000200;
		for (uint i = scale ? 1 : 0; i < count; ++i) {
			if (data.size() - position < 12)
				return invalid(error, name, "Missing animation channel");
			const uint32 actual = READ_LE_UINT32(b + position + 8);
			const bool plainVector = (group == kPackedPosition || group == kSinglePosition) && actual == 0x03000000;
			const bool bone = directJoints && direct && actual == (rotation ? 0x03000000u : 0x03000200u);
			if (actual != flags && !plainVector && !bone)
				return invalid(error, name, "Invalid animation channel flags");
			const uint64 joint = READ_LE_UINT64(b + position);
			position += 12;
			const bool control = joint == kRoot || joint == kTransform;
			if (!joint || (control && (!direct || bone)) || (!control && direct && !directJoints))
				return invalid(error, name, "Invalid animation target");
			AnimationChannel *channel = joint == kRoot ? &root : findChannel(channels, joint);
			if (!channel || (!directJoints && groups == propertyGroups + 2 && (i >= channels.size() || channels[i].joint != joint)))
				return invalid(error, name, "Unpaired animation target");
			uint32 &offset = rotation ? channel->rotation : channel->translation;
			uint32 &size = rotation ? channel->rotationBytes : channel->translationBytes;
			if (size)
				return invalid(error, name, "Duplicate animation channel");
			offset = position;
			Value value;
			if (!readTrack(data, position, frames, group, 0, value))
				return invalid(error, name, "Invalid animation keys");
			size = position - offset;
			channel->keyframed = direct;
			channel->staticTranslation |= group == kSinglePosition;
			channel->staticRotation |= group == kSingleRotation;
		}
	}
	if (position != data.size() || remaining || (channels.empty() && !empty && !standalone))
		return invalid(error, name, "Animation size or channel count mismatch");
	const uint poseGroups = groups - propertyGroups - scaleOnly;
	const bool directOnly = poseGroups == 2 && seen[kDirectPosition] && seen[kDirectRotation];
	const uint expected = standalone && !speech ? 7 : seen[kDirectPosition] ? 10 : seen[kDirectRotation] ? 7 : 3;
	const uint poseDescriptors = descriptors == 13 ? 10 : descriptors == 8 ? 3 : descriptors;
	// Some effects move joints with fixed local rotations, leaving the
	// only animated rotation on the actor root.
	const bool fixedRotations = seen[kDirectRotation] && !seen[kPackedRotation] &&
	                            seen[kSingleRotation] && seen[kSinglePosition];
	const bool mixed = seen[kSingleRotation] || (seen[kPackedPosition] && seen[kSinglePosition]);
	const bool packed = poseGroups == 4 && seen[kPackedRotation] && seen[kPackedPosition] &&
	                    seen[kDirectRotation] && seen[kDirectPosition];
	if ((!duration && !speech && (!seen[kSingleRotation] || !seen[kSinglePosition])) ||
	    poseDescriptors != expected || (directJoints && (!directOnly || channels.empty())) ||
	    (expected != 3 && !directOnly && !standalone && !root.rotationBytes) ||
	    (poseGroups > 2 && !fixedRotations && !packed && (!seen[kPackedRotation] || !mixed)) ||
	    (property != kNoGroup && !seen[property]) ||
	    (property == kVisibility && !standalone && !directOnly && poseGroups < 4) || (axisScale.translationBytes && !seen[kDirectPosition]) ||
	    (property == kFieldOfView && !directOnly) ||
	    (property == kNeutral && !speech && (!seen[kSingleRotation] || !seen[kSinglePosition] || seen[kPackedPosition])))
		return invalid(error, name, "Invalid animation group layout");
	for (const auto &channel : channels)
		if (!channel.rotationBytes || !channel.translationBytes)
			return invalid(error, name, "Unpaired animation joint");
	_root = root;
	_axisScale = axisScale;
	_lips = Common::move(lips);
	_visibility = property == kVisibility ? propertyOffset : 0;
	_fieldOfView = property == kFieldOfView ? propertyOffset : 0;
	_duration = duration;
	_frames = frames;
	_sourceSize = data.size();
	_checksum = checksum(data);
	_channels = Common::move(channels);
	return true;
}

bool AnimationClip::validSample(const ByteBuffer &source, float seconds) const {
	byte bytes[4];
	WRITE_LE_FLOAT32(bytes, seconds);
	const volatile uint32 bits = READ_LE_UINT32(bytes);
	return (bits & 0x7f800000) != 0x7f800000 && _frames && source.size() == _sourceSize && checksum(source) == _checksum;
}

bool AnimationClip::sample(const ByteBuffer &source, uint64 joint, float seconds,
                           SceneInlineVector &position, SceneInlineQuaternion &rotation) const {
	for (const auto &channel : _channels) {
		if (channel.joint != joint)
			continue;
		if (!validSample(source, seconds))
			return false;
		seconds = CLIP(seconds, 0.0f, _duration);
		SceneInlineQuaternion q;
		if (!sampleRotation(source, channel, _frames, seconds, q) ||
		    !samplePosition(source, channel, _frames, seconds, position))
			return false;
		rotation = q;
		return true;
	}
	return false;
}

bool AnimationClip::sampleAll(const ByteBuffer &source, float seconds, Common::Array<AnimationPose> &out) const {
	if (!validSample(source, seconds))
		return false;
	seconds = CLIP(seconds, 0.0f, _duration);
	Common::Array<AnimationPose> poses;
	poses.reserve(_channels.size());
	for (const auto &channel : _channels) {
		AnimationPose pose;
		pose.joint = channel.joint;
		if (!sampleRotation(source, channel, _frames, seconds, pose.rotation) ||
		    !samplePosition(source, channel, _frames, seconds, pose.position))
			return false;
		poses.push_back(pose);
	}
	out = Common::move(poses);
	return true;
}

bool AnimationClip::sampleRootRotation(const ByteBuffer &source, float seconds, SceneInlineQuaternion &rotation) const {
	return validSample(source, seconds) && sampleRotation(source, _root, _frames, CLIP(seconds, 0.0f, _duration), rotation);
}

bool AnimationClip::sampleRootTranslation(const ByteBuffer &source, float seconds, SceneInlineVector &position) const {
	return validSample(source, seconds) && samplePosition(source, _root, _frames, CLIP(seconds, 0.0f, _duration), position);
}

bool AnimationClip::sampleAxisScale(const ByteBuffer &source, float seconds, SceneInlineVector &scale) const {
	return _axisScale.translationBytes && validSample(source, seconds) &&
	       samplePosition(source, _axisScale, _frames, CLIP(seconds, 0.0f, _duration), scale);
}

bool AnimationClip::sampleVisibility(const ByteBuffer &source, float seconds, bool &visible) const {
	uint offset = _visibility;
	Value value;
	if (!offset || !validSample(source, seconds) ||
	    !readTrack(source, offset, _frames, kVisibility, CLIP(seconds, 0.0f, _duration), value))
		return false;
	visible = value.c[0] != 0;
	return true;
}

bool AnimationClip::sampleFieldOfView(const ByteBuffer &source, float seconds, float &degrees) const {
	uint offset = _fieldOfView;
	Value value;
	if (!offset || !validSample(source, seconds) ||
	    !readTrack(source, offset, _frames, kFieldOfView, CLIP(seconds, 0.0f, _duration), value))
		return false;
	degrees = value.c[0];
	return true;
}

} // End of namespace Telltale
