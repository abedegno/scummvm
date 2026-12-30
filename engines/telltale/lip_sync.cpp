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
#include "telltale/cinematic_sound.h"
#include "telltale/lip_sync.h"
#include "telltale/preferences.h"

namespace Telltale {
namespace {

struct Descriptor {
	uint64 type;
	uint32 version;
};

const Descriptor kTableTypes[] = {
	{0x18b7a88b80875cbeULL, 0xc7a95615}, {0x004f023463d89fb0ULL, 0x8472f3d3},
	{0x998e73c393f6a122ULL, 0xb893573c}, {0xa5b4e0529a022754ULL, 0xe1bc3af9}
};

// The same symbols, in this order, occur in every Chapter 1 table.
const char *const kPhones[] = {"aa", "default", "ee", "fv", "i", "ll", "mm", "nn", "o", "sh", "th", "u"};
const uint kDefault = 1;

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "lip_sync";
	error.resource = name;
	error.detail = detail;
	return false;
}

bool filename(const Common::String &name, const char *suffix) {
	return name.size() > strlen(suffix) && name.size() <= 255 && name.hasSuffixIgnoreCase(suffix) &&
	       Internal::isAsciiResourceName(name.substr(0, name.size() - strlen(suffix)));
}

uint64 phoneId(uint i) {
	return Preferences::hash(kPhones[i], strlen(kPhones[i]));
}

class Cursor {
public:
	explicit Cursor(const ByteBuffer &data) : _next(data.data()), _left(data.size()) {}

	uint remaining() const { return _left; }

	const byte *take(uint n) {
		if (n > _left)
			return nullptr;
		const byte *p = _next;
		_next += n;
		_left -= n;
		return p;
	}

	bool descriptors(const Descriptor *types, uint count) {
		const byte *p = take(8 + 12 * count);
		if (!p || memcmp(p, "ERTM", 4) || READ_LE_UINT32(p + 4) != count)
			return false;
		p += 8;
		for (uint i = 0; i < count; ++i, p += 12)
			if (READ_LE_UINT64(p) != types[i].type || READ_LE_UINT32(p + 8) != types[i].version)
				return false;
		return true;
	}

	bool symbol(uint64 value) {
		const byte *p = take(8);
		return p && READ_LE_UINT64(p) == value;
	}

	bool word(uint32 value) {
		const byte *p = take(4);
		return p && READ_LE_UINT32(p) == value;
	}

	bool name(Common::String &out) {
		const byte *p = take(4);
		if (!p)
			return false;
		const uint32 len = READ_LE_UINT32(p);
		if (len > 255 || !(p = take(len)))
			return false;
		for (uint i = 0; i < len; ++i)
			if (p[i] < 32 || p[i] > 126)
				return false;
		out = Common::String((const char *)p, len);
		return true;
	}

private:
	const byte *_next;
	uint _left;
};

bool readTable(const ByteBuffer &data, const Common::String &name, Common::String *members) {
	Cursor c(data);
	Common::String table;
	if (!c.descriptors(kTableTypes, ARRAYSIZE(kTableTypes)) || !c.name(table) ||
	    !table.equalsIgnoreCase(name) || !c.word(ARRAYSIZE(kPhones)))
		return false;
	for (uint i = 0; i < ARRAYSIZE(kPhones); ++i) {
		if (!c.symbol(phoneId(i)) || !c.name(members[i]) || !c.symbol(0))
			return false;
		// An expression table can explicitly leave its final U slot unbound.
		if (members[i].empty() && i + 1 == ARRAYSIZE(kPhones))
			continue;
		if (!filename(members[i], ".anm"))
			return false;
	}
	return !c.remaining();
}

bool number(const byte *p, float &value, float limit) {
	const uint32 bits = READ_LE_UINT32(p);
	if (bits >= 0x7f800000 || (bits && bits < 0x00800000))
		return false;
	value = READ_LE_FLOAT32(p);
	return value <= limit;
}

uint frameNumber(float time) {
	return uint(time * 30 + 0.5f);
}

bool frameTime(const byte *p, float &time, float limit, uint rate = 30) {
	if (!p || !number(p, time, limit))
		return false;
	const uint frame = uint(time * rate + 0.5f);
	return frame ? fabs(double(frame) / rate - time) < 0.000002 : time == 0;
}

using Pose = Common::Array<AnimationPose>;

bool loadPose(const ResourceStore &store, const Common::String &name, Pose &out, Diagnostic &error) {
	Common::String archive;
	ByteBuffer data;
	AnimationClip clip;
	if (!store.read(Common::Path(name), data, archive, error, 4096) || !clip.parse(data, name, error))
		return false;
	if (READ_LE_UINT32(data.data() + 4) != 3 || clip.frames() > 2 || clip.channels().size() > 32)
		return fail(error, name, "Expected a one- or two-frame phoneme pose");
	for (const auto &channel : clip.channels())
		if (!channel.staticTranslation)
			return fail(error, name, "Animated phoneme translation");

	Pose end;
	if (!clip.sampleAll(data, 0, out) || !clip.sampleAll(data, clip.duration(), end))
		return fail(error, name, "Cannot sample phoneme pose");
	for (uint i = 0; i < out.size(); ++i) {
		const auto &v = out[i].position;
		const auto &a = out[i].rotation;
		const auto &b = end[i].rotation;
		// The two packed rotation samples agree to within quantization.
		if (fabsf(v.x) > 1024 || fabsf(v.y) > 1024 || fabsf(v.z) > 1024 ||
		    fabsf(a.x - b.x) + fabsf(a.y - b.y) + fabsf(a.z - b.z) + fabsf(a.w - b.w) > 0.003f)
			return fail(error, name, "Invalid phoneme transform");
	}
	return true;
}

// Packed rotations precede static ones, so the channel order can differ
// across poses for the same face. Align both joints and quaternion signs.
bool alignPose(const Pose &base, Pose &pose) {
	if (pose.size() != base.size())
		return false;
	for (uint i = 0; i < base.size(); ++i) {
		uint j = i;
		while (j < pose.size() && pose[j].joint != base[i].joint)
			++j;
		if (j == pose.size())
			return false;
		SWAP(pose[i], pose[j]);
		const auto &a = base[i].rotation;
		auto &q = pose[i].rotation;
		if (a.x * q.x + a.y * q.y + a.z * q.z + a.w * q.w < 0) {
			q.x = -q.x;
			q.y = -q.y;
			q.z = -q.z;
			q.w = -q.w;
		}
	}
	return true;
}

} // End of anonymous namespace

