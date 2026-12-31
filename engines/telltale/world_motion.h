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


#ifndef TELLTALE_WORLD_MOTION_H
#define TELLTALE_WORLD_MOTION_H

#include "telltale/acting_style.h"
#include "telltale/lip_sync.h"
#include "telltale/idle_clock.h"
#include "telltale/skeletal_pose.h"

namespace Telltale {

class ScriptScheduler;
struct CinematicCue;
struct WorldTexture;

// Per-scene index of the animation members used by the current scene. All
// frame state is derived from script clocks, including after a replay.
class WorldMotion : public PoseSource {
public:
	bool load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error);
	bool extend(const ScriptScheduler &scheduler, Diagnostic &error);
	bool bind(uint agent, const WorldMesh &mesh, Diagnostic &error);
	bool sample(const ScriptScheduler &scheduler, Diagnostic &error);
	uint agentCount() const { return _agents.size(); }
	bool skin(uint agent, const WorldMesh &mesh, Common::Array<WorldVertex> &vertices, Diagnostic &error) const;

	bool texture(uint agent, uint64 source, WorldTexture &out) const;
	bool value(uint agent, uint64 key, MenuValue &out, float *coverage = nullptr) const;
	Math::Vector3d vector(uint agent, uint64 key, const Math::Vector3d &fallback) const;
	float scalar(uint agent, uint64 key, float fallback) const;
	bool visible(uint agent, bool fallback) const;

	bool attachment(uint agent, int &parent, uint64 &joint) const override;
	void local(uint agent, AgentPose &pose) const override;
	bool joint(uint agent, uint64 symbol, AgentPose &pose) const override;

private:
	friend struct WorldMotionTestAccess;
	struct Layer {
		const AnimationClip *clip = nullptr;
		const Cinematic *blocking = nullptr;
		uint resource = 0;
		const ByteBuffer *source = nullptr;
		const Common::Array<CinematicWeight> *weights = nullptr;
		float time = 0, contribution = 1;
		int32 priority = 0;
	};
	struct Aim {
		const CinematicResource *resource;
		uint agent;
		float amount;
		int32 priority;
		Math::Vector3d point;
	};
	struct Track {
		const Cinematic *clip;
		uint target;
		float seconds, contribution;
		int32 priority;
	};
	struct Speech {
		LipSync lips;
		Common::String animation, table;
	};
	struct State {
		Common::Array<Track> tracks;
		Common::String name, mesh, skeleton, styleTable;
		SkeletalPose pose;
		Speech speech[2];
		uint recent = 0;
		Common::Array<Layer> layers;
		AgentPose root;
		Math::Vector3d axisScale;
		float axisWeight = 0;
		float rootWeight = 0, fov = 0;
		int parent = -1;
		const CinematicTarget *attachment = nullptr;
		int32 parentPriority = 0;
		uint64 parentJoint = 0;
		int8 visible = -1;
		bool bound = false;
	};
	struct Animation {
		AnimationClip clip;
		ByteBuffer source;
	};

	bool missingLayer(Diagnostic &error);
	Animation *animation(const Common::String &name, Diagnostic &error);
	Cinematic *timeline(const Common::String &name, Diagnostic &error);
	static bool holdIdlePose(const CinematicResource &resource, float time, float length);
	bool add(uint agent, const Cinematic &clip, uint target, float time, float contribution,
            int32 priority, uint depth, Diagnostic &error, bool terminalPoseOnly = false);
	bool acting(uint agent, const Cinematic &clip, uint target, float time, Diagnostic &error);
	bool idle(uint agent, const PropertySet &props, uint64 key, float time, Diagnostic &error,
	          const IdleClock &clock = IdleClock());
	bool idleClip(uint agent, const Common::String &file, float time, int priority, Diagnostic &error,
	              const IdleClock &clock = IdleClock());
	uint findAgent(const Common::String &name) const;
	bool aim(const ScriptScheduler &scheduler, Diagnostic &error);
	bool apply(State &state, Diagnostic &error);
	bool speak(uint agent, const PropertySet &props, const CinematicCue &cue, Diagnostic &error,
	           const LipTrack *inlineLips = nullptr, float weight = 1);

	const ResourceStore *_store = nullptr;
	uint _scene = 0;
	uint _bytes = 0, _work = 0;
	Common::Array<State> _agents;
	Common::Array<Aim> _aims;
	Common::HashMap<Common::String, bool, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _missingLayers;
	Common::HashMap<Common::String, ActingStyle, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _styles;
	Common::HashMap<Common::String, Animation, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _animations;
	Common::HashMap<Common::String, Cinematic, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _timelines;
};

} // End of namespace Telltale

#endif
