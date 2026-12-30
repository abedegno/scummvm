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
#include "telltale/cinematic_sound.h"
#include "telltale/menu_timeline.h"
#include "telltale/ttarch.h"

namespace Telltale {
namespace {

struct Descriptor {
	uint64 type;
	uint32 version;
};

// KeyframedValue type descriptors in this serializer version.
const uint64 kFloatTrack = 0x6b070125830ef084ULL;
const uint64 kQuaternionTrack = 0x1019453eb19c1abdULL;
const uint64 kVectorTrack = 0xf6f394af6e4003adULL;
const uint64 kBoolTrack = 0xd713bf2f0eef6fe0ULL;
const uint64 kColorTrack = 0xcd9b448f1003e791ULL;
const uint64 kSoundTrack = 0x13701cc75d2e8f76ULL;
const uint64 kCompressedVector = 0xf8e76ec13e469046ULL;
const uint64 kSingleVector = 0x5f92f79d3fdcac13ULL;

const Descriptor kMenuTypes[] = {
	{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
	{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
	{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
	{kFloatTrack, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
	{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
	{kQuaternionTrack, 0x54b491b4}, {0x918069bee7bda403ULL, 0x303ea0ee},
	{0x9c5798c4acdcdefeULL, 0xe249caa5}, {kVectorTrack, 0x6765f631},
	{0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee}, {0x6e9b3398f0b327afULL, 0x57e3ea67},
	{kBoolTrack, 0x34f09fe2}, {0x954b47e44a5ffa6eULL, 0x303ea0ee},
	{0x5c7125ac81ed2bf7ULL, 0x07e47823}, {kColorTrack, 0x87b9d52b},
	{0xca874e09192e2598ULL, 0x303ea0ee}, {0xc16762f7763d62abULL, 0xbda12e25},
	{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0x2e6fe36f92e0e957ULL, 0xb25d00a7},
	{kSoundTrack, 0x522ca8df}, {0xe7d7c131b05a9d80ULL, 0x303ea0ee},
	{0xcc644d410f58e65cULL, 0x9d3958b5}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
	{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4}
};

// The submenus serialize the same descriptors in different orders.
const byte kSubmenuOrder[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 23, 16, 17, 18, 27, 28, 29};
const byte kTransitionOrder[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 23, 19, 20, 21, 22, 27, 28, 29};

enum MenuKind { kMainOpen, kMainClose, kSubOpen, kSubClose, kTransition };

struct MenuFormat {
	MenuKind kind;
	const char *filename;
	const char *scene;
	const char *soundTarget;
};

const MenuFormat kMenus[] = {
	{kMainOpen, "ui_menu_open.chore", "ui_menu_base.scene", "ui_menu_parent"},
	{kMainClose, "ui_menu_close.chore", "logic.scene", "ui_menu.scene"},
	{kSubOpen, "ui_menu_submenuopen.chore", "ui_menu_base.scene", "ui_menu_sign_parent"},
	{kSubClose, "ui_menu_submenuclose.chore", "ui_menu_base.scene", "ui_menu_sign_parent"},
	{kTransition, "ui_menu_submenu_transition.chore", "default.scene", "ui_menu_parent"}
};

const uint64 kPosition = 0xa1fb3b4404d8c439ULL;
const uint64 kRotation = 0x53f29be330d2d613ULL;
const uint64 kTransform = 0xe469742866da9111ULL;
const uint64 kSoundTime = 0x4bd6a30fa6dcd355ULL;
const uint64 kContribution = 0x9bd341586e7fb5f6ULL;
const uint64 kPan = 0xd4ea83fdb828a5beULL;
const uint64 kPitch = 0xa3795043d4771e81ULL;
const uint64 kVisible = 0x9c3c5c9dcb9e790eULL;
const uint64 kFov = 0x284a26cda9e45d2dULL;
const uint64 kScale = 0x074371d413e23c00ULL;
const uint64 kAlpha = 0xf8407c48dbd6b349ULL;
const uint64 kBackgroundColor = 0x7d913146e3037ec4ULL;
const uint64 kNonProportionalTextScale = 0x9808c3612c17497cULL;
const uint64 kRenderAxisScale = 0x8535a38d15763109ULL;
const uint64 kLightIntensity = 0x9bf739c3aa0cb52dULL;
const uint64 kLightColor = 0x2718db2f25907aeeULL;
const uint64 kSoundPlay = 0xa2cdf1ec99eef414ULL;

const uint32 kMaxResources = 64;
const uint32 kMaxKeys = 8;
const uint32 kMaxNameBytes = 255;

class Cursor {
public:
	Cursor(const byte *data, uint32 length) : _next(data), _left(length) {}
	bool done() const { return !_left; }
	uint32 remaining() const { return _left; }

	const byte *take(uint32 count) {
		if (count > _left)
			return nullptr;
		const byte *p = _next;
		_next += count;
		_left -= count;
		return p;
	}

	bool read(uint32 &value) {
		const byte *p = take(4);
		if (!p)
			return false;
		value = READ_LE_UINT32(p);
		return true;
	}

	bool word(uint32 expected, uint count = 1) {
		uint32 value;
		for (uint i = 0; i < count; ++i)
			if (!read(value) || value != expected)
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

	bool type(uint64 id, uint32 n) {
		uint64 value;
		return hash(value) && value == id && word(n);
	}

	bool tags(const char *expected) {
		const uint size = strlen(expected);
		const byte *p = take(size);
		return p && !memcmp(p, expected, size);
	}

	bool scalar(float &value) {
		const byte *p = take(4);
		if (!p || (READ_LE_UINT32(p) & 0x7f800000) == 0x7f800000)
			return false;
		value = READ_LE_FLOAT32(p);
		return true;
	}

	bool name(Common::String &value, bool optional = false) {
		uint32 n;
		if (!read(n) || n > kMaxNameBytes || (!n && !optional))
			return false;
		const byte *p = take(n);
		if (!p)
			return false;
		for (uint i = 0; i < n; ++i)
			if (p[i] < 32 || p[i] > 126)
				return false;
		value = Common::String((const char *)p, n);
		return !n || Internal::isFlatResourceName(value);
	}

private:
	const byte *_next;
	uint32 _left;
};

bool soundName(const Common::String &name) {
	return name.size() > 4 && name.hasSuffixIgnoreCase(".wav") &&
	       Internal::isFlatResourceName(name.substr(0, name.size() - 4));
}

uint32 timeBits(float seconds) {
	uint32 raw;
	memcpy(&raw, &seconds, sizeof(raw));
	// Preserve the exponent and sign checks when compiling with fast-math.
	const volatile uint32 bits = raw;
	return bits;
}

float hermite(float x, float delta, float start, float end, float u) {
	return x + u * (start + u * (3 * delta - 2 * start - end + u * (start + end - 2 * delta)));
}

bool value(Cursor &c, MenuValue::Type type, MenuValue &out) {
	out.type = type;
	if (type == MenuValue::kBool) {
		const byte *p = c.take(1);
		if (!p || (*p != '0' && *p != '1'))
			return false;
		out.boolean = *p == '1';
		return true;
	}
	if (type == MenuValue::kString)
		return c.name(out.string, true) && (out.string.empty() || soundName(out.string));

	const uint count = type == MenuValue::kFloat ? 1 : type == MenuValue::kVector ? 3 : 4;
	float norm = 0;
	for (uint i = 0; i < count; ++i) {
		float &v = out.components[i];
		if (!c.scalar(v) || fabs(v) > 1000000)
			return false;
		if (type == MenuValue::kColor && (v < 0 || v > 1))
			return false;
		norm += v * v;
	}
	return type != MenuValue::kQuaternion || fabs(norm - 1) < 0.0001f;
}

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "unsupported_chore_track";
	error.resource = name;
	error.detail = detail;
	return false;
}

} // End of anonymous namespace

class MenuTimeline::Reader {
public:
	Reader(MenuTimeline &timeline, const MenuFormat &format) : _timeline(timeline), _format(format) {}

	bool header(Cursor &c) {
		const byte *order = submenu() ? kSubmenuOrder : transition() ? kTransitionOrder : nullptr;
		const uint n = submenu() ? ARRAYSIZE(kSubmenuOrder) :
		               transition() ? ARRAYSIZE(kTransitionOrder) : ARRAYSIZE(kMenuTypes);
		if (!c.tags("ERTM") || !c.word(n))
			return false;
		for (uint i = 0; i < n; ++i) {
			const Descriptor &entry = kMenuTypes[order ? order[i] : i];
			if (!c.type(entry.type, entry.version))
				return false;
		}

		Common::String name, scene;
		uint64 id;
		if (!c.name(name) || !name.equalsIgnoreCase(_format.filename) || !c.tags("0") ||
		    !c.scalar(_timeline._duration) || _timeline._duration <= 0 || _timeline._duration > 86400 ||
		    !c.read(_count) || !_count || _count > kMaxResources || !c.read(_targets) || !_targets ||
		    _targets > _count || !c.word(1) || !c.word(0, 2) || !c.word(8) || !c.word(0) ||
		    !c.tags("01") || !c.name(scene) || !scene.equalsIgnoreCase(_format.scene))
			return false;
		if ((submenu() && (_targets != 7 || _count != (_format.kind == kSubOpen ? 9U : 8U))) ||
		    (transition() && (_targets != 6 || _count != 8)))
			return false;
		return c.tags("0") && c.word(0) && c.hash(id) && id == 0x87148a6c74762518ULL;
	}

	bool resources(Cursor &c) {
		for (uint i = 0; i < _count; ++i)
			if (!resource(c, i))
				return false;
		// Two poses, three visible/alpha pairs, a light and a text scale.
		if (submenu())
			return _timeline._tracks.size() == 12;
		if (transition())
			return _timeline._tracks.size() == 6;
		bool hasPosition = false, hasFov = false;
		for (const Track &track : _timeline._tracks) {
			if (track.target.equalsIgnoreCase("cam_menu")) {
				hasPosition |= track.property == kPosition;
				hasFov |= track.property == kFov;
			}
		}
		return hasPosition && hasFov;
	}

	bool targets(Cursor &c) {
		Common::Array<Common::String> names;
		uint mapped = 0;
		for (uint i = 0; i < _targets; ++i) {
			Common::String name;
			uint32 count;
			if (!c.name(name) || !c.word(0) || !c.read(count) || !count || count > _count - mapped)
				return false;
			for (const Common::String &other : names)
				if (name.equalsIgnoreCase(other))
					return false;
			names.push_back(name);
			for (uint j = 0; j < count; ++j) {
				uint32 index;
				if (!c.read(index) || index >= _count || _resources[index].mapped ||
				    !name.equalsIgnoreCase(_resources[index].target))
					return false;
				_resources[index].mapped = true;
			}
			mapped += count;
			if (!c.tags("0") || !c.word(0, 8) || !c.word(0x3f800000) || !c.tags("10") || !c.word(0, 4))
				return false;
		}
		return mapped == _count && c.done();
	}

private:
	struct Resource {
		Common::String target;
		bool mapped = false;
	};

	MenuTimeline &_timeline;
	const MenuFormat &_format;
	uint32 _count = 0;
	uint32 _targets = 0;
	Resource _resources[kMaxResources];

	bool submenu() const { return _format.kind == kSubOpen || _format.kind == kSubClose; }
	bool transition() const { return _format.kind == kTransition; }

	enum KeyRole { kRegular, kSign, kSoundRamp };

	bool keys(Cursor &c, MenuValue::Type type, Track &track, KeyRole role = kRegular, float length = 0) const {
		MenuValue low, high;
		uint32 count;
		uint maxKeys = kMaxKeys;
		if (transition() && track.property == kLightIntensity)
			maxKeys = 15;
		if (transition() && track.property == kAlpha)
			maxKeys = 12;
		if (!value(c, type, low) || !value(c, type, high) || !c.read(count) || count > maxKeys)
			return false;
		if ((track.property == kSoundTime &&
		     (low.components[0] != 0 || (high.components[0] != 1 && high.components[0] != length))) ||
		    (track.property == kPan && (low.components[0] != -1 || high.components[0] != 1)) ||
		    (track.property == kPitch && (low.components[0] != 0 || high.components[0] != 2)) ||
		    (track.property == kLightIntensity && (low.components[0] != 0 || high.components[0] > 1)) ||
		    (track.property == kContribution && (low.components[0] != 0 || high.components[0] != 1)))
			return false;
		const bool blockingGain = track.property == kContribution && role != kSoundRamp && count == 1;
		for (uint i = 0; i < count; ++i) {
			Key key;
			const bool step = role == kSign && (_format.kind == kSubOpen ? i == 0 : i + 1 == count);
			// The transition has a tiny negative sound start and one clip longer than the chore.
			const bool preroll = transition() && !i && (track.property == kSoundTime || role == kSoundRamp);
			const bool clipEnd = transition() && track.property == kSoundTime && i == 1;
			const float earliest = blockingGain ? -1 : preroll ? -0.000001f : 0;
			const float latest = clipEnd ? 86400 : _timeline._duration;
			if (!c.scalar(key.time) || key.time < earliest || key.time > latest || !c.tags(step ? "0" : "1") ||
			    !c.read(key.tangent) || key.tangent < 1 || key.tangent > 4 || (step && key.tangent != 1) ||
			    !value(c, type, key.value))
				return false;
			if (i && key.time <= track.keys.back().time) {
				const Key &previous = track.keys.back();
				if (key.time < previous.time)
					return false;
				// The last highlight key is serialized twice at the end of the transition.
				if (transition() && track.property == kAlpha && i + 1 == count && key.time == _timeline._duration &&
				    key.tangent == previous.tangent && key.value.components[0] == previous.value.components[0])
					continue;
				if (role != kSoundRamp || i != 1)
					return false;
			}
			if ((type == MenuValue::kString || type == MenuValue::kBool) && key.tangent != 1)
				return false;
			if (!step && key.tangent == 1 && i + 1 < count && type != MenuValue::kBool && type != MenuValue::kString)
				return false;
			if (key.tangent == 3 && (!i || i + 1 == count ||
			    (type != MenuValue::kVector && type != MenuValue::kQuaternion)))
				return false;
			if (i && type == MenuValue::kQuaternion && !(role == kSign && _format.kind == kSubOpen)) {
				for (uint j = 0; j < 4; ++j)
					if (track.keys.front().value.components[j] != key.value.components[j])
						return false;
			}
			const float v = key.value.components[0];
			// Sound Time stores normalized values even for bounds expressed in seconds.
			if (type == MenuValue::kFloat && track.property != kSoundTime &&
			    (v < low.components[0] || v > high.components[0]))
				return false;
			if ((track.property == kSoundTime && (v < 0 || v > 1)) ||
			    (track.property == kFov && (v <= 0 || v >= 180)) ||
			    (track.property == kScale && v <= 0) || (track.property == kAlpha && (v < 0 || v > 1)))
				return false;
			track.keys.push_back(key);
		}
		return true;
	}

	bool add(const Common::String &target, Track &track) {
		track.target = target;
		for (const Track &other : _timeline._tracks)
			if (other.property == track.property && target.equalsIgnoreCase(other.target))
				return false;
		_timeline._tracks.push_back(Common::move(track));
		return true;
	}

	bool blocking(Cursor &c, const Common::String &target, uint32 count) {
		const bool sign = submenu() && target.equalsIgnoreCase("ui_menu_sign_parent");
		if (transition() || (submenu() && !sign && !target.equalsIgnoreCase("cam_menu")))
			return false;
		Track contribution;
		contribution.property = kContribution;
		if ((count != 1 && count != 3) || !c.word(count) || !c.type(kFloatTrack, 1) ||
		    !c.type(kContribution, 0x02000000) || !keys(c, MenuValue::kFloat, contribution) ||
		    contribution.keys.size() != 1 || contribution.keys[0].time >= 0 || contribution.keys[0].value.components[0] != 1)
			return false;
		if (count == 1)
			return _format.kind == kMainClose;

		// Both tracks identify the same transform, distinguished by their value types.
		Track rotation, position;
		const KeyRole role = sign ? kSign : kRegular;
		rotation.property = kRotation;
		position.property = kPosition;
		if (!c.type(kQuaternionTrack, 1) || !c.type(kTransform, 0x04000100) ||
		    !keys(c, MenuValue::kQuaternion, rotation, role) || !c.type(kVectorTrack, 1) ||
		    !c.type(kTransform, 0x04000100) || !keys(c, MenuValue::kVector, position, role) ||
		    rotation.keys.size() != position.keys.size())
			return false;
		const uint n = position.keys.size();
		if (submenu()) {
			const uint signKeys = _format.kind == kSubOpen ? 6 : 3;
			if (n != (sign ? signKeys : 2))
				return false;
		} else if (n < 2 || n > 3) {
			return false;
		}
		for (uint i = 0; i < n; ++i)
			if (rotation.keys[i].time != position.keys[i].time || rotation.keys[i].tangent != position.keys[i].tangent)
				return false;
		return add(target, rotation) && add(target, position);
	}

	bool submenuTrack(Cursor &c, const Common::String &target, uint64 id, uint64 property) {
		if (!c.type(id, 1) || !c.type(property, 0x05000020))
			return false;
		Track track;
		track.property = property;
		if (id == kSingleVector || id == kCompressedVector) {
			// Compact vectors are the only channel. Leave the interval count for resource().
			if (c.remaining() <= 4)
				return false;
			const uint32 size = c.remaining() - 4;
			Diagnostic error;
			if (!track.scale.parse(c.take(size), size, id == kSingleVector, error) ||
			    track.scale.duration() > _timeline._duration)
				return false;
		} else {
			const MenuValue::Type type = id == kColorTrack ? MenuValue::kColor :
			                             id == kBoolTrack ? MenuValue::kBool : MenuValue::kFloat;
			if (!keys(c, type, track) || track.keys.empty())
				return false;
		}
		return add(target, track);
	}

	bool submenuProperties(Cursor &c, const Common::String &target, uint32 count) {
		if (transition()) {
			if (target.equalsIgnoreCase("light_menu_ambient"))
				return count == 2 && submenuTrack(c, target, kColorTrack, kLightColor) &&
				       submenuTrack(c, target, kFloatTrack, kLightIntensity);
			if (target.equalsIgnoreCase("ui_menu_content_backgroundHilight"))
				return count == 1 && submenuTrack(c, target, kFloatTrack, kAlpha);
			const bool candle = target.equalsIgnoreCase("ui_menu_candleflame01") ||
			                    target.equalsIgnoreCase("ui_menu_candleflame02") ||
			                    target.equalsIgnoreCase("ui_menu_candleflame03");
			return candle && count == 1 && submenuTrack(c, target, kCompressedVector, kRenderAxisScale);
		}
		if (target.equalsIgnoreCase("light_menu_backbutton"))
			return count == 1 && submenuTrack(c, target, kFloatTrack, kLightIntensity);
		if (target.equalsIgnoreCase("ui_menu_buttonBack")) {
			const uint64 id = _format.kind == kSubOpen ? kCompressedVector : kSingleVector;
			return count == 1 && submenuTrack(c, target, id, kNonProportionalTextScale);
		}
		const bool fade = target.equalsIgnoreCase("ui_menu_content_foreground") ||
		                  target.equalsIgnoreCase("ui_menu_monkeylogo") || target.equalsIgnoreCase("ui_menu_episodetitle");
		return fade && count == 2 && submenuTrack(c, target, kBoolTrack, kVisible) &&
		       submenuTrack(c, target, kFloatTrack, kAlpha);
	}

	bool properties(Cursor &c, const Common::String &target, uint32 count) {
		if (count > 2 || !c.word(count) || (!count && !target.equalsIgnoreCase("ui_menu_parent")))
			return false;
		if (submenu() || transition())
			return submenuProperties(c, target, count);
		for (uint i = 0; i < count; ++i) {
			Track track;
			uint64 id;
			if (!c.hash(id) || !c.word(1) || !c.hash(track.property) || !c.word(0x05000020))
				return false;
			MenuValue::Type type;
			if (id == kFloatTrack && ((track.property == kFov && target.equalsIgnoreCase("cam_menu")) ||
			    (track.property == kScale && target.hasPrefixIgnoreCase("ui_menu_item")) ||
			    (track.property == kAlpha && target.hasPrefixIgnoreCase("ui_menu_"))))
				type = MenuValue::kFloat;
			else if (id == kBoolTrack && track.property == kVisible)
				type = MenuValue::kBool;
			else if (id == kColorTrack &&
			         ((track.property == kLightColor && target.equalsIgnoreCase("light_menu_trees")) ||
			          (track.property == kBackgroundColor && target.equalsIgnoreCase("ui_menu_blocker"))))
				type = MenuValue::kColor;
			else if (id == kSoundTrack && track.property == kSoundPlay && target.equalsIgnoreCase("logic_sound"))
				type = MenuValue::kString;
			else
				return false;
			if ((count == 2 && type != (i ? MenuValue::kFloat : MenuValue::kBool)) ||
			    !keys(c, type, track) || (track.keys.empty() && type != MenuValue::kBool) || !add(target, track))
				return false;
		}
		return true;
	}

	bool sound(Cursor &c, Cursor &data, uint32 count, float length, uint index, const Common::String &ref) {
		if (count != 4 || !data.word(1) || !data.type(kFloatTrack, 4))
			return false;
		const uint64 controls[] = {kSoundTime, kContribution, kPan, kPitch};
		const uint32 flags[] = {0x01000000, 0x02000000, 0x21000000, 0x22000000};
		Track tracks[4];
		for (uint i = 0; i < 4; ++i) {
			tracks[i].property = controls[i];
			const KeyRole role = controls[i] == kContribution ? kSoundRamp : kRegular;
			if (!data.type(controls[i], flags[i]) || !keys(data, MenuValue::kFloat, tracks[i], role, length))
				return false;
		}
		// An unused sound resource still has pan and pitch keys.
		const bool active = !tracks[0].keys.empty();
		if (!data.word(active ? 1 : 0) || tracks[2].keys.size() != 1 || tracks[3].keys.size() != 1)
			return false;
		if (!active)
			return !submenu() && !transition() && tracks[1].keys.empty();
		const auto &time = tracks[0].keys;
		const auto &gain = tracks[1].keys;
		float start, end;
		if (time.size() != 2 || (gain.size() != 4 && !(transition() && gain.size() == 3)) ||
		    !c.scalar(start) || !c.scalar(end) || end <= start || fabs(end - start - length) >= 0.00001f ||
		    start != time.front().time || end != time.back().time || start != gain.front().time ||
		    time.front().value.components[0] != 0 || time.back().value.components[0] != 1 ||
		    gain.front().value.components[0] != 0 || gain.back().value.components[0] != 0)
			return false;
		// Transition effects can reach silence before their source clips finish.
		if ((transition() ? gain.back().time > end : gain.back().time != end) ||
		    !c.tags("0") || !c.word(0x3f800000))
			return false;

		Sound effect;
		effect.resource = index;
		effect.member = ref.substr(0, ref.size() - 4) + ".aud";
		effect.target = _format.soundTarget;
		effect.length = length;
		effect.pan = tracks[2].keys.front().value.components[0];
		effect.pitch = tracks[3].keys.front().value.components[0];
		effect.time.swap(tracks[0].keys);
		effect.gain.swap(tracks[1].keys);
		_timeline._sounds.push_back(Common::move(effect));
		return true;
	}

	bool resource(Cursor &c, uint index) {
		Resource &out = _resources[index];
		Common::String label, ref;
		float length;
		uint32 priority, flags, size, count;
		// The opaque eight-byte identifiers repeat. Targets refer to resource indices.
		if (!c.word(1) || !c.name(label) || !c.scalar(length) || length <= 0 ||
		    !c.read(priority) || !c.read(flags) || !c.word(0) || !c.name(ref, true) ||
		    !c.word(1) || !c.word(0) || !c.take(8) || !c.word(0) || !c.read(size))
			return false;
		const byte *p = c.take(size);
		if (!p)
			return false;
		Cursor data(p, size);
		if (!data.read(count))
			return false;
		if (flags == 0) {
			if (priority != 1 || !soundName(label) || !label.equalsIgnoreCase(ref) ||
			    !sound(c, data, count, length, index, ref))
				return false;
			out.target = _format.soundTarget;
		} else {
			if (priority != 100000 || !ref.empty() || length != (label.equalsIgnoreCase("ui_menu.scene") ? 1 : 2))
				return false;
			if (flags == 16 && label.hasSuffixIgnoreCase(" blocking")) {
				out.target = label.substr(0, label.size() - strlen(" blocking"));
				if ((!out.target.equalsIgnoreCase("cam_menu") && !out.target.hasPrefixIgnoreCase("ui_menu_")) ||
				    !blocking(data, out.target, count))
					return false;
			} else if (flags == 8) {
				out.target = label;
				if (!properties(data, out.target, count))
					return false;
			} else {
				return false;
			}
			if (!data.word(0))
				return false;
		}
		const byte *tags = c.take(8);
		if (!data.done() || !tags)
			return false;
		if (flags == 0) {
			if (memcmp(tags, "00100100", 8) && memcmp(tags, "00101100", 8))
				return false;
		} else if (memcmp(tags, "00110100", 8) && memcmp(tags, "00111100", 8)) {
			return false;
		}
		return c.word(1) && c.word(4) && c.word(0) && c.word(8) && c.word(0, 3);
	}
};

bool MenuTimeline::parse(const ChoreDefinition &chore, Diagnostic &error) {
	error.clear();
	const Common::String &name = chore.filename;
	const MenuFormat *format = nullptr;
	for (const MenuFormat &candidate : kMenus) {
		if (name.size() == strlen(candidate.filename) && name.equalsIgnoreCase(candidate.filename)) {
			format = &candidate;
			break;
		}
	}
	if (!format)
		return fail(error, name, "Expected a menu animation chore");

	MenuTimeline parsed;
	Reader reader(parsed, *format);
	Cursor c(chore.bytes.data(), chore.bytes.size());
	if (chore.bytes.size() > 1024 * 1024 || !reader.header(c))
		return fail(error, name, "Invalid menu chore header");
	if (!reader.resources(c))
		return fail(error, name, "Unsupported menu animation resource");
	if (!reader.targets(c))
		return fail(error, name, "Invalid menu chore targets or trailing data");
	*this = Common::move(parsed);
	return true;
}

bool MenuTimeline::sample(const Common::String &target, uint64 property, float seconds, MenuValue &out) const {
	if ((timeBits(seconds) & 0x7f800000) == 0x7f800000)
		return false;
	for (const Track &track : _tracks) {
		if (track.property != property || target.size() != track.target.size() ||
		    !track.target.equalsIgnoreCase(target))
			continue;
		if (property == kRenderAxisScale || property == kNonProportionalTextScale) {
			SceneInlineVector scale;
			if (!track.scale.sample(seconds, scale))
				return false;
			out = MenuValue();
			out.type = MenuValue::kVector;
			out.components[0] = scale.x;
			out.components[1] = scale.y;
			out.components[2] = scale.z;
			return true;
		}

		const Common::Array<Key> &keys = track.keys;
		if (keys.empty())
			return false;
		uint i = 0;
		while (i + 1 < keys.size() && seconds >= keys[i + 1].time)
			++i;
		const Key &a = keys[i];
		out = a.value;
		if (seconds <= a.time || i + 1 == keys.size() || a.tangent == 1)
			return true;

		const Key &b = keys[i + 1];
		const float u = (seconds - a.time) / (b.time - a.time);
		if (out.type == MenuValue::kQuaternion) {
			const float *x = a.value.components, *y = b.value.components;
			if (!memcmp(x, y, sizeof(out.components)))
				return true;
			// Adjacent sign poses can use opposite signs for the same orientation.
			const Math::Quaternion from(x[0], x[1], x[2], x[3]), to(y[0], y[1], y[2], y[3]);
			Math::Quaternion q = from.slerpQuat(to, u);
			q.normalize();
			out.components[0] = q.x();
			out.components[1] = q.y();
			out.components[2] = q.z();
			out.components[3] = q.w();
			return true;
		}
		// Cubic Hermite tangents are in value units per segment, even for unevenly spaced keys.
		for (uint j = 0; j < 4; ++j) {
			const float x = a.value.components[j], y = b.value.components[j];
			const float delta = y - x;
			float start = a.tangent == 4 ? 0 : delta;
			float end = b.tangent == 4 ? 0 : delta;
			if (a.tangent == 3)
				start = (y - keys[i - 1].value.components[j]) * 0.5f;
			if (b.tangent == 3)
				end = (keys[i + 2].value.components[j] - x) * 0.5f;
			out.components[j] = hermite(x, delta, start, end, u);
		}
		return true;
	}
	return false;
}

float MenuTimeline::sampleControl(const Common::Array<Key> &keys, float seconds) {
	uint i = 0;
	while (i + 1 < keys.size() && seconds >= keys[i + 1].time)
		++i;
	const Key &key = keys[i];
	if (seconds <= key.time || i + 1 == keys.size())
		return key.value.components[0];
	// Even normal timestamps can differ by a subnormal float.
	const Key &next = keys[i + 1];
	const double start = key.time;
	const float u = (float)((seconds - start) / (next.time - start));
	const float x = key.value.components[0];
	const float delta = next.value.components[0] - x;
	return hermite(x, delta, key.tangent == 4 ? 0 : delta, next.tangent == 4 ? 0 : delta, u);
}

void MenuTimeline::collectChanges(const Common::String &target, uint64 property, float previous, float seconds,
                                  Common::Array<MenuValue> &out) const {
	out.clear();
	const uint32 from = timeBits(previous), to = timeBits(seconds);
	if (property != kSoundPlay || (from & 0x7f800000U) == 0x7f800000U || (to & 0x7f800000U) == 0x7f800000U ||
	    (from > 0x80000000U && previous != -1) || to > 0x80000000U || previous >= seconds)
		return;
	for (const Track &track : _tracks) {
		if (track.property != property || target.size() != track.target.size() || !track.target.equalsIgnoreCase(target))
			continue;
		// sample() holds the first key even before its authored time.
		const auto &keys = track.keys;
		if (previous == -1)
			out.push_back(keys.front().value);
		for (uint i = 1; i < keys.size() && keys[i].time <= seconds; ++i) {
			if (keys[i].time > previous && keys[i].value.string != keys[i - 1].value.string)
				out.push_back(keys[i].value);
		}
		return;
	}
}

bool MenuTimeline::sampleSounds(float seconds, Common::Array<CinematicCue> &out) const {
	const uint32 bits = timeBits(seconds);
	if (!_duration || (bits & 0x7f800000U) == 0x7f800000U)
		return false;
	out.clear();
	// The chore bounds playback, but the cue retains its full source interval.
	if (bits > 0x80000000U || seconds >= _duration)
		return true;
	for (uint i = 0; i < _sounds.size(); ++i) {
		const Sound &sound = _sounds[i];
		const float start = sound.time.front().time;
		const float end = sound.time.back().time;
		if (seconds < start || seconds >= end)
			continue;
		CinematicCue cue;
		cue.type = CinematicCue::kSFX;
		cue.id = i + 1;
		cue.resource = sound.resource;
		cue.member = sound.member;
		cue.target = sound.target;
		cue.start = start;
		cue.end = end;
		const float normalized = sampleControl(sound.time, seconds);
		cue.elapsed = CLIP(normalized, 0.0f, 1.0f) * sound.length;
		cue.gain = CLIP(sampleControl(sound.gain, seconds), 0.0f, 1.0f);
		cue.pan = sound.pan;
		cue.pitch = sound.pitch;
		out.push_back(Common::move(cue));
	}
	return true;
}

} // End of namespace Telltale