bool LipTrack::readAnimation(const byte *data, uint size, float duration) {
	// Standalone phoneme tracks carry two neutral defaults. The last
	// attack starts at the authored duration, even if its release is later.
	if (size < 52)
		return false;
	for (uint i = 0; i < 2; ++i, data += 24) {
		if (READ_LE_UINT64(data) != kNeutral || READ_LE_UINT64(data + 8) ||
		    READ_LE_UINT32(data + 16) || READ_LE_UINT32(data + 20) != 0x3f800000)
			return false;
	}
	const uint32 count = READ_LE_UINT32(data);
	return count && count <= kMaxKeys && size - 52 == count * kKeyBytes &&
	       readKeys(data + 4, size - 52, duration, false) &&
	       !_keys.front().time && _keys.back().time == duration;
}

bool LipTrack::read(const byte *data, uint size, float duration) {
	return readKeys(data, size, duration, true);
}

bool LipTrack::readKeys(const byte *data, uint size, float duration, bool embedded) {
	if (!data || !size || size % kKeyBytes || size / kKeyBytes > kMaxKeys)
		return false;
	Common::Array<Key> keys;
	keys.reserve(size / kKeyBytes);
	float end = 0, previous = -120;
	bool stepped = false;
	for (uint i = 0; i < size / kKeyBytes; ++i) {
		const byte *p = data + i * kKeyBytes;
		Key key;
		float hold;
		// The editor offsets each voice clip on the scene clock. A cut
		// may leave keys before zero and two clips may start together.
		// Edits to the envelope may fall on half frames. Standalone
		// speech still uses the original 30 Hz grid.
		const uint rate = embedded ? 60 : 30;
		if (embedded) {
			const uint32 bits = READ_LE_UINT32(p) & 0x7fffffff;
			if (bits >= 0x7f800000 || (bits && bits < 0x00800000))
				return false;
			key.time = READ_LE_FLOAT32(p);
			if (key.time < -120 || key.time > MIN(duration, 86400.0f))
				return false;
		} else if (!frameTime(p, key.time, MIN(duration, 86400.0f))) {
			return false;
		}
		if (p[4] != '1' || READ_LE_UINT32(p + 5) != 1 ||
		    !frameTime(p + 17, key.attack, 3, rate) || !frameTime(p + 21, hold, 3, rate) ||
		    !frameTime(p + 25, key.release, 3, rate) || !number(p + 29, key.gain, 1) ||
		    !key.gain || key.time < previous)
			return false;
		// Standalone speech permits simultaneous keys on its first frame.
		if (i && !embedded && key.time != keys.front().time && frameNumber(key.time) <= frameNumber(previous))
			return false;
		previous = key.time;
		const uint64 id = READ_LE_UINT64(p + 9);
		// A cut can leave a zero-length marker or a key with the same
		// neutral symbol as the channel defaults. Neither is a pose.
		if (embedded && (id == 0x428b155b4eaf1e00ULL || id == kNeutral) &&
		    !key.attack && !hold && !key.release && key.gain == 1)
			continue;
		// A standalone sequence with no envelopes holds each phoneme
		// at its keyed weight until the next switch. Mixing the two
		// encodings would leave the end of a step ambiguous.
		if (!i && !embedded)
			stepped = !key.attack && !hold && !key.release;
		if (stepped) {
			if (key.attack || hold || key.release || (i && key.time <= keys.back().time))
				return false;
			if (i)
				keys.back().end = key.time;
		} else if (!key.attack || !key.release) {
			return false;
		}
		if (embedded && id == kNeutral)
			continue;
		// Round once to the same precision as the source clock.
		key.end = (float)((double)key.time + key.attack + hold + key.release);
		key.phone = 0;
		while (key.phone < ARRAYSIZE(kPhones) && phoneId(key.phone) != id)
			++key.phone;
		if (key.phone == ARRAYSIZE(kPhones))
			return false;
		keys.push_back(key);
		end = MAX(end, key.end);
	}
	if (stepped && (keys.size() < 2 || keys.back().phone != kDefault))
		return false;
	_end = end;
	_keys.swap(keys);
	return true;
}

