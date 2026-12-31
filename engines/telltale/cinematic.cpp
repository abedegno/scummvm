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
#include "math/quat.h"
#include "telltale/cinematic.h"
#include "telltale/preferences.h"
#include "telltale/ttarch.h"

namespace Telltale {
namespace {

const uint64 kFloat = 0x6b070125830ef084ULL;
const uint64 kLip = 0xda3d01bdbecede15ULL;
const uint64 kString = 0x72d57a55d36d2c57ULL;
const uint64 kInt = 0x4492c4cea3c7d14dULL;
const uint64 kMeshHandle = 0x5ab7a3011948922bULL;
const uint64 kSoundHandle = 0x13701cc75d2e8f76ULL;
const uint64 kAnimOrChore = 0xe2acf7cebea09992ULL;
const uint64 kBool = 0xd713bf2f0eef6fe0ULL;
const uint64 kPhonemeTable = 0xee65a936c01e9c9aULL;
const uint64 kQuaternion = 0x1019453eb19c1abdULL;
const uint64 kVector = 0xf6f394af6e4003adULL;
const uint64 kColor = 0xcd9b448f1003e791ULL;
const uint64 kSingleVector = 0x5f92f79d3fdcac13ULL;
const uint64 kTextScale = 0x9808c3612c17497cULL;
const uint64 kTextColor = 0xa055586a6075983cULL;
const uint64 kTextDialogKey = 0x650149090b257367ULL;
const uint64 kCompressedVector = 0xf8e76ec13e469046ULL;

const uint64 kActiveCamera = 0x38d71a4440796addULL;
const uint64 kTransform = 0xe469742866da9111ULL;
const uint64 kPosition = 0xa1fb3b4404d8c439ULL;
const uint64 kRotation = 0x53f29be330d2d613ULL;
const uint64 kAxisScale = 0x8535a38d15763109ULL;
const uint64 kAlpha = 0xf8407c48dbd6b349ULL;
const uint64 kGlobalScale = 0x5da54d14fd6ff2e8ULL;
const uint64 kVisible = 0x9c3c5c9dcb9e790eULL;
const uint64 kLightIntensity = 0x9bf739c3aa0cb52dULL;
const uint64 kBackgroundColor = 0x7d913146e3037ec4ULL;
const uint64 kLightColor = 0x2718db2f25907aeeULL;
const uint64 kIdle = CinematicChannel::kIdle;
const uint64 kFov = 0x284a26cda9e45d2dULL;
const uint64 kTime = CinematicChannel::kTime;
const uint64 kContribution = 0x9bd341586e7fb5f6ULL;
const uint64 kPan = 0xd4ea83fdb828a5beULL;
const uint64 kPitch = 0xa3795043d4771e81ULL;
const uint32 kTextureOffsetU = 0x11000000;
const uint32 kTextureName = 0x16000000;
const uint32 kTextureBool = 0x17000000;

const uint kMaxResources = 2048;
const uint kMaxTargets = 1024;
const uint kMaxChannels = 32;
const uint kMaxKeys = 1024;
const uint kMaxIntervals = 512;
const float kMaxTime = 86400;
// Split dialogues can retain tracks from the adjacent part of the
// recording. They still play only over the declared clip duration.
const float kMaxTrim = 120;

struct Descriptor {
	uint64 type;
	uint32 version;
};

const Descriptor kDescriptors[] = {
	{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
	{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
	{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
	{kFloat, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
	{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
	{0x2e6fe36f92e0e957ULL, 0xb25d00a7}, {kLip, 0x7ef6455f},
	{0x5ba42d3de8ef60abULL, 0x303ea0ee}, {0x7c3b4835ac024c7eULL, 0xa66d764e},
	{kString, 0x522ca8df}, {0xe0fdb8250ad3923dULL, 0x303ea0ee},
	{0x64bcead0f0233316ULL, 0x9d3958b5}, {kAnimOrChore, 0xb12b72e5},
	{0xcf8a73b34bc665ccULL, 0x303ea0ee}, {0xa5b4e0529a022754ULL, 0xe1bc3af9},
	{0x23f45a685c64f85fULL, 0x0e6d7267}, {kBool, 0x34f09fe2},
	{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
	{kPhonemeTable, 0x522ca8df}, {0xc604c9307f8a6eb1ULL, 0x303ea0ee},
	{0x50244e8c35100e64ULL, 0x9d3958b5}, {kQuaternion, 0x54b491b4},
	{0x918069bee7bda403ULL, 0x303ea0ee}, {0x9c5798c4acdcdefeULL, 0xe249caa5},
	{kVector, 0x6765f631}, {0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee},
	{0x6e9b3398f0b327afULL, 0x57e3ea67}, {kColor, 0x87b9d52b},
	{0xca874e09192e2598ULL, 0x303ea0ee}, {0xc16762f7763d62abULL, 0xbda12e25},
	{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
	{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4},
	{0x599c62c7a01a35e3ULL, 0x9146fcaa}, // Look-at controls
	{0x345ed4751ac4a74fULL, 0x87d3508d}, // Keyed lip data
	{kInt, 0x34f09fe2}, {0x586df4e458014768ULL, 0x303ea0ee},
	{0x7a8b06ccc243c6eaULL, 0x07e47823}, {kMeshHandle, 0x522ca8df},
	{0x2b1a694f2f80deecULL, 0x303ea0ee}, {0x6113dd4685b2760cULL, 0x9d3958b5},
	{kSoundHandle, 0x522ca8df}, {0xe7d7c131b05a9d80ULL, 0x303ea0ee},
	{0xcc644d410f58e65cULL, 0x9d3958b5}
};
const uint kFullDescriptorCount = 40;

enum Profile {
	kFull, kInterface, kInventoryOpen, kInventoryClose, kExamine, kContainer, kCombine, kCombineIdle,
	kActor, kDialog, kLookAt, kTextureTransform, kOverlay, kActorBlocking, kVisibility, kFloatTrack, kSceneBlocking,
	kEnsemble, kFace, kEyeTexture, kLightTexture, kAtlas, kAtlasSound,
	kAttachedEffect, kLightHold, kColorPose, kStorm, kStormOff, kSequence, kPackedScale, kEmpty
};

bool sceneSequence(Profile profile) {
	return profile == kFull || profile == kSequence || profile == kDialog;
}

bool inventory(Profile profile) {
	return profile >= kInventoryOpen && profile <= kCombineIdle;
}

bool attachments(Profile profile) {
	return profile == kActor || profile == kActorBlocking || profile == kFace || profile == kVisibility || profile == kEnsemble ||
	       profile == kEyeTexture || profile == kLightTexture || profile == kAttachedEffect;
}

bool lightState(Profile profile) {
	return profile == kLightHold || profile == kColorPose;
}

bool atlas(Profile profile) {
	return profile == kAtlas || profile == kAtlasSound;
}

// Non-empty layouts share the first six descriptors and the three target descriptors at 37..39.
// Several clips have the same count with different descriptor orders.
struct Layout {
	Profile profile;
	uint count;
	byte order[ARRAYSIZE(kDescriptors) - 9];

	uint index(uint i) const {
		if (profile == kFull || i < 6)
			return i;
		return i < count - 3 ? order[i - 6] : kFullDescriptorCount - (count - i);
	}

	bool declares(uint64 type) const {
		if (profile == kFull)
			return type != kInt && type != kMeshHandle && type != kSoundHandle && type != kDescriptors[41].type;
		// Packed vectors have no KeyframedValue descriptor.
		if (profile == kPackedScale)
			return type == kCompressedVector || type == kSingleVector;
		if (type == kSingleVector)
			return profile == kSequence;
		if (type == kCompressedVector)
			return profile == kCombine || profile == kCombineIdle || profile == kEnsemble || profile == kStorm ||
			       profile == kSequence || profile == kSceneBlocking || profile == kActorBlocking;
		for (uint i = 6; i < count - 3; ++i)
			if (kDescriptors[index(i)].type == type)
				return true;
		return false;
	}
};

const Layout kLayouts[] = {
	{kFull, kFullDescriptorCount, {}},
	{kEmpty, 4, {}},
	{kPackedScale, 9, {}},
	{kActor, 14, {6, 7, 8, 9, 10}},
	{kSequence, 14, {33, 34, 8, 35, 36}},
	{kSequence, 14, {17, 18, 8, 19, 20}},
	{kSequence, 26, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 21, 22, 23}},
	{kAttachedEffect, 25, {21, 22, 8, 6, 7, 9, 14, 15, 10, 27, 28, 29, 30, 31, 32, 23}},
	{kLightHold, 17, {6, 7, 8, 9, 33, 34, 35, 36}},
	{kSequence, 17, {33, 34, 8, 35, 36, 6, 7, 9}},
	{kColorPose, 23, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36}},
	{kStormOff, 17, {6, 7, 8, 9, 21, 22, 23, 10}},
	{kFace, 17, {6, 7, 8, 9, 10, 24, 25, 26}},
	{kFace, 17, {24, 25, 8, 26, 6, 7, 9, 10}},
	{kFace, 24, {6, 7, 8, 9, 10, 40, 24, 25, 26, 27, 28, 29, 30, 31, 32}},
	{kFace, 24, {6, 7, 8, 9, 10, 24, 25, 26, 40, 27, 28, 29, 30, 31, 32}},
	{kEyeTexture, 18, {21, 22, 8, 23, 6, 7, 14, 15, 16}},
	{kAtlas, 18, {21, 22, 8, 23, 6, 7, 9, 14, 15}},
	{kAtlasSound, 18, {21, 22, 8, 6, 7, 9, 14, 15, 10}},
	{kLightTexture, 27, {33, 34, 8, 35, 36, 6, 7, 9, 21, 22, 14, 15, 27, 28, 29, 30, 31, 32}},
	{kLookAt, 15, {6, 7, 8, 9, 10, 40}},
	{kTextureTransform, 17, {21, 22, 8, 6, 7, 9, 14, 15}},
	{kOverlay, 17, {21, 22, 8, 23, 33, 34, 35, 36}},
	{kDialog, 20, {6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}},
	{kDialog, 20, {11, 12, 8, 13, 14, 15, 16, 6, 7, 9, 10}},
	{kFloatTrack, 13, {6, 7, 8, 9}},
	{kVisibility, 13, {21, 22, 8, 23}},
	{kInterface, 16, {21, 22, 8, 23, 6, 7, 9}},
	{kSceneBlocking, 19, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32}},
	{kActorBlocking, 20, {6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32}},
	{kEnsemble, 31, {6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32, 11, 12, 13, 21, 22, 23, 40, 17, 18, 19, 20}},
	{kInterface, 22, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 21, 22, 23}},
	{kInventoryOpen, 29, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 21, 22, 23, 14, 15, 33, 34, 35, 36, 10}},
	{kInventoryClose, 26, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 21, 22, 23, 33, 34, 35, 36}},
	{kExamine, 24, {6, 7, 8, 9, 21, 22, 14, 15, 16, 10, 23, 33, 34, 35, 36}},
	{kExamine, 24, {6, 7, 8, 9, 21, 22, 14, 15, 16, 23, 10, 33, 34, 35, 36}},
	{kContainer, 20, {21, 22, 8, 6, 7, 14, 15, 16, 9, 23, 10}},
	{kCombine, 23, {6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 10, 21, 22, 23}},
	{kCombineIdle, 27, {6, 7, 8, 9, 21, 22, 23, 27, 28, 29, 30, 31, 32, 10, 17, 18, 19, 20}}
};

class Cursor {
public:
	Cursor(const byte *data, uint32 size) : _next(data), _left(size) {}

	const byte *take(uint32 n) {
		if (n > _left)
			return nullptr;
		const byte *p = _next;
		_next += n;
		_left -= n;
		return p;
	}

	bool done() const { return !_left; }

	bool read(uint32 &value) {
		const byte *p = take(4);
		if (!p)
			return false;
		value = READ_LE_UINT32(p);
		return true;
	}

	bool word(uint32 value, uint repeat = 1) {
		uint32 actual;
		for (uint i = 0; i < repeat; ++i)
			if (!read(actual) || actual != value)
				return false;
		return true;
	}

	bool hash(uint64 &value) {
		const byte *p = take(8);
		if (!p)
			return false;
		value = READ_LE_UINT64(p);
		return true;
	}

	bool symbol(uint64 expected) {
		uint64 n;
		return hash(n) && n == expected;
	}

	bool tags(const char *str) {
		const uint n = strlen(str);
		const byte *p = take(n);
		return p && !memcmp(p, str, n);
	}

	bool scalar(float &value, float limit = 1000000, bool rotation = false) {
		const byte *p = take(4);
		if (!p)
			return false;
		const uint32 bits = READ_LE_UINT32(p);
		// A near-identity rotation can carry a subnormal component.
		// Canonicalize it before the unit-length check on every platform.
		if (rotation && !(bits & 0x7f800000)) {
			value = 0;
			return true;
		}
		if ((bits & 0x7f800000) == 0x7f800000 || ((bits & 0x7fffffff) && !(bits & 0x7f800000)))
			return false;
		value = READ_LE_FLOAT32(p);
		return fabs(value) <= limit;
	}

	bool name(Common::String &out, bool optional = false, bool qualified = false) {
		uint32 n;
		if (!read(n) || n > 255 || (!optional && !n))
			return false;
		const byte *p = take(n);
		if (!p)
			return false;
		for (uint i = 0; i < n; ++i)
			if (p[i] < 32 || p[i] > 126)
				return false;
		out = Common::String((const char *)p, n);
		return !n || qualified || Internal::isFlatResourceName(out);
	}

private:
	const byte *_next;
	uint32 _left;
};

uint64 symbol(const Common::String &s) {
	return Preferences::hash(s.c_str(), s.size());
}

bool filename(const Common::String &s, const char *suffix) {
	return s.size() > strlen(suffix) && s.hasSuffixIgnoreCase(suffix) &&
	       Internal::isFlatResourceName(s.substr(0, s.size() - strlen(suffix)));
}

// Scene sequences serialize the types they actually use. A shared value
// descriptor appears only once, with the first track group that needs it.
// Check the versions and complete groups without prescribing track order.
bool sequenceLayout(Cursor &c, uint count, Layout &layout) {
	if (count < 16 || count > ARRAYSIZE(kDescriptors))
		return false;
	layout.profile = kSequence;
	layout.count = count;
	bool seen[ARRAYSIZE(kDescriptors)] = {};
	for (uint i = 0; i < count; ++i) {
		uint64 type;
		uint32 version;
		if (!c.hash(type) || !c.read(version))
			return false;
		uint index = 0;
		while (index < ARRAYSIZE(kDescriptors) && kDescriptors[index].type != type)
			++index;
		if (index == ARRAYSIZE(kDescriptors) || seen[index] || kDescriptors[index].version != version)
			return false;
		// String keys follow their value descriptor, with only the shared
		// keyframed base allowed between them.
		if (index == 16 && (i < 7 || (layout.index(i - 1) != 15 &&
		    (i < 8 || layout.index(i - 1) != 8 || layout.index(i - 2) != 15))))
			return false;
		seen[index] = true;
		if (i < 6 || i >= count - 3) {
			if (index != layout.index(i))
				return false;
		} else {
			layout.order[i - 6] = index;
		}
	}
	if (!seen[6] || !seen[7] || !seen[8] || !seen[9] || !(seen[10] || seen[11] || seen[14] || seen[17] || seen[42] || seen[45] || seen[48]))
		return false;
	static const byte groups[][2] = {{11, 13}, {14, 15}, {17, 19}, {21, 22}, {24, 26}, {27, 32}, {33, 36},
	                                {42, 44}, {45, 47}, {48, 50}};
	for (const auto &group : groups)
		for (uint i = group[0] + 1; i <= group[1]; ++i)
			if (seen[i] != seen[group[0]])
				return false;
	// Default-only channels omit their key descriptors. readKeys checks
	// that any non-empty group also declares the individual key type.
	return (!seen[16] || seen[14]) && (!seen[20] || seen[17]) &&
	       (!seen[23] || seen[21]) && (!seen[41] || seen[11]);
}

const Layout *readLayout(Cursor &c, Layout &sequence) {
	uint32 count;
	if (!c.tags("ERTM") || !c.read(count))
		return nullptr;
	for (const Layout &layout : kLayouts) {
		if (count != layout.count)
			continue;
		Cursor candidate = c;
		uint i = 0;
		for (; i < count; ++i) {
			const Descriptor &d = kDescriptors[layout.index(i)];
			if (!candidate.symbol(d.type) || !candidate.word(d.version))
				break;
		}
		if (i == count) {
			c = candidate;
			return &layout;
		}
	}
	return sequenceLayout(c, count, sequence) ? &sequence : nullptr;
}

bool header(Cursor &c, const Common::String &member, Profile profile, Common::String &scene, float &length,
            uint32 &count, uint32 &targets, uint32 &delay) {
	Common::String name;
	auto properties = [&]() {
		uint32 flags;
		if (!c.word(1) || !c.read(flags) || !c.word(0))
			return false;
		if (flags == 1024 && (profile == kDialog || profile == kSequence)) {
			if (!c.word(28) || !c.word(0) || !c.word(1) || !c.word(0, 2))
				return false;
		} else if (flags) {
			return false;
		}
		return c.word(8) && c.word(0);
	};
	if (!c.name(name) || !filename(name, ".chore") || !name.equalsIgnoreCase(member) || !c.tags("0") ||
	    !c.scalar(length, kMaxTime) || length < 0 || !c.read(count) || !c.read(targets))
		return false;
	// An empty exchange may still have an authored delay.
	if (profile == kEmpty) {
		if (count || targets)
			return false;
	} else if (!length || !count || count > kMaxResources || !targets || targets > kMaxTargets) {
		return false;
	}
	if (!properties() || !c.tags("01") || !c.name(scene, profile == kActor) || (!scene.empty() && !filename(scene, ".scene")))
		return false;
	const byte *flag = c.take(1);
	return flag && (*flag == '0' || (profile == kSequence && *flag == '1')) && c.read(delay) &&
	       (!delay || (profile == kSequence && delay <= 0x7fffffffU)) && c.symbol(0x87148a6c74762518ULL);
}

bool readValue(Cursor &c, const CinematicChannel &channel, MenuValue &value, const Common::String &member, bool lightGain = false) {
	switch (channel.type) {
	case kBool: {
		const byte *p = c.take(1);
		if (!p || (*p != '0' && *p != '1'))
			return false;
		value.type = MenuValue::kBool;
		value.boolean = *p == '1';
		return true;
	}
	case kInt: {
		uint32 raw;
		if (!c.read(raw))
			return false;
		value.type = MenuValue::kInt;
		value.integer = (int32)raw;
		return true;
	}
	case kMeshHandle:
	case kSoundHandle:
	case kString:
	case kPhonemeTable: {
		value.type = MenuValue::kString;
		const bool camera = channel.property == kActiveCamera;
		if (!c.name(value.string, true, camera || channel.property == CinematicChannel::kScriptCommand))
			return false;
		if (value.string.empty())
			return true;
		if (channel.type == kMeshHandle)
			return filename(value.string, ".d3dmesh");
		if (channel.type == kSoundHandle)
			return filename(value.string, ".wav");
		if (camera)
			return value.string.hasPrefixIgnoreCase(member + ":") &&
			       (value.string.size() == member.size() + 1 || Internal::isFlatResourceName(value.string.substr(member.size() + 1)));
		if (channel.flags == kTextureName) {
			// Some authored Windows texture paths include a trailing dot.
			if (value.string.hasSuffixIgnoreCase(".d3dtx."))
				value.string.deleteLastChar();
			return filename(value.string, ".d3dtx");
		}
		return channel.type != kPhonemeTable || filename(value.string, ".ptable");
	}
	case kAnimOrChore: {
		Common::String animation, chore;
		if (!c.name(animation, true) || !c.name(chore, true) || (!animation.empty() && !chore.empty()) ||
		    (!animation.empty() && !filename(animation, ".anm")) || (!chore.empty() && !filename(chore, ".chore")))
			return false;
		value.type = MenuValue::kString;
		value.string = animation.empty() ? chore : animation;
		return true;
	}
	case kFloat:
		value.type = MenuValue::kFloat;
		return c.scalar(value.components[0]);
	case kQuaternion:
	case kColor:
	case kVector: {
		value.type = channel.type == kColor ? MenuValue::kColor :
		             channel.type == kVector ? MenuValue::kVector : MenuValue::kQuaternion;
		float norm = 0;
		for (uint i = 0; i < (channel.type == kVector ? 3U : 4U); ++i) {
			float &v = value.components[i];
			if (!c.scalar(v, 1000000, channel.type == kQuaternion) || (channel.type == kColor && (v < 0 || v > (lightGain && i < 3 ? 3 : 1))))
				return false;
			norm += v * v;
		}
		return channel.type != kQuaternion || fabs(norm - 1) < 0.0001f;
	}
	default:
		return false;
	}
}

// Automatic tangents can overshoot normalized source time. Check the equivalent
// cubic Bezier control points. Linear and flat tangents stay within the endpoint range.
bool boundedTimeCurve(const Common::Array<CinematicKey> &keys) {
	for (uint i = 0; i < keys.size(); ++i) {
		if (keys[i].tangent != 3)
			continue;
		const float value = keys[i].value.components[0];
		const float previous = i ? keys[i - 1].value.components[0] : value;
		const float next = i + 1 < keys.size() ? keys[i + 1].value.components[0] : value;
		const float distance = (next - previous) / 6;
		if ((i && (value - distance < 0 || value - distance > 1)) ||
		    (i + 1 < keys.size() && (value + distance < 0 || value + distance > 1)))
			return false;
	}
	return true;
}

// Some attached props carry the Time range of a shorter animation on their parent.
struct AttachedRange {
	const CinematicResource *resource = nullptr;
	float duration = 0;
};

bool readKeys(Cursor &c, CinematicChannel &channel, const Common::String &member, float duration,
              CinematicResource &resource, const Layout &layout, AttachedRange &range) {
	const Profile profile = layout.profile;
	if (channel.type == kSingleVector) {
		Diagnostic error;
		return channel.scale.parse(c.take(4), 4, true, error);
	}
	if (channel.type == kCompressedVector) {
		const byte *data = c.take(1);
		if (!data || !c.take(data[0]))
			return false;
		const byte *times = c.take(1);
		if (!times || !c.take(times[0]))
			return false;
		const uint size = 2 + data[0] + times[0];
		Diagnostic error;
		// Inventory scales use the menu time range table instead of explicit scales.
		const bool menuRange = inventory(profile) || (profile == kPackedScale && channel.property == kAxisScale);
		const bool parsed = menuRange ? channel.scale.parse(data, size, false, error) :
		                                channel.scale.parseCinematic(data, size, error);
		return parsed && channel.scale.duration() <= duration;
	}
	if (channel.type == kLip) {
		// Default-only mouth channels omit the descriptor for individual keys.
		for (uint i = 0; i < 2; ++i)
			if (!c.symbol(LipTrack::kNeutral) || !c.word(0, 3) || !c.word(0x3f800000))
				return false;
		uint32 count;
		if (!c.read(count) || count > LipTrack::kMaxKeys)
			return false;
		const uint size = count * LipTrack::kKeyBytes;
		if (!count)
			return !(channel.flags & 1);
		return layout.declares(kDescriptors[41].type) && resource.lips.empty() && resource.lips.read(c.take(size), size, duration + (channel.flags & 1 ? kMaxTrim : 0));
	}

	MenuValue low, high;
	uint32 count;
	if (!readValue(c, channel, low, member) || !readValue(c, channel, high, member) ||
	    !c.read(count) || count > kMaxKeys || !low.string.empty() || !high.string.empty())
		return false;
	if (count && ((channel.type == kString && !layout.declares(kDescriptors[16].type)) ||
	              (channel.type == kAnimOrChore && !layout.declares(kDescriptors[20].type))))
		return false;
	if (channel.type == kInt && low.integer > high.integer)
		return false;
	const float lower = low.components[0], upper = high.components[0];
	const uint64 key = channel.property;
	if (inventory(profile) || profile == kOverlay || profile == kTextureTransform || profile == kVisibility ||
	    profile == kEyeTexture || profile == kLightTexture || atlas(profile) || lightState(profile) ||
	    profile == kAttachedEffect || profile == kStorm || profile == kStormOff) {
		if (!count && resource.type == CinematicResource::kInline)
			return false;
		if (channel.type == kBool && (!low.boolean || !high.boolean))
			return false;
		if (channel.type == kColor) {
			for (uint i = 0; i < 4; ++i)
				if (low.components[i] != (i == 3 ? 1 : 0) || high.components[i] != low.components[i])
					return false;
		}
	}
	if (profile != kFull && resource.type == CinematicResource::kTexture && channel.type == kFloat) {
		const float bounds[][2] = {{-1, 1}, {-1, 1}, {0, 2}, {0, 2}, {-180, 180}};
		const uint axis = (channel.flags - kTextureOffsetU) >> 24;
		if (axis >= ARRAYSIZE(bounds))
			return false;
		if (profile == kAttachedEffect && !axis) {
			if (lower != 0 || upper != 2)
				return false;
		} else if (atlas(profile) && axis < 2) {
			if (lower != 0 || upper != 1)
				return false;
		} else if (profile == kSequence) {
			// Scrolling banners use negative offsets and partial repeats.
			const float ranges[][2] = {{-16, 16}, {-16, 16}, {0, 16}, {0, 16}, {-180, 180}};
			if (lower < ranges[axis][0] || upper > ranges[axis][1] || lower >= upper)
				return false;
		} else if (profile == kTextureTransform || profile == kLightTexture) {
			// Scene effects can scroll and tile beyond the inventory defaults.
			const float ranges[][2] = {{-1, 6}, {-2, 15}, {0, 13}, {0, 7}, {-180, 180}};
			if (lower < ranges[axis][0] || upper > ranges[axis][1] || lower >= upper)
				return false;
		} else if (lower != bounds[axis][0] || upper != bounds[axis][1]) {
			return false;
		}
	}
	// Reused speech or animation tracks may keep the original duration in
	// the editor bounds. Their Time keys are still normalized below.
	const bool replaced = (resource.type == CinematicResource::kLanguage ||
	                       (((profile == kSequence || profile == kDialog) &&
	                         (resource.type == CinematicResource::kAnimation || resource.type == CinematicResource::kChore ||
	                          resource.type == CinematicResource::kSound)) ||
	                        (profile == kActor && resource.type == CinematicResource::kAnimation && resource.priority > 1))) &&
	                      upper > 0 && upper <= kMaxTime;
	if (channel.type == kFloat && key == kTime && upper != 1 && upper != resource.duration && !replaced) {
		if (range.resource || (profile != kActor && profile != kFace) || resource.type != CinematicResource::kAnimation ||
		    count != 2 || resource.priority != 1 || upper <= 0 || upper >= resource.duration)
			return false;
		range.resource = &resource;
		range.duration = upper;
	}
	if (channel.type == kFloat && (lower > upper || (key == kTime && lower != 0) ||
	    (key == kContribution && (lower != 0 || upper != 1)) || (key == kPan && (lower != -1 || upper != 1)) ||
	    (key == kPitch && (lower != 0 || upper != 2))))
		return false;
	const bool pose = channel.type == kQuaternion || channel.type == kVector;
	const bool discrete = low.type == MenuValue::kString || low.type == MenuValue::kBool || channel.type == kInt;
	const bool control = key == kTime || key == kContribution || key == kPan || key == kPitch;
	const bool bounded = !control || (!sceneSequence(profile) && resource.type == CinematicResource::kSound);
	// A cut can end before an effect finishes. Its source curve can still
	// cover the entire sample, even on an actor with no animation.
	float endTime = duration;
	if (resource.type == CinematicResource::kSound) {
		if (profile == kAtlasSound)
			endTime = resource.duration;
		else if (profile == kActor)
			endTime += resource.duration;
	}
	const bool lightGain = (profile == kExamine || profile == kSequence) && key == kLightColor;
	// Nested chores can carry a curved remapping beyond their active
	// interval. Evaluation clamps source time to the child duration.
	const bool curvedChore = (profile == kActor || profile == kDialog || profile == kActorBlocking || profile == kSequence) && key == kTime &&
	                         resource.type == CinematicResource::kChore;
	const bool curvedTime = (profile == kActor || profile == kActorBlocking || profile == kEnsemble || profile == kSequence) && key == kTime &&
	                        resource.type == CinematicResource::kAnimation;
	const bool trimmed = (profile == kSequence || profile == kDialog) &&
	                     (channel.flags == 0x05001020 || key == kActiveCamera || channel.type == kBool ||
	                      (profile == kSequence && (pose || key == kFov || channel.type == kAnimOrChore || channel.type == kPhonemeTable)));
	const float earliest = trimmed || (profile == kSequence && control) ? -kMaxTrim :
	                       (profile == kEnsemble || profile == kSceneBlocking || profile == kFace) && key == kContribution && resource.flags == 16 ? -1.00002f : -1;
	for (uint i = 0; i < count; ++i) {
		CinematicKey frame;
		if (!c.scalar(frame.time, kMaxTime) || frame.time < earliest || (i && frame.time < channel.keys.back().time) ||
		    (bounded && !trimmed && frame.time < ((pose && (profile == kSequence || profile == kSceneBlocking)) || (profile == kFloatTrack && key == kLightIntensity) ? -0.000002f : 0)))
			return false;
		const byte *mark = c.take(1);
		if (!mark || !c.read(frame.tangent) || frame.tangent < 1 || frame.tangent > 4 ||
		    *mark != (pose && frame.tangent == 1 ? '0' : '1') || (key == kTime && frame.tangent > 2 && !curvedTime && !curvedChore) ||
		    !readValue(c, channel, frame.value, member, lightGain))
			return false;
		// Split sequences retain both sides of cuts. evaluate() advances past
		// ties so the incoming key takes effect on the frame of the cut.
		if (profile != kSequence && i && frame.time == channel.keys.back().time) {
			// Lightning jumps from zero at a coincident pair.
			const auto &previous = channel.keys.back();
			if (profile != kSceneBlocking || key != kLightIntensity || previous.tangent != 2 || frame.tangent != 2 ||
			    previous.value.components[0] != 0 || frame.value.components[0] <= 0)
				return false;
		}
		// A final expression reset can be outside the presentation range.
		const bool reset = sceneSequence(profile) && key == 0x16637976bee9313dULL &&
		                   i + 1 == count && frame.time - endTime <= 1 && frame.value.string.equalsIgnoreCase("Default");
		if (bounded && frame.time > endTime + (trimmed ? kMaxTrim : 0) && !reset) {
			// A stepped atlas may reset its horizontal offset just beyond the end of the visible cycle.
			if (profile != kTextureTransform || channel.flags != kTextureOffsetU || !i || i + 1 != count ||
			    frame.time - duration > 0.5f || frame.tangent != 1 || channel.keys.back().tangent != 1 ||
			    lower != 0 || upper != 1 || frame.value.components[0] != 0)
				return false;
		}
		// An idle handle may end with a linear marker on the final empty pair.
		// Its preceding stepped key still holds until that exact timestamp.
		const bool phoneme = profile == kFace && channel.type == kPhonemeTable;
		if (phoneme && (count != 1 || frame.tangent != 2 || frame.value.string.empty()))
			return false;
		const bool handle = profile == kSequence && frame.tangent == 2 && (channel.type == kAnimOrChore ||
		                     (channel.type == kMeshHandle && count == 1 && !frame.value.string.empty()) ||
		                     (channel.type == kPhonemeTable && count == 1 && !frame.value.string.empty()));
		if (discrete && !phoneme && !handle && frame.tangent != 1 &&
		    !(profile == kCombineIdle && key == kIdle && frame.tangent == 2 && i && i + 1 == count &&
		      frame.value.string.empty() && !channel.keys.back().value.string.empty()))
			return false;
		if ((key == kActiveCamera || channel.flags == kTextureName || (profile == kDialog && channel.flags == 0x05001020)) &&
		    frame.value.string.empty())
			return false;
		if (channel.type == kFloat) {
			// The Time bounds may use source seconds, but the keys are always normalized.
			const float v = frame.value.components[0];
			if (v < lower || v > (key == kTime ? 1 : upper) || (key == kAlpha && (v < 0 || v > 1)) ||
			    (key == kFov && (v <= 0 || v >= 180)))
				return false;
		}
		channel.keys.push_back(Common::move(frame));
	}
	return !curvedTime || boundedTimeCurve(channel.keys);
}

bool classify(CinematicResource &resource, Profile profile) {
	const Common::String &ref = resource.reference;
	const uint32 flags = resource.flags;
	if (ref.empty()) {
		if (flags == 8 || flags == 16 || (!flags && profile == kFloatTrack))
			return resource.priority == 100000 && resource.duration > 0;
		if (flags && !((profile == kEnsemble || profile == kSequence) && flags == 2))
			return false;
		resource.type = CinematicResource::kProcedural;
	} else {
		if (!ref.equalsIgnoreCase(resource.name))
			return false;
		if (filename(ref, ".anm"))
			resource.type = CinematicResource::kAnimation;
		else if (filename(ref, ".chore"))
			resource.type = CinematicResource::kChore;
		else if (filename(ref, ".wav") || (sceneSequence(profile) && filename(ref, ".mid")))
			resource.type = CinematicResource::kSound;
		else if (filename(ref, ".langres"))
			resource.type = CinematicResource::kLanguage;
		else if (filename(ref, ".d3dtx"))
			resource.type = CinematicResource::kTexture;
		else
			return false;
		if (flags && resource.type == CinematicResource::kLanguage) {
			const bool speech = profile == kActor || sceneSequence(profile);
			if (flags != 0x100 && flags != 0x200 && !(speech && !(flags & ~0x700U)) &&
			    !(profile == kActor && (flags == 0x202 || flags == 0x302)))
				return false;
		} else if (flags && resource.type == CinematicResource::kAnimation) {
			const bool loop = profile == kEnsemble || profile == kActor || profile == kSequence || profile == kActorBlocking;
			if (!(loop && flags == 1) && !(profile == kSequence && flags == 2))
				return false;
		} else if (flags && !(resource.type == CinematicResource::kSound && flags == 4) &&
		           !(resource.type == CinematicResource::kChore && profile == kActor && flags == 1)) {
			return false;
		}
	}
	return resource.type == CinematicResource::kTexture ? resource.duration == -1 : resource.duration > 0;
}

bool property(const CinematicChannel &ch, Profile profile) {
	if (profile == kSequence && ch.flags == 0x05000021 && ch.type == kString && ch.property == kActiveCamera)
		return true;
	if (profile == kLightTexture && ch.flags == 0x05000021)
		return ch.property == kLightIntensity && ch.type == kFloat;
	if (profile == kEnsemble && ch.property != kVisible && ch.property != kAlpha && ch.property != kGlobalScale &&
	    ch.property != kLightIntensity && ch.property != kIdle && ch.property != kAxisScale && ch.property != 0x5838ddbed0b5f83dULL)
		return false;
	if (ch.flags == 0x05001020)
		return sceneSequence(profile) && ch.type == kString &&
		       (ch.property == 0x3a19c2cc84e6a163ULL || ch.property == 0x16637976bee9313dULL);
	if (ch.flags == 0x03000000 || (profile == kSequence && (ch.flags == 0x03000001 || ch.flags == 0x05000021)))
		return (profile == kSequence || profile == kDialog) && ch.type == kLip && ch.property == 0x5838ddbed0b5f83dULL;
	if (ch.flags != 0x05000020)
		return false;
	switch (ch.property) {
	case CinematicChannel::kLayer: // Render layer
	case 0x81d6b04c23c84729ULL: // Text layer
		return profile == kSequence && ch.type == kInt;
	case CinematicChannel::kMesh:
		return profile == kSequence && ch.type == kMeshHandle;
	case CinematicChannel::kSoundPlay:
		return profile == kSequence && ch.type == kSoundHandle;
	case CinematicChannel::kScriptCommand:
	case kTextDialogKey:
	case 0x389ac21f59000742ULL: // Sound - Last Music
	case kActiveCamera:
		return sceneSequence(profile) && ch.type == kString;
	case kAxisScale:
		return ch.type == kCompressedVector || ch.type == kSingleVector;
	case 0x7e6967217385a1e5ULL: // Extents Max
	case 0xa76c6eb8852c87f7ULL: // Extents Min
	case kTextScale:
		return (profile == kPackedScale || profile == kSequence) && (ch.type == kCompressedVector || ch.type == kSingleVector);
	case 0xaaf81c1ed1c9164dULL: // NavCam - Target Offset
		return profile == kPackedScale && ch.type == kSingleVector;
	case 0x69a6ca56926b0cd2ULL: // NavCam - Animation
		return profile == kSequence && ch.type == kAnimOrChore;
	case 0x68873bf33ab16e86ULL: // Text Shadow Color
		return profile == kSequence && ch.type == kColor;
	case 0x074371d413e23c00ULL: // Text Scale
	case 0x29fa1393518a9534ULL: // Text Kerning
	case 0xb7ee0d52483954bbULL: // Text Leading
	case 0xba330f8858b43dcaULL: // Text Shadow Height
	case 0xe41fc30dd3a33f09ULL: // Scene - Ambient Scale
		return profile == kSequence && ch.type == kFloat;
	case 0xfb78b46f00c839a9ULL: // Render Cull
		return profile == kSequence && ch.type == kBool;
	case kTextColor:
		return (profile == kSequence || profile == kColorPose) && ch.type == kColor;
	case kBackgroundColor:
		return (profile == kInventoryOpen || profile == kInventoryClose || profile == kOverlay || profile == kSequence) &&
		       ch.type == kColor;
	case kLightColor:
		return (sceneSequence(profile) || profile == kExamine || profile == kLightTexture || lightState(profile)) && ch.type == kColor;
	case 0x1641e320e6ab658dULL:
		return ch.type == kPhonemeTable;
	case 0x5838ddbed0b5f83dULL:
		return ch.type == kLip;
	case 0x897169e25d17f0a4ULL:
		return profile == kSequence && ch.type == kLip;
	case kIdle:
		return ch.type == kAnimOrChore;
	case CinematicChannel::kIdleFace:
		return profile == kSequence && ch.type == kAnimOrChore;
	case 0xd55f4f3330ea8c1dULL:
	case 0x5204a0ae17d2876dULL:
		return sceneSequence(profile) && ch.type == kAnimOrChore;
	case kVisible:
		return ch.type == kBool;
	case 0xc29a3430ddc312eaULL: // Trigger Enabled
		return (profile == kSequence || profile == kInterface) && ch.type == kBool;
	case 0x601f1c4ecd1f4e76ULL: // Face Camera
	case 0xb73ef7736e25863aULL:
		return profile == kSequence && ch.type == kBool;
	case 0xcd4bc42ef3d8cdb0ULL:
	case 0x03a705213e7cb2a7ULL:
	case 0xe07b59c8b090c25bULL:
	case 0xfcae9d4e1d07cb9cULL:
	case 0x9276c75f105e11fcULL:
		return !inventory(profile) && ch.type == kBool;
	case kAlpha:
	case kGlobalScale:
	case kLightIntensity:
		return ch.type == kFloat;
	case 0x02a28b3d2159a956ULL:
	case 0x0f8923e21b35c9c5ULL:
		return profile == kSequence && ch.type == kFloat;
	case kFov:
	case 0x68af6db96e0722fbULL:
	case 0xa78605bf8a5bb6d9ULL:
	case 0x6f816a37d1b2736eULL:
	case 0xb616d291fd67899cULL:
	case 0x07a3cf79cb7694b3ULL:
	case 0x0a4fdb1eac5c5993ULL:
		return !inventory(profile) && ch.type == kFloat;
	default:
		return false;
	}
}

bool validChannel(const CinematicResource &r, CinematicChannel &ch, uint count, Profile profile) {
	const uint index = r.channels.size();
	if (r.type == CinematicResource::kInline) {
		if (!r.flags)
			return profile == kFloatTrack && count == 1 && ch.property == kGlobalScale && property(ch, profile);
		if (profile == kVisibility || profile == kEyeTexture || (profile == kAttachedEffect && r.flags == 8))
			return count == 1 && ch.property == kVisible && property(ch, profile);
		if (profile == kPackedScale) {
			static const uint64 components[] = {kTextScale, 0x7e6967217385a1e5ULL, 0xa76c6eb8852c87f7ULL};
			return r.flags == 8 && (count == 1 || (count == 3 && ch.property == components[index])) && property(ch, profile);
		}
		if (profile == kColorPose && ch.property == kTextColor)
			return count == 1 && r.flags == 8 && property(ch, profile);
		if (lightState(profile) && r.flags == 8)
			return count <= 2 && ch.property == (index + 1 == count ? kLightIntensity : kLightColor) && property(ch, profile);
		if (profile == kStormOff)
			return r.flags == 8 && count == 1 && (ch.property == kLightIntensity || ch.property == kVisible) && property(ch, profile);
		if (profile == kStorm && r.flags == 8)
			return count == 2 && ch.property == (index ? kVisible : kAxisScale) && property(ch, profile);
		if (profile == kFace && r.flags == 8)
			return count == 1 && ch.type == kPhonemeTable && property(ch, profile);
		if (profile == kLightTexture && r.flags == 8)
			return count == 2 && ch.property == (index ? kLightIntensity : kLightColor) && property(ch, profile);
		if (profile == kTextureTransform)
			return count == 1 && ch.property == kAlpha && property(ch, profile);
		if (profile == kOverlay)
			return count == 2 && ch.property == (index ? kBackgroundColor : kVisible) && property(ch, profile);
		if (profile == kDialog && count > 1 && (ch.type == kLip || ch.flags == 0x05001020)) {
			static const uint64 properties[] = {0x5838ddbed0b5f83dULL, 0x3a19c2cc84e6a163ULL, 0x16637976bee9313dULL};
			// A speaking character includes lip defaults. A listener can
			// have only the two expression tracks.
			return r.flags == 8 && (count == 2 || count == 3) &&
			       ch.property == properties[index + (3 - count)] && property(ch, profile);
		}
		if (r.flags == 8) {
			if (profile == kActorBlocking)
				return count == 1 && ch.property == kFov && property(ch, profile);
			// Inline speech can have both an empty default and a keyed
			// override. readKeys accepts only one populated phoneme track.
			for (const CinematicChannel &other : r.channels)
				if (other.property == ch.property && !(ch.type == kLip && other.type == kLip && ch.flags != other.flags))
					return false;
			return property(ch, profile);
		}
		if (count != (profile == kLightHold ? 1U : 3U) && !((profile == kSequence || profile == kActor || profile == kDialog) && count == 1))
			return false;
		if (!index)
			return ch.type == kFloat && ch.property == kContribution && ch.flags == 0x02000000;
		if (ch.property != kTransform || (ch.flags != 0x04000100 && !(profile == kSequence && ch.flags == 0x04000101)) ||
		    (index == 2 && ch.flags != r.channels[1].flags) || ch.type != (index == 1 ? kQuaternion : kVector))
			return false;
		// The two tracks refer to the same transform. Expose the corresponding scene keys.
		ch.property = index == 1 ? kRotation : kPosition;
		return true;
	}
	if (r.type == CinematicResource::kTexture) {
		if (count != 7 || ch.property != symbol(r.reference))
			return false;
		if (!index)
			return ch.type == kBool && ch.flags == kTextureBool;
		if (index == 6)
			return ch.type == kString && ch.flags == kTextureName;
		return ch.type == kFloat && ch.flags == (0x10U + index) << 24;
	}
	if (r.type == CinematicResource::kProcedural)
		return count == 1 && ch.type == kFloat && ch.property == kContribution && ch.flags == 0x02000000;
	static const uint64 keys[] = {kTime, kContribution, kPan, kPitch};
	static const uint32 flags[] = {0x01000000, 0x02000000, 0x21000000, 0x22000000};
	return count == (r.type == CinematicResource::kSound ? 4U : 2U) && ch.type == kFloat &&
	       ch.property == keys[index] && ch.flags == flags[index];
}

bool overlayKeys(const CinematicResource &r, float duration) {
	if (r.channels.size() != 2)
		return false;
	const auto &visible = r.channels[0].keys, &color = r.channels[1].keys;
	const bool fadeIn = visible.size() == 2;
	if ((!fadeIn && visible.size() != 1) || color.size() != 2 || visible[0].time != 0 || !visible[0].value.boolean ||
	    (fadeIn && (visible[1].time != duration || visible[1].value.boolean)))
		return false;
	for (uint i = 0; i < 2; ++i) {
		const float *v = color[i].value.components;
		if (color[i].time != (i ? duration : 0) || color[i].tangent != 4 || v[0] || v[1] || v[2] ||
		    v[3] != (fadeIn ? 1 - i : i))
			return false;
	}
	return true;
}

bool atlasKeys(const Common::Array<CinematicChannel> &channels, Profile profile) {
	if (channels.size() != 7)
		return false;
	const auto &visible = channels[0].keys;
	if (profile == kAtlas) {
		if (visible.size() != 3 || visible[0].value.boolean || !visible[1].value.boolean || visible[2].value.boolean)
			return false;
	} else if (!visible.empty()) {
		return false;
	}
	// U advances through every column of each row. V advances once per row.
	const uint side = profile == kAtlas ? 2 : 5;
	for (uint i = 1; i < channels.size(); ++i) {
		const auto &keys = channels[i].keys;
		if (keys.size() != (i == 1 ? side * side : i == 2 ? side : 0))
			return false;
		for (uint j = 0; j < keys.size(); ++j)
			if (keys[j].tangent != 1 || fabs(keys[j].value.components[0] - float(j % side) / side) > 0.000001f)
				return false;
	}
	return true;
}

bool readChannels(Cursor &c, CinematicResource &r, const Common::String &member, float duration,
                  uint32 &blocks, const Layout &layout, AttachedRange &range) {
	uint32 total, groups;
	if (!c.read(total) || total > kMaxChannels || !c.read(groups) || groups > total ||
	    (!total && (inventory(layout.profile) || layout.profile == kEnsemble || r.type != CinematicResource::kInline || r.flags != 8)))
		return false;
	for (uint i = 0; i < groups; ++i) {
		uint64 type;
		uint32 count;
		if (!c.hash(type) || !layout.declares(type) || !c.read(count) || !count || count > total - r.channels.size())
			return false;
		for (const CinematicChannel &other : r.channels)
			if (other.type == type)
				return false;
		for (uint j = 0; j < count; ++j) {
			CinematicChannel ch;
			ch.type = type;
			if (!c.hash(ch.property) || !c.read(ch.flags) || !validChannel(r, ch, total, layout.profile) ||
			    !readKeys(c, ch, member, duration, r, layout, range))
				return false;
			r.channels.push_back(Common::move(ch));
		}
	}
	if (r.channels.size() != total || !c.read(blocks) || blocks > kMaxIntervals || !c.done())
		return false;
	if (r.type == CinematicResource::kInline) {
		if (layout.profile == kAtlas || layout.profile == kLookAt)
			return !blocks && !total;
		if (layout.profile == kVisibility)
			return !blocks && total == 1 && !r.channels[0].keys.empty();
		if (layout.profile == kEyeTexture || (layout.profile == kAttachedEffect && r.flags == 8))
			return !blocks && total == 1 && r.channels[0].keys.size() == 1 &&
			       (layout.profile == kEyeTexture || r.channels[0].keys[0].value.boolean);
		if (layout.profile == kPackedScale)
			return !blocks && (total == 1 || total == 3);
		if (layout.profile == kColorPose && total == 1 && r.channels.front().property == kTextColor)
			return !blocks && !r.channels.front().keys.empty();
		if ((lightState(layout.profile) || layout.profile == kStorm) && r.flags == 8)
			return !blocks && total && r.channels.back().keys.size() == 1;
		if (layout.profile == kLightHold)
			return !blocks && total == 1;
		if (layout.profile == kStormOff) {
			if (blocks || total != 1 || r.channels[0].keys.size() != 1)
				return false;
			const MenuValue &v = r.channels[0].keys[0].value;
			return v.type == MenuValue::kBool ? !v.boolean : v.components[0] == 0;
		}
		if (layout.profile == kFace && r.flags == 8)
			return !blocks && total == 1 && r.channels[0].keys.size() == 1;
		if (layout.profile == kLightTexture && r.flags == 8)
			return !blocks && total == 2 && (r.channels[1].flags != 0x05000021 || r.channels[1].keys.size() == 1);
		if (!r.flags)
			return !blocks && total == 1 && !r.channels[0].keys.empty();
		if (layout.profile == kOverlay)
			return !blocks && overlayKeys(r, duration);
		if (layout.profile == kDialog && total > 1 && r.channels.front().type == kLip &&
		    (total != 3 || r.channels[1].keys.size() != 1))
			return false;
		if (r.flags == 16 && total == 1 && (layout.profile == kSequence || layout.profile == kActor || layout.profile == kDialog))
			return !blocks && !r.channels[0].keys.empty();
		if (r.flags == 16) {
			const auto &rot = r.channels[1].keys, &pos = r.channels[2].keys;
			if (r.channels[0].keys.empty() || pos.empty() || rot.size() != pos.size())
				return false;
			for (uint i = 0; i < pos.size(); ++i)
				if (rot[i].time != pos[i].time)
					return false;
		}
		return !blocks;
	}
	if (r.type == CinematicResource::kTexture) {
		if (blocks)
			return false;
		if (atlas(layout.profile))
			return atlasKeys(r.channels, layout.profile);
		if (layout.profile == kTextureTransform || layout.profile == kLightTexture) {
			const auto &channels = r.channels;
			if (total != 7 || !channels[0].keys.empty() || !channels[6].keys.empty())
				return false;
			const bool u = !channels[1].keys.empty(), scaleU = !channels[3].keys.empty(), scaleV = !channels[4].keys.empty();
			if (channels[2].keys.empty())
				return layout.profile == kTextureTransform && u && !scaleU && !scaleV && channels[5].keys.empty();
			if (layout.profile == kLightTexture)
				return !scaleU && !scaleV && channels[5].keys.empty();
			if (!channels[5].keys.empty())
				return u && (scaleV || (!scaleU && channels[5].keys.size() == 1));
			return (!scaleV || scaleU) && (!scaleU || u);
		}
		if (layout.profile == kSequence && total == 7 &&
		    (!r.channels[1].keys.empty() || !r.channels[2].keys.empty() || !r.channels[5].keys.empty()))
			return r.channels[0].keys.empty() || r.channels[6].keys.empty();
		// Other profiles have a single keyed control for each texture symbol.
		uint32 keyed = 0;
		for (const CinematicChannel &channel : r.channels) {
			if (channel.keys.empty())
				continue;
			if (keyed)
				return false;
			keyed = channel.flags;
		}
		if (layout.profile == kAttachedEffect) {
			const auto &keys = r.channels[1].keys;
			return keyed == kTextureOffsetU && keys.size() == 2 && keys[0].time == 0 && keys[1].time == duration &&
			       keys[0].tangent == 2 && keys[1].tangent == 2;
		}
		if (layout.profile == kInventoryOpen)
			return keyed == kTextureOffsetU;
		if (layout.profile == kEyeTexture)
			return keyed == kTextureName && r.channels[6].keys.size() == 1;
		return keyed == kTextureName || (layout.profile != kContainer && keyed == kTextureBool);
	}
	if (r.type == CinematicResource::kProcedural)
		return blocks ? !r.channels[0].keys.empty() : layout.profile == kSequence && r.channels[0].keys.size() <= 1;
	// An animation can retain its interval without either control.
	// The enabled flag follows the interval in the resource record.
	if (layout.profile == kSequence && r.type == CinematicResource::kAnimation && blocks == 1 &&
	    r.channels[0].keys.empty() && r.channels[1].keys.empty())
		return true;
	return bool(blocks) == !r.channels[0].keys.empty() && bool(blocks) == !r.channels[1].keys.empty();
}

// Trimming a nested timeline can leave a half-frame reset after the
// cut. It has no playable duration. Only discard it if the time curve
// holds the cut pose and the contribution stays zero across the reset.
bool silentReset(const CinematicResource &r, const CinematicInterval &span, uint next) {
	if (r.type != CinematicResource::kChore || r.intervals.empty() || span.end != r.intervals.back().end ||
	    fabsf(span.start - span.end - 1.f / 60) > .000002f || !next || r.channels.size() != 2)
		return false;
	const auto &time = r.channels[0].keys, &gain = r.channels[1].keys;
	if (next + 2 != time.size() || time[next - 1].time != span.end || time[next].time != span.end ||
	    time.back().time != span.start || time[next - 1].value.components[0] != time[next].value.components[0] ||
	    time[next].value.components[0] != time.back().value.components[0])
		return false;
	bool cut = false, reset = false;
	for (const auto &key : gain) {
		if (key.time < span.end)
			continue;
		if (key.value.components[0] != 0)
			return false;
		cut |= key.time == span.end;
		reset |= key.time == span.start;
	}
	return cut && reset;
}

bool readIntervals(Cursor &c, CinematicResource &r, uint32 count, Profile profile) {
	uint next = 0;
	for (uint i = 0; i < count; ++i) {
		CinematicInterval interval;
		if (!c.scalar(interval.start, kMaxTime) || interval.start < (profile == kSequence ? -kMaxTrim : -1) ||
		    !c.scalar(interval.end, kMaxTime) ||
		    (i && interval.start < r.intervals.back().end) ||
		    !c.tags("0") || !c.scalar(interval.offset) || interval.offset != 1)
			return false;
		if (interval.end <= interval.start)
			return profile == kSequence && i + 1 == count && silentReset(r, interval, next);
		if (r.type != CinematicResource::kProcedural && !r.channels[0].keys.empty()) {
			const auto &keys = r.channels[0].keys;
			const bool stormClip = profile == kStorm && r.type == CinematicResource::kChore;
			// A strike can have an unused reset pair in an inactive gap.
			if (stormClip && i && next < keys.size() && keys[next].time < interval.start) {
				if (next + 1 >= keys.size() || keys[next].tangent != 2 || keys[next].value.components[0] != 0 ||
				    keys[next + 1].time >= interval.start || keys[next + 1].tangent != 1 || keys[next + 1].value.components[0] != 1)
					return false;
				next += 2;
			}
			const bool animated = r.type == CinematicResource::kAnimation || r.type == CinematicResource::kChore;
			const bool edited = (profile == kSequence && animated) ||
			                    ((profile == kActor || profile == kDialog) && r.type == CinematicResource::kChore);
			if (i && (edited || profile == kActorBlocking || (profile == kSequence && r.type == CinematicResource::kSound))) {
				// Sequence editors retain the source curve inside inactive
				// gaps. Simple blocking and sound clips only store resets.
				float last = 2;
				while (next < keys.size() && keys[next].time < interval.start) {
					if (profile == kSequence && interval.start - keys[next].time <= .000002f)
						break;
					if (edited) {
						++next;
						continue;
					}
					const float value = keys[next].value.components[0];
					if (keys[next].tangent != 2 || (value != 0 && value != 1) || value > last ||
					    (value == last && !(profile == kSequence && value == 0)))
						return false;
					last = value;
					++next;
				}
			}
			const uint first = next;
			// Scene edits can trim a running clip while retaining its original
			// negative-time keys. A delayed first key holds its initial pose.
			const bool trimmed = profile == kSequence && !i;
			const bool nested = (profile == kActor || profile == kActorBlocking || profile == kSequence) && r.type == CinematicResource::kChore;
			const bool delayed = nested || (profile == kSequence && r.type == CinematicResource::kAnimation) ||
			                     (sceneSequence(profile) && r.type == CinematicResource::kSound);
			// Dialogue edits round the controller keys and the interval
			// boundaries independently. Only extend the last interval.
			const bool rounded = (sceneSequence(profile) && (r.type == CinematicResource::kLanguage || animated)) ||
			                     (profile == kActor && r.type == CinematicResource::kAnimation && r.priority > 1);
			const bool leadIn = ((profile == kEnsemble || profile == kFace) && r.type == CinematicResource::kAnimation) || delayed || rounded;
			const float end = (profile == kFace || rounded) && i + 1 == count ? interval.end + 0.000002f : interval.end;
			while (next < keys.size() && keys[next].time <= end) {
				// A reset coincident with the end belongs to the next clip.
				if (profile == kSequence && i + 1 < count && next > first &&
				    keys[next - 1].time == interval.end && keys[next].time == interval.end)
					break;
				if (keys[next].time < interval.start && !(trimmed && keys[next].time < 0) &&
				    (!leadIn || next != first || interval.start - keys[next].time > 0.000002f))
					return false;
				if (next > first && keys[next - 1].tangent == 1 && keys[next - 1].value.components[0] == 1 &&
				    keys[next].value.components[0] == 0)
					interval.looping = true;
				++next;
			}
			// A looping clip can serialize its final reset just beyond the
			// end of the last interval. It never starts a new active clip.
			if (i + 1 == count && next > first && next + 1 == keys.size() &&
			    r.type == CinematicResource::kAnimation && r.flags == 1 &&
			    keys[next - 1].time == interval.end && keys[next - 1].value.components[0] == 1 &&
			    keys[next].time - interval.end <= .001f && keys[next].tangent == 2 && keys[next].value.components[0] == 0)
				++next;
			// The light overlay holds a single Time value while its contribution varies.
			const bool held = count == 1 && keys.size() == 1 && keys[0].tangent == 2 &&
			                  ((stormClip && r.priority == 2 && keys[0].time < interval.end) ||
			                   (r.type == CinematicResource::kAnimation && (profile == kActor || profile == kActorBlocking)));
			// A single constant animation value can be shared by disjoint active spans.
			const bool shared = profile == kSequence && r.type == CinematicResource::kAnimation && keys.size() == 1 && i && first == 1;
			if (first == next && !shared)
				return false;
			if ((!held && !delayed && keys[first].time > interval.start &&
			    (!leadIn || keys[first].time - interval.start > 0.000002f)) || (i + 1 == count && next != keys.size() &&
			    (!(delayed || (r.type == CinematicResource::kAnimation && (profile == kActor || profile == kActorBlocking))) ||
			     keys.back().time > interval.end + kMaxTrim)))
				return false;
			if (stormClip && count > 1 && (next - first != 2 || keys[first].tangent != 2 || keys[next - 1].time != interval.end ||
			    keys[first].value.components[0] != 0 || keys[next - 1].value.components[0] != 1))
				return false;
			// A remapped clip can reach its final pose early and hold it.
			// A simple reset pair must still span the whole block.
			if (profile == kActorBlocking && !nested && interval.end - keys[next - 1].time > 0.000002f &&
			    (next - first <= 2 || keys[next - 1].value.components[0] != 1))
				return false;
		}
		r.intervals.push_back(interval);
	}
	return true;
}

// The optional nested set contains only property metadata. Validate its two measured
// groups and unique symbols without treating editor metadata as actor controls.
bool lookAtMetadata(Cursor &c, bool required = false) {
	uint32 size;
	if (!c.word(1) || !c.word(0, 2) || !c.read(size))
		return false;
	if (size == 8)
		return !required && c.word(0);
	if (size != 716 || !c.word(2))
		return false;
	uint64 keys[60];
	for (uint i = 0; i < ARRAYSIZE(keys); ++i) {
		if (!i && (!c.symbol(0xcd9c6e605f5af4b4ULL) || !c.word(12)))
			return false;
		if (i == 12 && (!c.symbol(0x9004c5587575d6c0ULL) || !c.word(48)))
			return false;
		if (!c.hash(keys[i]) || !keys[i])
			return false;
		for (uint j = 0; j < i; ++j)
			if (keys[j] == keys[i])
				return false;
		if (i < 12 ? (!c.word(9) || !c.tags("cascading")) : !c.tags("1"))
			return false;
	}
	return true;
}

bool readLookAt(Cursor &c, CinematicResource &r, Profile profile, bool metadata, bool idleLook) {
	Cursor hint = c;
	uint32 entries, names;
	uint64 field;
	if (profile == kActor && hint.read(entries) && entries && hint.hash(field) && hint.read(names) && (entries > 1 || names > 1))
		profile = kSequence;
	if (profile == kActor || (idleLook && profile != kSequence)) {
		uint32 count;
		if (!c.read(count))
			return false;

		if (!count && (profile == kFace || (profile == kActor && !idleLook && r.priority == 50)))
			return lookAtMetadata(c, true) && c.done();
		return count == 1 && c.symbol(0xcd9c6e605f5af4b4ULL) && c.word(1) && c.symbol(0x3d3dfe9d72e94239ULL) &&
		       c.name(r.lookAtSourceJoint) && lookAtMetadata(c, idleLook) && c.done();
	}
	uint32 groups, strings;
	uint64 first;
	// Some face tracks omit the eye-enable group and carry only
	// source, target and angular limits.
	const bool sequence = profile == kSequence || profile == kFace;
	const bool actorOnly = profile == kEnsemble && metadata;
	const bool eyePair = profile == kLookAt && r.priority == 50;
	const uint base = actorOnly ? 1 : eyePair ? 3 : 2;
	if (!c.read(groups))
		return false;
	if (sequence && metadata && !groups)
		return lookAtMetadata(c) && c.done();
	if (groups < (sequence ? 1u : base) || groups > (sequence ? 4u : base + 1) ||
	    !c.symbol(0xcd9c6e605f5af4b4ULL) || !c.read(strings) || !c.hash(first))
		return false;
	if (sequence ? (!strings || strings > 3) :
	    profile == kLookAt ? (strings != 2 && strings != 3) : strings != (actorOnly ? 1U : 3U))
		return false;
	if (eyePair && (strings != 2 || first != 0x3d3dfe9d72e94239ULL))
		return false;
	if (first == 0x3d3dfe9d72e94239ULL) {
		if (strings == 1 && sequence && groups == 1 && metadata)
			return c.name(r.lookAtSourceJoint) && lookAtMetadata(c) && c.done();
		if (strings < 2 || !c.name(r.lookAtSourceJoint) || !c.hash(first))
			return false;
		--strings;
	}
	if (first != 0x2d756e9fdb0d3513ULL || !c.name(r.lookAt, (profile == kLookAt && !eyePair) || (sequence && metadata && groups == 1)) || strings > 2)
		return false;
	r.hasLookAtTargetJoint = strings == 2;
	if (r.hasLookAtTargetJoint && (!c.symbol(0x31f4c373fd380039ULL) || !c.name(r.lookAtTargetJoint, true)))
		return false;
	if (eyePair && (!c.symbol(0x9004c5587575d6c0ULL) || !c.word(1) || !c.symbol(0xa78b70f0da57ede0ULL) || !c.tags("1")))
		return false;
	// A sequence can also carry the eye flag independently of the offset
	// and angular limits. The remaining groups still follow in that order.
	Cursor probe = c;
	if (sequence && groups > 1 && probe.symbol(0x9004c5587575d6c0ULL)) {
		c = probe;
		if (!c.word(1) || !c.symbol(0xa78b70f0da57ede0ULL))
			return false;
		const byte *value = c.take(1);
		if (!value || (*value != '0' && *value != '1'))
			return false;
		--groups;
	}
	Cursor peek = c;
	const bool offset = sequence ? groups > 1 && peek.symbol(0x394c43af4ff52c94ULL) :
	                    profile == kEnsemble ? !metadata : groups > base;
	if (offset && (!c.symbol(0x394c43af4ff52c94ULL) || !c.word(1) || !c.symbol(0xacf23f708ee8ff37ULL) ||
	    !c.scalar(r.lookAtOffset.x) || !c.scalar(r.lookAtOffset.y) || !c.scalar(r.lookAtOffset.z)))
		return false;
	if (groups > 1U + uint(offset)) {
		if ((sequence && groups != 2U + uint(offset)) || !c.symbol(0xb5d28db9aa796f18ULL) || !c.word(1) || !c.symbol(0xf23bc06f7799b3e8ULL) || !c.word(1))
			return false;
		r.lookAtParameters.resize(6);
		for (uint i = 0; i < r.lookAtParameters.size(); ++i) {
			float &value = r.lookAtParameters[i];
			if (!c.scalar(value, i == 2 ? 90000.f : 360.f))
				return false;
			// An unbounded upper elevation can exceed a full turn. No
			// physical aim can exceed 90 degrees above the horizon.
			if (i == 2 && value > 90)
				value = 90;
		}
	}
	return (!metadata || lookAtMetadata(c)) && c.done();
}

bool readProperties(Cursor &c, CinematicResource &r, bool nested, Profile profile, bool idleLook) {
	uint32 flags, size;
	if (!c.word(1) || !c.read(flags) || (flags != 4 && flags != 1028))
		return false;
	// An external clip can carry a serialized, empty property set. Its
	// contents and byte count are the same for all these resource types.
	const bool actor = profile == kActor || profile == kFace || profile == kDialog || profile == kSequence;
	const bool motion = r.type == CinematicResource::kAnimation || r.type == CinematicResource::kChore;
	const bool media = r.type == CinematicResource::kSound || r.type == CinematicResource::kTexture;
	if (nested || (flags == 1028 && ((actor && motion) || (profile == kSequence && media))))
		return flags == 1028 && c.word(0) && c.word(28) && c.word(0) &&
		       c.word(1) && c.word(0, 2) && c.word(8) && c.word(0);
	if (r.type == CinematicResource::kProcedural) {
		if (((profile == kLookAt || (profile == kFace && idleLook)) && flags != 1028) ||
		    !c.word(1) || !c.name(r.module) || !filename(r.module, ".prop"))
			return false;
	} else if (flags != 4 || !c.word(0)) {
		return false;
	}
	const bool localAim = (profile == kActor || profile == kSequence || profile == kActorBlocking || profile == kFace) && r.type == CinematicResource::kProcedural;
	if (flags == 4 && !localAim && !(profile == kEnsemble && r.type == CinematicResource::kProcedural))
		return c.word(8) && c.word(0);
	if (!c.read(size) || size < 4)
		return false;
	const byte *p = c.take(size - 4);
	if (!p)
		return false;
	Cursor data(p, size - 4);
	// Inline eye controls may provide joint names, offsets and limits
	// without the inherited property metadata. Empty overrides are valid too.
	if (localAim && flags == 4 && size == 8)
		return data.word(0);
	if (profile == kActorBlocking)
		profile = kSequence;
	if (profile == kLookAt || profile == kEnsemble || profile == kFace || profile == kActor || profile == kSequence)
		return readLookAt(data, r, profile, flags == 1028, idleLook);
	uint32 groups;
	if (!data.read(groups) || (groups != 1 && groups != 2) ||
	    !data.symbol(0xcd9c6e605f5af4b4ULL) || !data.word(1) || !data.symbol(0x2d756e9fdb0d3513ULL) || !data.name(r.lookAt))
		return false;
	if (groups == 2 && (!data.symbol(0x394c43af4ff52c94ULL) || !data.word(1) || !data.symbol(0xacf23f708ee8ff37ULL) ||
	    !data.scalar(r.lookAtOffset.x) || !data.scalar(r.lookAtOffset.y) || !data.scalar(r.lookAtOffset.z)))
		return false;
	return data.word(1) && data.word(0, 2) && data.word(8) && data.word(0) && data.done();
}

bool audioIntervals(const CinematicResource &r, float duration, bool fade = false) {
	const auto &time = r.channels[0].keys, &gain = r.channels[1].keys;
	const uint count = r.intervals.size();
	if (!count || time.size() != 2 * count || (!fade && gain.size() != 4 * count))
		return false;
	uint next = 0;
	for (uint i = 0; i < count; ++i) {
		const CinematicInterval &span = r.intervals[i];
		if (span.start < -0.000002f || span.end > duration || time[2 * i].time != span.start || time[2 * i + 1].time != span.end ||
		    next == gain.size() || gain[next].time != span.start)
			return false;
		for (uint j = 0; j < 2; ++j) {
			const auto &key = time[2 * i + j];
			if (key.tangent != 2 || key.value.components[0] != j)
				return false;
		}
		// An effect can fade through several intermediate levels. Speech
		// and storm beds have two identical interior levels per span.
		const uint first = next;
		while (next < gain.size() && gain[next].time <= span.end)
			++next;
		if (next - first < 4 || (!fade && next - first != 4) || gain[next - 1].time != span.end)
			return false;
		const float level = r.type == CinematicResource::kSound ? gain[first + 1].value.components[0] : 1;
		for (uint j = first; j < next; ++j) {
			const bool edge = j == first || j + 1 == next;
			if (gain[j].tangent != 2 || ((edge || !fade) && gain[j].value.components[0] != (edge ? 0 : level)))
				return false;
		}
	}
	return next == gain.size();
}

struct LookAtGroup {
	Common::Array<uint64> sceneIds;
	uint64 ids[3] = {};
	uint count = 0;
	bool eyesOnly = false;
	bool animatedActor = false;

	// All three resources have distinct IDs. Both eye tracks reference the first eye's embedded record.
	bool add(uint64 id) {
		if (!id || count >= ARRAYSIZE(ids))
			return false;
		for (uint i = 0; i < count; ++i)
			if (ids[i] == id)
				return false;
		ids[count++] = id;
		return true;
	}
};

bool readResource(Cursor &c, CinematicResource &r, const Common::String &member, float duration, Layout &layout,
                  LookAtGroup &lookAt, AttachedRange &range) {
	uint64 id;
	uint32 size, blocks, weights, trailing, priority;
	Profile &profile = layout.profile;
	if (!c.word(1) || !c.name(r.name) || !c.scalar(r.duration, kMaxTime) ||
	    !c.read(priority))
		return false;
	r.priority = (int32)priority;
	if (!c.read(r.flags) || !c.word(0) ||
	    !c.name(r.reference, true) || !classify(r, profile) || !c.word(1) || !c.word(0) ||
	    !c.hash(id) || !c.word(0) || !c.read(size))
		return false;
	// Composite effects and actions can reuse the exact descriptors of
	// a texture atlas or paired eyes. Their inline controls distinguish them.
	if (r.type == CinematicResource::kInline && r.flags == 8 &&
	    ((profile == kAtlas && size > 12) || (profile == kLookAt && !lookAt.eyesOnly && lookAt.count == 1)))
		profile = kSequence;
	// Overrides above the normal tracks start at priority one million.
	// Bound their offsets so nested priority sums remain representable.
	if (priority > 100000 && !(profile == kSequence && r.type == CinematicResource::kAnimation &&
	                           (priority == 0xffffffffU || priority <= 1000000 + kMaxResources)))
		return false;
	if (profile == kStorm || profile == kStormOff) {
		if (r.type == CinematicResource::kChore) {
			if (r.priority != 1 && !(profile == kStorm && r.priority == 2))
				return false;
		} else if (r.type != CinematicResource::kInline && !(profile == kStorm && r.type == CinematicResource::kSound && !r.flags)) {
			return false;
		}
	} else if (profile == kAttachedEffect) {
		if (r.type != CinematicResource::kInline &&
		    ((r.type != CinematicResource::kTexture && r.type != CinematicResource::kAnimation) || r.priority != 1))
			return false;
	} else if (atlas(profile)) {
		if (r.type == CinematicResource::kTexture || (profile == kAtlasSound && r.type == CinematicResource::kSound)) {
			if (r.flags || r.priority != 1)
				return false;
		} else if (profile != kAtlas || r.type != CinematicResource::kInline || r.flags != 8) {
			return false;
		}
	} else if (profile == kEnsemble) {
		if (r.type == CinematicResource::kLanguage || r.type == CinematicResource::kTexture ||
		    (r.type == CinematicResource::kSound && (r.flags || r.priority != 1)))
			return false;
	} else if (profile == kActorBlocking) {
		if (r.type != CinematicResource::kAnimation && r.type != CinematicResource::kChore && r.type != CinematicResource::kProcedural &&
		    !(r.type == CinematicResource::kInline && (r.flags == 16 || r.flags == 8)))
			return false;
	} else if (profile == kFace) {
		if (r.type != CinematicResource::kAnimation && r.type != CinematicResource::kInline && r.type != CinematicResource::kProcedural)
			return false;
	} else if (profile == kOverlay || profile == kTextureTransform || profile == kVisibility ||
	           profile == kEyeTexture || profile == kLightTexture) {
		if (r.type == CinematicResource::kInline) {
			if (r.flags != 8 && profile != kLightTexture)
				return false;
		} else if (profile == kVisibility || profile == kOverlay || r.type != CinematicResource::kTexture || r.flags || r.priority != 1) {
			return false;
		}
	} else if (profile == kLookAt) {
		if (!lookAt.count)
			lookAt.eyesOnly = r.priority == 50;
		if (lookAt.eyesOnly && lookAt.count == 2) {
			if (r.type != CinematicResource::kInline || r.flags != 8)
				return false;
		} else if (r.type != CinematicResource::kProcedural || r.priority != (lookAt.eyesOnly ? 50U : 1U) ||
		           r.duration != 1 || !lookAt.add(id)) {
			return false;
		}
	} else if (profile == kActor) {
		if (r.type != CinematicResource::kLanguage && r.type != CinematicResource::kAnimation &&
		    r.type != CinematicResource::kChore && r.type != CinematicResource::kProcedural && r.type != CinematicResource::kSound &&
		    !(r.type == CinematicResource::kInline && (r.flags == 16 || r.flags == 8)))
			return false;
	} else if (!sceneSequence(profile) && r.type != CinematicResource::kInline) {
		const bool sound = r.type == CinematicResource::kSound && inventory(profile) && profile != kInventoryClose;
		const bool texture = r.type == CinematicResource::kTexture &&
		                     (profile == kInventoryOpen || profile == kExamine || profile == kContainer);
		if ((!sound && !texture) || r.flags || r.priority != 1)
			return false;
	}
	const byte *p = c.take(size);
	if (!p)
		return false;
	Cursor data(p, size);
	if (!readChannels(data, r, member, duration, blocks, layout, range) || !readIntervals(c, r, blocks, profile))
		return false;
	if (((!sceneSequence(profile) && r.type == CinematicResource::kLanguage) || (profile == kStorm && r.type == CinematicResource::kSound)) &&
	    (r.priority != 1 || !audioIntervals(r, duration)))
		return false;
	if ((profile == kStorm || profile == kStormOff || profile == kAttachedEffect) &&
	    (r.type == CinematicResource::kAnimation || r.type == CinematicResource::kChore) &&
	    (!blocks || r.intervals.back().end > duration || (profile != kStorm && blocks != 1)))
		return false;
	if (r.type == CinematicResource::kChore && (profile == kStormOff || (profile == kStorm && r.priority == 2)) &&
	    (blocks != 1 || r.channels[0].keys.size() != 1 || r.channels[0].keys[0].tangent != 2))
		return false;
	if (profile == kActor && r.type == CinematicResource::kSound) {
		if (r.priority != 1 || (blocks && r.intervals.front().start < 0))
			return false;
		for (const auto &span : r.intervals) {
			if (span.start >= duration || (span.end > duration && fabsf(span.end - span.start - r.duration) > 0.00001f))
				return false;
		}
	}
	if (inventory(profile) && r.type == CinematicResource::kSound &&
	    (r.flags || r.priority != 1 || blocks != 1 || r.intervals[0].start < 0 || r.intervals[0].end > duration))
		return false;
	if (profile == kAtlasSound && r.type == CinematicResource::kSound &&
	    (blocks != 1 || r.intervals[0].start != 0 || r.intervals[0].end != r.duration))
		return false;

	const byte *tags = c.take(8);
	if (!tags)
		return false;
	for (uint i = 0; i < 8; ++i)
		if (tags[i] != '0' && tags[i] != '1')
			return false;
	// The last four booleans select editor views. They can vary even
	// when two clips use exactly the same playback controls.
	const bool enabled = tags[2] == '1';
	const bool viewGroups = tags[7] == '1';
	const bool timed = sceneSequence(profile) || profile == kActorBlocking;
	const bool nested = profile == kInventoryOpen && r.type == CinematicResource::kTexture && !memcmp(tags, "00100000", 8);
	const bool weighted = profile == kFace && layout.count == 17 && r.type == CinematicResource::kAnimation && !memcmp(tags, "00101101", 8);
	// Eye controls embedded in a locomotion chore use priority 1. The
	// standalone actor and face controls use the same layout at 50.
	if (r.type == CinematicResource::kAnimation)
		lookAt.animatedActor = true;
	const bool idleLook = r.type == CinematicResource::kProcedural &&
	                      ((profile == kFace && layout.count == 17 && r.priority == 50) ||
	                       (profile == kActor && (r.priority <= 1 || (r.priority == 50 && lookAt.animatedActor)) &&
	                        !memcmp(tags, "01100100", 8)));
	if (profile == kAttachedEffect) {
		const char *expected = r.flags == 16 ? "00110100" : r.flags == 8 ? "00111100" : "00100100";
		if (memcmp(tags, expected, 8))
			return false;
	} else if (atlas(profile)) {
		const char *expected = r.type == CinematicResource::kSound ? "00100100" :
		                       r.type == CinematicResource::kInline ? "00111100" : "00101100";
		if (memcmp(tags, expected, 8))
			return false;
	} else if (profile == kOverlay || profile == kTextureTransform || profile == kVisibility || profile == kEyeTexture) {
		if (memcmp(tags, r.type == CinematicResource::kInline ? "00111100" : "00101100", 8) &&
		    !(r.type == CinematicResource::kTexture && !memcmp(tags, "00100100", 8)))
			return false;
	} else if (r.type == CinematicResource::kInline && !r.flags) {
		if (memcmp(tags, "00110100", 8))
			return false;
	} else if (r.type == CinematicResource::kInline) {
		if (memcmp(tags, "00110100", 8) && memcmp(tags, "00111100", 8))
			return false;
	} else if (r.type == CinematicResource::kProcedural) {
		if (idleLook) {
			if (blocks != 1 || r.duration != 1 || memcmp(tags, profile == kActor ? "01100100" : "01101100", 8))
				return false;
		} else if (profile == kLookAt) {
			if (blocks != 1 || (lookAt.eyesOnly ? (memcmp(tags, "01100110", 8) && memcmp(tags, "01100100", 8)) :
			    (memcmp(tags, "01100100", 8) && memcmp(tags, "01101100", 8) && memcmp(tags, "01101110", 8))))
				return false;
		} else if (profile == kSequence) {
			if (tags[0] != '0' || tags[1] != '1' || tags[3] != '0')
				return false;
		} else if (profile != kActor && memcmp(tags, "01100100", 8)) {
			return false;
		}
	} else if (r.type == CinematicResource::kAnimation && blocks && r.channels[0].keys.empty()) {
		if (profile != kSequence || tags[0] != '0' || tags[1] != '0' || tags[3] != '0')
			return false;
		// An enabled clip spanning the whole source with neither curve
		// has the ordinary unit-gain, once-through mapping.
		if (enabled) {
			const auto &span = r.intervals.front();
			if (fabsf(span.end - span.start - r.duration) > .00001f)
				return false;
			CinematicKey key;
			key.tangent = 2;
			key.time = span.start;
			r.channels[0].keys.push_back(key);
			key.value.components[0] = 1;
			r.channels[1].keys.push_back(key);
			key.time = span.end;
			r.channels[0].keys.push_back(key);
		}
	} else if (profile == kSequence && r.type == CinematicResource::kTexture) {
		if (memcmp(tags, "00101000", 8) && memcmp(tags, "00101100", 8) && memcmp(tags, "00100100", 8))
			return false;
	} else if (timed) {
		if (tags[0] != '0' || tags[1] != '0' || tags[3] != '0')
			return false;
	} else if (!nested && !weighted && memcmp(tags, "00100100", 8) && memcmp(tags, "00101100", 8) &&
	           !(profile == kActor && viewGroups && (r.type == CinematicResource::kAnimation || r.type == CinematicResource::kLanguage) && !memcmp(tags, "0010", 4))) {
		return false;
	}

	if (!readProperties(c, r, nested, profile, idleLook) || !c.read(weights) || weights > 32 ||
	    (weighted && ((weights != 2 && weights != 4) || blocks != 1)) ||
	    (profile == kActor && viewGroups && r.type == CinematicResource::kAnimation && !weights))
		return false;
	if (profile == kActor && !idleLook && r.type == CinematicResource::kProcedural &&
	    !(r.priority == 1 && !r.lookAtSourceJoint.empty() && !memcmp(tags, "01100110", 8)) &&
	    !((r.priority == 50 || !r.lookAt.empty()) && !memcmp(tags, "01101100", 8)) &&
	    !(r.priority == 50 && !memcmp(tags, "01100100", 8)) &&
	    memcmp(tags, r.lookAtSourceJoint.empty() ? "01101100" : "01101110", 8))
		return false;
	for (uint i = 0; i < weights; ++i) {
		CinematicWeight weight;
		if (!c.name(weight.name) || !c.scalar(weight.value))
			return false;
		r.weights.push_back(Common::move(weight));
	}
	if (!c.read(trailing) || trailing > 1 ||
	    ((trailing || weights) && r.type != CinematicResource::kAnimation && r.type != CinematicResource::kChore &&
	     !((profile == kSequence || profile == kActor) && r.type == CinematicResource::kLanguage && viewGroups && !trailing)))
		return false;
	// Disabled resources retain their serialized keys. No interval is
	// active, including for the mixer and nested motion controllers.
	if (!enabled)
		r.intervals.clear();
	if (r.type != CinematicResource::kProcedural)
		return true;

	const uint64 procedural = 0xbc6b9f28cc33a947ULL;
	uint64 link;
	if (!c.symbol(procedural) || !c.symbol(procedural) || !c.word(1) || !c.word(0) || !c.hash(link))
		return false;
	if (sceneSequence(profile) || profile == kActor || profile == kFace) {
		// Multiple eye/head controls can reuse a previous procedural
		// resource's record within this scene timeline.
		bool known = link == id;
		for (uint64 other : lookAt.sceneIds)
			known |= link && link == other;
		if (!known)
			return false;
		lookAt.sceneIds.push_back(id);
	} else if (link != (lookAt.count == 3 ? lookAt.ids[1] : id)) {
		return false;
	}
	return c.word(0x3f800000) && c.word(24) && c.word(1, 2) && c.symbol(0xb1f4edb8750e7bfaULL) && c.word(1);
}

// An actor can precede its parent. An unanimated root is only valid as an attachment point.
bool actorTargets(Common::Array<CinematicTarget> &targets, const Common::Array<CinematicResource> &resources,
                  bool hasScene, Profile profile, float duration) {
	const uint count = targets.size();
	Common::Array<uint> parent(count, count);
	Common::Array<byte> hasChild(count, 0);
	bool attached = false;
	bool external = profile == kActor && (hasScene || count > 1);
	for (const auto &target : targets)
		if (target.resources.empty())
			external = false; // The clip supplies its own anchor agents.
	for (uint i = 0; i < count; ++i) {
		if (targets[i].parent.empty())
			continue;
		for (uint j = 0; j < count; ++j) {
			if (targets[i].parent.equalsIgnoreCase(targets[j].name)) {
				parent[i] = j;
				hasChild[j] = 1;
				break;
			}
		}
		// A multi-actor action can use a joint on a scene prop which has
		// no tracks of its own. The world resolves that parent at binding.
		if (parent[i] == count && (!external || targets[i].joint.empty()))
			return false;
		if (parent[i] != count)
			targets[i].sceneAnchor = false;
		if (profile == kActor && targets[i].joint.empty()) {
			// A two-part prop can follow both the root and a hand joint.
			bool paired = false;
			for (const auto &other : targets)
				if (other.parent.equalsIgnoreCase(targets[i].parent) && !other.joint.empty())
					paired = true;
			if (!paired)
				return false;
		}
		attached = true;
	}
	for (uint i = 0; i < count; ++i) {
		if (targets[i].resources.empty() && !hasChild[i] && parent[i] == count)
			return false;
		uint depth = 0;
		for (uint j = i; parent[j] != count; j = parent[j])
			if (++depth >= count)
				return false;
	}
	if (hasScene || attached)
		return true;
	// Scene-free actions can animate a camera and several actors together.
	// Each named target supplies a single clip covering the same interval.
	if (profile != kActor || count < 2)
		return false;
	for (const auto &target : targets) {
		if (target.resources.size() != 1)
			return false;
		const auto &clip = resources[target.resources.front()];
		if (clip.type != CinematicResource::kAnimation || clip.intervals.size() != 1 || clip.duration != duration ||
		    clip.intervals.front().start != 0 || clip.intervals.front().end != duration)
			return false;
	}
	return true;
}

bool readTargets(Cursor &c, const Common::String &member, const Common::String &scene, Profile profile, float duration,
                 const Common::Array<CinematicResource> &resources, Common::Array<CinematicTarget> &targets, int &camera) {
	// The same resource may be assigned to several targets, but only once per target.
	Common::Array<uint32> lastOwner(resources.size(), 0);
	int auxiliary = -1;
	bool singleShot = false;
	for (uint i = 0; i < targets.size(); ++i) {
		CinematicTarget &target = targets[i];
		uint32 count;
		if (!c.name(target.name) || !c.word(0) || !c.read(count) || (!count && profile != kActor && profile != kSequence && profile != kDialog) ||
		    count > resources.size())
			return false;
		for (uint j = 0; j < i; ++j)
			if (target.name.equalsIgnoreCase(targets[j].name))
				return false;
		bool ordinary = false, blocking = false;
		uint textures = 0;
		bool animation = false, sound = false, speech = false;
		for (uint j = 0; j < count; ++j) {
			uint32 index;
			if (!c.read(index) || index >= resources.size() || lastOwner[index] == i + 1)
				return false;
			lastOwner[index] = i + 1;
			const CinematicResource &r = resources[index];
			if (r.type == CinematicResource::kTexture)
				++textures;
			animation |= r.type == CinematicResource::kAnimation;
			sound |= r.type == CinematicResource::kSound;
			speech |= r.type == CinematicResource::kLanguage;
			if (scene.empty() && r.type != CinematicResource::kAnimation && r.type != CinematicResource::kLanguage)
				return false;
			if (r.type == CinematicResource::kInline) {
				// Flags 0 and 8 both describe the ordinary property track.
				bool &assigned = r.flags == 16 ? blocking : ordinary;
				const Common::String expected = r.flags == 16 ? target.name + " blocking" : target.name;
				if (!r.name.equalsIgnoreCase(expected) || assigned)
					return false;
				// A clip copied between scenes can retain its original header.
				// Camera keys belong to the explicitly assigned scene target.
				for (const auto &ch : r.channels) {
					if (ch.property != kActiveCamera)
						continue;
					if (!filename(target.name, ".scene"))
						return false;
					if (target.name.equalsIgnoreCase(scene)) {
						if (camera >= 0)
							return false;
						camera = index;
					} else {
						if (profile != kSequence || auxiliary >= 0)
							return false;
						auxiliary = index;
						singleShot = ch.keys.size() == 1;
					}
				}
				assigned = true;
			}
			target.resources.push_back(index);
		}
		if ((profile == kTextureTransform && !textures) || (atlas(profile) && textures != 1))
			return false;
		if (profile == kActor && !animation) {
			if (scene.empty() && count)
				return false;
			if (sound && !speech) {
				for (uint index : target.resources) {
					const auto &track = resources[index];
					if (track.type == CinematicResource::kSound && !track.flags && !audioIntervals(track, kMaxTime, true))
						return false;
				}
			}
		}
		const byte *attached = c.take(1);
		uint64 actor, chore;
		if (!attached || !c.name(target.parent, true) || !c.name(target.joint, true) ||
		    *attached != (target.parent.empty() ? '0' : '1') || (target.parent.empty() && !target.joint.empty()) ||
		    target.name.equalsIgnoreCase(target.parent))
			return false;
		// A reusable default target keeps the attachment of the instance
		// playing it, even when exported with the name of a template parent.
		const bool instance = targets.size() == 1 && target.name.equalsIgnoreCase("default") &&
		                      target.joint.empty() && !target.parent.empty() && blocking &&
		                      (profile == kSequence || profile == kActorBlocking);
		if (instance)
			target.parent.clear();
		const bool child = (attachments(profile) || profile == kSequence) && !target.parent.empty();
		if (profile == kActorBlocking && (child ? !animation : count < 2 || !blocking))
			return false;
		if (profile == kAttachedEffect && (!ordinary || !blocking ||
		    (child ? count != 2 : count != 4 || textures != 1 || !animation)))
			return false;
		// A text overlay can animate the camera independently of its label.
		const bool cameraOnly = profile == kColorPose && count == 1 && blocking;
		if ((lightState(profile) && !ordinary && !cameraOnly) || (profile == kStormOff && count != 1) ||
		    ((lightState(profile) || profile == kStorm || profile == kStormOff) && !target.parent.empty()))
			return false;
		// A prop carried by an actor can have a joint-relative pose and no
		// resources of its own. In that case the pose is the whole binding.
		const bool fixed = child && (profile == kActor || profile == kSequence) && !count;
		if (fixed || (child && (profile == kVisibility || profile == kLightTexture || profile == kAttachedEffect || profile == kSequence))) {
			if (!c.scalar(target.offset.x) || !c.scalar(target.offset.y) || !c.scalar(target.offset.z))
				return false;
		} else if (!c.word(0, 3)) {
			return false;
		}
		auto &q = target.rotation;
		if (fixed || (child && profile == kSequence)) {
			if (!c.scalar(q.x) || !c.scalar(q.y) || !c.scalar(q.z) || !c.scalar(q.w) ||
			    fabsf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1) > 0.0001f)
				return false;
		} else {
			if (!c.word(0, 3) || !c.word(0x3f800000))
				return false;
			q.w = 1;
		}
		const byte *tags = c.take(2);
		if (!tags || !c.hash(actor) || !c.hash(chore))
			return false;
		if (child) {
			if ((!count && !fixed) || (profile != kEnsemble && profile != kEyeTexture && profile != kSequence &&
			     !(profile == kActor && count && animation && !memcmp(tags, "01", 2)) && target.joint.empty()) ||
			    ((actor || chore) && (profile != kSequence || !actor || !chore)) ||
			    (tags[0] != '0' && !(profile == kSequence && !memcmp(tags, "10", 2))) ||
			    (tags[1] != '0' && tags[1] != '1'))
				return false;
			if (profile == kActor || profile == kFace) {
				target.sceneAnchor = profile == kActor && tags[1] == '0';
				for (uint index : target.resources)
					if (resources[index].type != CinematicResource::kAnimation && resources[index].type != CinematicResource::kSound &&
					    !(profile == kActor && (resources[index].type == CinematicResource::kLanguage ||
					                           resources[index].type == CinematicResource::kInline)))
						return false;
			} else if (profile != kSequence && tags[1] != '1') {
				return false;
			}
		} else if ((profile == kActor || profile == kSequence) && target.parent.empty()) {
			// With no parent, the two attachment options have no effect.
			if ((tags[0] != '0' && tags[0] != '1') || (tags[1] != '0' && tags[1] != '1'))
				return false;
		} else if (memcmp(tags, "10", 2) && !(instance && !memcmp(tags, "00", 2))) {
			return false;
		}
		const bool repeated = profile == kEnsemble && actor == chore;
		// Copied scenes may retain both original IDs, even after the actor
		// was renamed. The binding uses the target name and resource indices.
		const bool retargetedSpeech = profile == kActor && speech && (actor == symbol(target.name) || chore == symbol(member));
		const bool source = (profile == kSequence || profile == kDialog || retargetedSpeech) && actor && chore;
		if ((actor || chore) && !source && (actor != symbol(target.name) || (!repeated && chore != symbol(member))))
			return false;
	}
	// A map overlay can have its own fixed camera. Keep it accessible
	// through the scene property without switching the dialogue camera.
	if (camera < 0)
		camera = auxiliary;
	else if (auxiliary >= 0 && !singleShot)
		return false;
	// A reassigned actor can leave complete copies of its animation
	// group before the named target's tracks. The original indices must
	// remain stable, but those copies never bind to a target.
	for (uint i = 0; i < resources.size(); ++i) {
		if (lastOwner[i])
			continue;
		const CinematicResource &role = resources[i];
		if (profile != kSequence || role.type != CinematicResource::kInline || role.flags != 8 || !role.channels.empty())
			return false;
		uint end = i + 1;
		while (end < resources.size() && !lastOwner[end] && resources[end].type == CinematicResource::kAnimation)
			++end;
		if (end == i + 1 || end - i > resources.size() - end || resources[end].type != role.type ||
		    resources[end].flags != role.flags || !resources[end].channels.empty())
			return false;
		for (uint j = 1; j < end - i; ++j)
			if (lastOwner[end + j] != lastOwner[end] || resources[end + j].reference != resources[i + j].reference)
				return false;
		i = end - 1;
	}
	return c.done() && (!attachments(profile) || actorTargets(targets, resources, !scene.empty(), profile, duration));
}

bool validAttachedRange(const Cinematic &movie, const AttachedRange &range) {
	const auto &resources = movie.resources();
	const auto &targets = movie.targets();
	if (targets.size() != 2 || range.resource->intervals.size() != 1 || !range.resource->weights.empty())
		return false;
	const auto &interval = range.resource->intervals[0];
	const auto &keys = range.resource->channels[0].keys;
	if (keys.size() != 2 || keys[0].tangent != 2 || keys[0].value.components[0] != 0 || keys[1].tangent != 2 ||
	    keys[1].value.components[0] != 1 || keys[1].time != interval.end)
		return false;
	for (uint i = 0; i < 2; ++i) {
		const auto &child = targets[i], &parent = targets[1 - i];
		if (child.resources.size() != 1 || &resources[child.resources[0]] != range.resource ||
		    !child.parent.equalsIgnoreCase(parent.name))
			continue;
		for (uint index : parent.resources) {
			const auto &animation = resources[index];
			if (animation.type == CinematicResource::kAnimation && animation.duration == range.duration &&
			    animation.priority > range.resource->priority && !animation.weights.empty() && animation.intervals.size() == 1 &&
			    animation.intervals[0].start == interval.start && animation.intervals[0].end == interval.end)
				return true;
		}
	}
	return false;
}

bool fail(Diagnostic &error, const Common::String &name, const Common::String &detail) {
	error.code = "unsupported_chore_track";
	error.resource = name;
	error.detail = detail;
	return false;
}

bool finiteTime(float time) {
	byte data[4];
	WRITE_LE_FLOAT32(data, time);
	const volatile uint32 bits = READ_LE_UINT32(data);
	return (bits & 0x7f800000) != 0x7f800000;
}

Math::Quaternion rotation(const CinematicKey &key) {
	const float *v = key.value.components;
	Math::Quaternion q(v[0], v[1], v[2], v[3]);
	q.normalize();
	return q;
}

Math::Vector3d rotationLog(const Math::Quaternion &q) {
	// Use the nearer representative of the same rotation.
	const Math::Vector3d axis(q.x(), q.y(), q.z());
	const float length = axis.length();
	if (!length)
		return axis;
	const float angle = atan2f(length, fabsf(q.w()));
	return axis * ((q.w() < 0 ? -angle : angle) / length);
}

Math::Quaternion control(const Math::Quaternion &q, const Math::Quaternion &other, const CinematicKey &neighbour, uint mode) {
	if (mode == 4)
		return q.slerpQuat(other, -0.5f);
	if (mode != 3)
		return q;
	// SQUAD's control is the exponential of the averaged logarithmic differences.
	const Math::Quaternion inverse = q.inverse();
	const Math::Vector3d v = (rotationLog(inverse * rotation(neighbour)) + rotationLog(inverse * other)) * -0.25f;
	const float angle = v.length();
	if (!angle)
		return q;
	const float scale = sinf(angle) / angle;
	return q * Math::Quaternion(v.x() * scale, v.y() * scale, v.z() * scale, cosf(angle));
}

Math::Quaternion interpolateRotation(const Common::Array<CinematicKey> &keys, uint i, float u) {
	const Math::Quaternion a = rotation(keys[i]), b = rotation(keys[i + 1]);
	const uint start = keys[i].tangent, end = keys[i + 1].tangent;
	if (start != 3 && end != 3) {
		const float left = start == 4 ? 1 - u : 0;
		const float right = end == 4 ? u : 0;
		return a.slerpQuat(b, u + u * (1 - u) * (right - left));
	}
	const Math::Quaternion s = control(a, b, i ? keys[i - 1] : keys[i], start);
	const Math::Quaternion e = control(b, a, i + 2 < keys.size() ? keys[i + 2] : keys[i + 1], end);
	return a.slerpQuat(b, u).slerpQuat(s.slerpQuat(e, u), 2 * u * (1 - u));
}

bool evaluate(const CinematicChannel &ch, float seconds, MenuValue &out) {
	if (ch.type == kCompressedVector || ch.type == kSingleVector) {
		SceneInlineVector v;
		if (!ch.scale.sample(seconds, v))
			return false;
		out = MenuValue();
		out.type = MenuValue::kVector;
		out.components[0] = v.x;
		out.components[1] = v.y;
		out.components[2] = v.z;
		return true;
	}
	const auto &keys = ch.keys;
	if (keys.empty())
		return false;
	uint i = 0;
	while (i + 1 < keys.size() && seconds >= keys[i + 1].time)
		++i;
	const CinematicKey &a = keys[i];
	out = a.value;
	if (seconds <= a.time || i + 1 == keys.size() || a.tangent == 1 || out.type == MenuValue::kString || out.type == MenuValue::kBool ||
	    out.type == MenuValue::kInt)
		return true;

	const CinematicKey &b = keys[i + 1];
	// Even normal timestamps can differ by a subnormal float.
	const double startTime = a.time;
	const float u = (float)((seconds - startTime) / (b.time - startTime));
	if (out.type == MenuValue::kQuaternion) {
		Math::Quaternion q = interpolateRotation(keys, i, u);
		q.normalize();
		out.components[0] = q.x();
		out.components[1] = q.y();
		out.components[2] = q.z();
		out.components[3] = q.w();
		return true;
	}

	// Tangents are expressed in value units per segment, irrespective of key spacing.
	const CinematicKey &previous = i ? keys[i - 1] : a;
	const CinematicKey &next = i + 2 < keys.size() ? keys[i + 2] : b;
	for (uint j = 0; j < 4; ++j) {
		const float x = a.value.components[j], y = b.value.components[j], delta = y - x;
		const float start = a.tangent == 4 ? 0 : a.tangent == 3 ? (y - previous.value.components[j]) * 0.5f : delta;
		const float end = b.tangent == 4 ? 0 : b.tangent == 3 ? (next.value.components[j] - x) * 0.5f : delta;
		out.components[j] = x + u * (start + u * (3 * delta - 2 * start - end + u * (start + end - 2 * delta)));
	}
	// A bounded cubic can still round just past a normalized Time endpoint.
	if (ch.property == kTime)
		out.components[0] = CLIP(out.components[0], 0.0f, 1.0f);
	return true;
}

} // End of anonymous namespace

bool Cinematic::parse(const ChoreDefinition &chore, Diagnostic &error) {
	error.clear();
	const Common::String &name = chore.filename;
	Cursor c(chore.bytes.data(), chore.bytes.size());
	Cinematic parsed;
	uint32 resources, targets;
	Layout sequence = {};
	const Layout *layout = chore.bytes.size() <= 1024 * 1024 ? readLayout(c, sequence) : nullptr;
	if (!layout || !header(c, name, layout->profile, parsed._scene, parsed._duration, resources, targets, parsed._renderDelay))
		return fail(error, name, "Invalid cinematic header");

	LookAtGroup lookAt;
	AttachedRange range;
	// The look-at descriptor also appears in composite actions with
	// ordinary animation, sound and procedural resources.
	if ((layout->profile == kLookAt && resources != ARRAYSIZE(lookAt.ids)) ||
	    (atlas(layout->profile) && targets > 1) ||
	    (layout->profile == kTextureTransform && targets > 1) ||
	    (layout->profile == kCombine && targets > 2) ||
	    (layout->profile == kActorBlocking && targets > 1)) {
		sequence = *layout;
		sequence.profile = kSequence;
		layout = &sequence;
	}
	if (layout->profile == kLookAt && (resources != ARRAYSIZE(lookAt.ids) || targets != 1))
		return fail(error, name, "Invalid look-at group");
	if (atlas(layout->profile) && (resources != 2 || targets != 1))
		return fail(error, name, "Invalid texture atlas group");
	parsed._resources.resize(resources);
	Layout tracks = *layout;
	for (uint i = 0; i < resources; ++i) {
		auto &resource = parsed._resources[i];
		if (!readResource(c, resource, name, parsed._duration, tracks, lookAt, range))
			return fail(error, name, Common::String::format("Invalid cinematic resource %u", i));
		// Some scene effects share the inventory descriptors. A pair of
		// blocking tracks identifies a scene sequence, while a light pose
		// followed by intensity starts the storm effect.
		if (tracks.profile == kCombine && i == 1 && parsed._resources[0].flags == 16 && resource.flags == 16)
			tracks.profile = kSequence;
		if (tracks.profile == kCombine && i == 1 && parsed._resources[0].flags == 16 && resource.flags == 8 &&
		    resource.channels.size() == 1 && resource.channels[0].property == kLightIntensity &&
		    parsed._resources[0].name.equalsIgnoreCase(resource.name + " blocking"))
			tracks.profile = kStorm;
	}
	parsed._targets.resize(targets);
	if (!readTargets(c, name, parsed._scene, tracks.profile, parsed._duration, parsed._resources, parsed._targets, parsed._cameraResource) ||
	    (range.resource && !validAttachedRange(parsed, range)))
		return fail(error, name, "Invalid cinematic assignments or trailing data");
	*this = Common::move(parsed);
	return true;
}

bool Cinematic::sampleTexture(uint index, uint32 flags, float seconds, MenuValue &out) const {
	if (index >= _resources.size() || _resources[index].type != CinematicResource::kTexture || !finiteTime(seconds))
		return false;
	for (const auto &channel : _resources[index].channels)
		if (channel.flags == flags)
			return evaluate(channel, seconds, out);
	return false;
}

bool Cinematic::sampleResource(uint index, uint64 key, float seconds, MenuValue &out) const {
	if (index >= _resources.size() || !finiteTime(seconds))
		return false;
	const CinematicChannel *selected = nullptr;
	for (const auto &ch : _resources[index].channels) {
		if (ch.property != key || (ch.keys.empty() && ch.type != kCompressedVector && ch.type != kSingleVector))
			continue;
		if (selected)
			return false; // Ambiguous texture symbol. Use sampleTexture with the control flags.
		selected = &ch;
	}
	return selected && evaluate(*selected, seconds, out);
}

const CinematicTarget *Cinematic::findTarget(const Common::String &name) const {
	for (const auto &actor : _targets)
		if (actor.name.size() == name.size() && actor.name.equalsIgnoreCase(name))
			return &actor;
	return nullptr;
}

const CinematicKey *Cinematic::heldKey(uint target, uint64 property, float seconds) const {
	if (target >= _targets.size() || !finiteTime(seconds))
		return nullptr;
	for (uint index : _targets[target].resources) {
		const auto &resource = _resources[index];
		if (resource.type != CinematicResource::kInline)
			continue;
		for (const auto &channel : resource.channels) {
			const auto &keys = channel.keys;
			if (channel.property != property || keys.empty() || keys.front().value.type != MenuValue::kString)
				continue;
			uint i = 0;
			while (i + 1 < keys.size() && seconds >= keys[i + 1].time)
				++i;
			return &keys[i];
		}
	}
	return nullptr;
}

bool Cinematic::sample(const Common::String &target, uint64 key, float seconds, MenuValue &out) const {
	const CinematicTarget *actor = findTarget(target);
	if (!actor)
		return false;
	for (uint index : actor->resources) {
		const auto type = _resources[index].type;
		if ((type == CinematicResource::kInline || type == CinematicResource::kTexture) &&
		    sampleResource(index, key, seconds, out))
			return true;
	}
	return false;
}

bool Cinematic::constantTargetChannel(const Common::String &target, uint64 key, MenuValue::Type type, MenuValue &out) const {
	const CinematicTarget *actor = findTarget(target);
	if (!actor)
		return false;
	uint matches = 0;
	for (uint index : actor->resources) {
		if (index >= _resources.size())
			return false;
		for (const auto &channel : _resources[index].channels) {
			if (channel.property != key || channel.keys.empty())
				continue;
			if (++matches != 1 || channel.keys.front().value.type != type)
				return false;
			out = channel.keys.front().value;
			for (const auto &entry : channel.keys) {
				if (entry.value.type != type || memcmp(entry.value.components, out.components, sizeof(out.components)) != 0 ||
				    entry.value.string != out.string || entry.value.boolean != out.boolean || entry.value.integer != out.integer)
					return false;
			}
		}
	}
	return matches == 1;
}

bool Cinematic::activeCamera(float seconds, Common::String &name) const {
	MenuValue value;
	if (_cameraResource < 0 || !sampleResource(_cameraResource, kActiveCamera, seconds, value) || !value.string.contains(':'))
		return false;
	name = value.string.substr(value.string.findFirstOf(':') + 1);
	return !name.empty();
}

bool Cinematic::texture(const Common::String &target, uint64 source, float seconds, Common::String &name) const {
	const CinematicTarget *actor = findTarget(target);
	if (!actor)
		return false;
	for (uint index : actor->resources) {
		MenuValue value;
		if (_resources[index].type == CinematicResource::kTexture && sampleResource(index, source, seconds, value) &&
		    value.type == MenuValue::kString) {
			name = value.string;
			return true;
		}
	}
	return false;
}

const CinematicInterval *Cinematic::activeInterval(uint index, float seconds) const {
	if (index >= _resources.size() || !finiteTime(seconds))
		return nullptr;
	for (const CinematicInterval &interval : _resources[index].intervals)
		if (seconds >= interval.start && seconds < interval.end)
			return &interval;
	return nullptr;
}

bool Cinematic::localTime(uint index, float seconds, float &out) const {
	MenuValue value;
	if (!activeInterval(index, seconds) || !sampleResource(index, kTime, seconds, value))
		return false;
	out = value.components[0] * _resources[index].duration;
	return true;
}

const CinematicResource *Cinematic::heldAnimation() const {
	if (_targets.size() != 1 || !_targets.front().name.equalsIgnoreCase("default") ||
	    _targets.front().resources.empty())
		return nullptr;
	const CinematicResource *animation = nullptr;
	for (uint index : _targets.front().resources) {
		const auto &resource = _resources[index];
		if (resource.type == CinematicResource::kSound)
			continue;
		if (resource.type != CinematicResource::kAnimation || animation)
			return nullptr;
		animation = &resource;
	}
	if (!animation)
		return nullptr;
	const auto &resource = *animation;
	if (!resource.weights.empty() ||
	    resource.intervals.size() != 1 || resource.duration <= _duration + .001f)
		return nullptr;
	const auto &span = resource.intervals.front();
	if (span.looping || fabsf(span.start) > .0001f || fabsf(span.end - _duration) > .0001f)
		return nullptr;
	bool hasTime = false;
	for (const auto &channel : resource.channels) {
		if (channel.property == kTime && !channel.keys.empty())
			hasTime = true;
		if (channel.property != kContribution)
			continue;
		if (channel.keys.empty())
			return nullptr;
		for (const auto &key : channel.keys)
			if (key.value.components[0] != 1)
				return nullptr;
	}
	return hasTime ? animation : nullptr;
}

bool Cinematic::terminalAnimation(uint index) const {
	if (index >= _resources.size())
		return false;
	const auto &resource = _resources[index];
	if (resource.type != CinematicResource::kAnimation || !resource.weights.empty() ||
	    resource.duration > _duration + .001f || resource.intervals.size() != 1)
		return false;
	const auto &span = resource.intervals.front();
	if (span.looping || span.start < -.0001f || fabsf(span.end - _duration) > .0001f)
		return false;
	bool hasTime = false;
	uint contributionChannels = 0;
	for (const auto &channel : resource.channels) {
		if (channel.property == kTime && !channel.keys.empty())
			hasTime = true;
		if (channel.property != kContribution)
			continue;
		if (++contributionChannels != 1 || channel.keys.size() < 3 ||
		    fabsf(channel.keys.front().time - span.start) > .0001f ||
		    fabsf(channel.keys.back().time - span.end) > .0001f ||
		    channel.keys.front().value.components[0] != 0 ||
		    channel.keys.back().value.components[0] != 0)
			return false;
		for (uint i = 1; i + 1 < channel.keys.size(); ++i)
			if (channel.keys[i].value.components[0] != 1)
				return false;
	}
	return hasTime;
}

bool Cinematic::terminalPoseTime(uint index, float &seconds) const {
	if (!terminalAnimation(index))
		return false;
	const auto &resource = _resources[index];
	seconds = resource.intervals.front().end;
	for (const auto &channel : resource.channels) {
		if (channel.property == kContribution && channel.keys.size() >= 3)
			seconds = channel.keys[channel.keys.size() - 2].time;
	}
	return true;
}

bool Cinematic::targetHasPose(uint target) const {
	if (target >= _targets.size())
		return false;
	for (uint index : _targets[target].resources) {
		if (index >= _resources.size())
			continue;
		if (_resources[index].type == CinematicResource::kAnimation ||
		    _resources[index].type == CinematicResource::kChore)
			return true;
	}
	return false;
}

Cinematic Cinematic::terminalPoseSnapshot(uint target) const {
	Cinematic snapshot;
	if (target >= _targets.size())
		return snapshot;
	snapshot._scene = _scene;
	snapshot._duration = _duration;
	snapshot._renderDelay = _renderDelay;
	snapshot._targets.resize(1);
	Common::Array<uint32> remap;
	remap.resize(_resources.size(), 0xffffffff);
	snapshot._targets[0] = _targets[target];
	snapshot._targets[0].resources.clear();
	for (uint index : _targets[target].resources) {
		if (!terminalAnimation(index))
			continue;
		if (remap[index] == 0xffffffff) {
			remap[index] = snapshot._resources.size();
			snapshot._resources.push_back(_resources[index]);
		}
		snapshot._targets[0].resources.push_back(remap[index]);
	}
	return snapshot;
}

} // End of namespace Telltale
