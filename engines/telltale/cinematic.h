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

#ifndef TELLTALE_CINEMATIC_H
#define TELLTALE_CINEMATIC_H

#include "telltale/lip_sync.h"
#include "telltale/menu_timeline.h"

namespace Telltale {

struct CinematicInterval {
	float start = 0;
	float end = 0;
	float offset = 0;
	// Derived from a stepped Time reset inside this interval.
	bool looping = false;
};

struct CinematicKey {
	float time = 0;
	uint32 tangent = 0;
	MenuValue value;
};

struct CinematicChannel {
	static const uint64 kTime = 0x4bd6a30fa6dcd355ULL;
	static const uint64 kIdle = 0x1a23907d9f49150bULL;
	static const uint64 kIdleFace = 0x066fa99e785587beULL;
	static const uint64 kLayer = 0xbbf9e1833857e778ULL;
	static const uint64 kMesh = 0x7adb4e5a5b3636aaULL;
	static const uint64 kSoundPlay = 0xa2cdf1ec99eef414ULL;
	static const uint64 kScriptCommand = 0x2f4f663b9716866eULL;
	uint64 type = 0;
	uint64 property = 0;
	uint32 flags = 0;
	Common::Array<CinematicKey> keys;
	VectorTrack scale;
};

struct CinematicWeight {
	Common::String name;
	float value = 0;
};

struct CinematicResource {
	enum Type { kInline, kAnimation, kChore, kSound, kLanguage, kTexture, kProcedural };
	Type type = kInline;
	Common::String name, reference;
	LipTrack lips;
	Common::String module, lookAt;
	SceneInlineVector lookAtOffset;
	// Omitted joints inherit the module defaults. A target joint can be explicitly cleared.
	Common::String lookAtSourceJoint, lookAtTargetJoint;
	bool hasLookAtTargetJoint = false;
	Common::Array<float> lookAtParameters; // Empty or six authored limits in file order.
	Common::Array<CinematicWeight> weights;
	float duration = 0;
	int32 priority = 0;
	uint32 flags = 0;
	Common::Array<CinematicChannel> channels;
	Common::Array<CinematicInterval> intervals;
};

struct CinematicTarget {
	Common::String name, parent, joint;
	// Some nested actions place the enclosing blocking track in the
	// coordinate system of a scene agent with no tracks in this clip.
	bool sceneAnchor = false;
	Common::Array<uint32> resources;
	SceneInlineVector offset;
	SceneInlineQuaternion rotation;
};

class Cinematic {
public:
	bool parse(const ChoreDefinition &chore, Diagnostic &error);
	float duration() const { return _duration; }
	uint32 renderDelay() const { return _renderDelay; }
	const Common::String &scene() const { return _scene; }
	const Common::Array<CinematicResource> &resources() const { return _resources; }
	const Common::Array<CinematicTarget> &targets() const { return _targets; }
	// Returns the single full-strength nonlooping animation that spans this
	// default-target chore and outlasts it, when the authored shape is safe to hold.
	const CinematicResource *heldAnimation() const;
	// An animation which reaches the end of its containing chore can supply the
	// actor's last pose until a later pose controller takes over.
	bool terminalAnimation(uint index) const;
	// Returns the last time at which a terminal animation has full contribution.
	bool terminalPoseTime(uint index, float &seconds) const;
	bool targetHasPose(uint target) const;
	Cinematic terminalPoseSnapshot(uint target) const;

	// Target properties hold their first and last keys. Clip controls are resource-specific.
	bool sample(const Common::String &target, uint64 key, float seconds, MenuValue &out) const;
	// True only when one authored target channel holds the same typed value at every key.
	bool constantTargetChannel(const Common::String &target, uint64 key, MenuValue::Type type, MenuValue &out) const;
	// Original stepped key and start time for animation handles and acting styles.
	const CinematicKey *heldKey(uint target, uint64 property, float seconds) const;
	bool sampleResource(uint index, uint64 key, float seconds, MenuValue &out) const;
	// A texture can have several keyed controls with the same property. Select one by CinematicChannel::flags.
	bool sampleTexture(uint index, uint32 flags, float seconds, MenuValue &out) const;
	bool activeCamera(float seconds, Common::String &name) const;
	bool texture(const Common::String &target, uint64 source, float seconds, Common::String &name) const;

	// Explicit intervals are half-open. The normalized Time channel includes authored repeats.
	const CinematicInterval *activeInterval(uint index, float seconds) const;
	bool localTime(uint index, float seconds, float &out) const;

private:
	friend struct CinematicTestAccess;
	friend struct ScriptSchedulerTestAccess;
	const CinematicTarget *findTarget(const Common::String &name) const;

	Common::String _scene;
	int _cameraResource = -1;
	float _duration = 0;
	uint32 _renderDelay = 0;
	Common::Array<CinematicResource> _resources;
	Common::Array<CinematicTarget> _targets;
};

} // End of namespace Telltale

#endif