bool LipSync::load(const ResourceStore &store, const CinematicCue &cue, Diagnostic &error) {
	error.clear();
	const Common::String expected = Common::String::format("%u.anm", cue.language);
	if (cue.type != CinematicCue::kSpeech || !cue.language || cue.language == 0xffffffff ||
	    cue.animation.size() != expected.size() || !cue.animation.equalsIgnoreCase(expected) ||
	    !filename(cue.phonemeTable, ".ptable"))
		return fail(error, cue.animation, "Expected a numeric speech cue and actor phoneme table");
	const Common::String &table = cue.phonemeTable;

	AnimationClip next;
	ByteBuffer data;
	Common::String archive;
	if (!store.read(Common::Path(cue.animation), data, archive, error, 16384))
		return false;
	if (!next.parse(data, cue.animation, error) || next.lips().empty())
		return fail(error, cue.animation, "Invalid speech animation");
	if (!loadTable(store, table, error))
		return false;
	_track = next.lips();
	return true;
}

bool LipSync::loadTable(const ResourceStore &store, const Common::String &table, Diagnostic &error) {
	error.clear();
	if (!filename(table, ".ptable"))
		return fail(error, table, "Invalid phoneme table name");
	Common::String members[ARRAYSIZE(kPhones)], archive;
	ByteBuffer data;
	if (!store.read(Common::Path(table), data, archive, error, 4096))
		return false;
	if (!readTable(data, table, members))
		return fail(error, table, "Invalid phoneme table");

	Common::Array<Pose> poses(ARRAYSIZE(kPhones));
	Pose &base = poses[kDefault];
	if (!loadPose(store, members[kDefault], base, error))
		return false;
	for (uint i = 0; i < ARRAYSIZE(kPhones); ++i) {
		if (i == kDefault || members[i].empty())
			continue;
		Pose &pose = poses[i];
		if (!loadPose(store, members[i], pose, error))
			return false;
		if (!alignPose(base, pose))
			return fail(error, members[i], "Inconsistent phoneme joints");
	}
	_track = LipTrack();
	_poses.swap(poses);
	return true;
}

bool LipSync::sample(float seconds, Pose &out, Diagnostic &error) const {
	return sample(_track, seconds, out, error);
}

bool LipSync::sample(const LipTrack &track, float seconds, Pose &out, Diagnostic &error) const {
	error.clear();
	uint32 raw;
	memcpy(&raw, &seconds, sizeof(raw));
	const volatile uint32 bits = raw;
	if (track._keys.empty() || _poses.empty() || (bits & 0x7f800000) == 0x7f800000)
		return fail(error, "", "Expected a loaded speech track and finite source time");

	// The last key starts at the clip's declared duration. Its hold and
	// release still contribute while the associated speech cue is active.
	float weights[ARRAYSIZE(kPhones)] = {};
	float sum = 0;
	for (const auto &key : track._keys) {
		if (seconds < key.time)
			break;
		if (seconds >= key.end || _poses[key.phone].empty())
			continue;
		float weight = key.gain;
		if (key.attack) {
			const float rise = (seconds - key.time) / key.attack;
			const float fall = (key.end - seconds) / key.release;
			weight *= MIN(1.0f, MIN(rise, fall));
		}
		weights[key.phone] += weight;
		sum += weight;
	}
	if (!sum) {
		out.clear();
		return true;
	}
	// Fill unused weight from the authored default. Overlapping keys
	// above unity contribute proportionally, independent of their order.
	if (sum < 1)
		weights[kDefault] += 1 - sum;
	const Pose &base = _poses[kDefault];
	Pose result(base.size());
	for (uint i = 0; i < ARRAYSIZE(kPhones); ++i) {
		if (!weights[i])
			continue;
		const float w = weights[i] / MAX(sum, 1.0f);
		for (uint j = 0; j < base.size(); ++j) {
			const auto &src = _poses[i][j];
			auto &dst = result[j];
			dst.joint = src.joint;
			dst.position.x += w * src.position.x;
			dst.position.y += w * src.position.y;
			dst.position.z += w * src.position.z;
			dst.rotation.x += w * src.rotation.x;
			dst.rotation.y += w * src.rotation.y;
			dst.rotation.z += w * src.rotation.z;
			dst.rotation.w += w * src.rotation.w;
		}
	}
	for (auto &pose : result) {
		auto &q = pose.rotation;
		const float norm = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
		if (norm < 0.000001f)
			return fail(error, "", "Degenerate phoneme rotation");
		const float scale = 1 / sqrtf(norm);
		q.x *= scale;
		q.y *= scale;
		q.z *= scale;
		q.w *= scale;
	}
	out.swap(result);
	return true;
}

} // End of namespace Telltale
