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


#ifndef TELLTALE_SKELETAL_POSE_H
#define TELLTALE_SKELETAL_POSE_H

#include "telltale/agent_pose.h"
#include "telltale/animation.h"
#include "telltale/cinematic.h"
#include "telltale/skeleton.h"
#include "telltale/world_mesh.h"

namespace Telltale {

class SkeletalPose {
public:
	// Call once before binding. A vertex shared by different palettes needs
	// one copy for each distinct set of contributing joints.
	static bool splitPalettes(WorldMesh &mesh, Diagnostic &error);

	bool load(const ResourceStore &store, const Common::String &skeletonFile, const WorldMesh &mesh, Diagnostic &error);
	// Attachments can use a skeleton without renderable geometry.
	bool load(const ResourceStore &store, const Common::String &skeletonFile, Diagnostic &error);
	bool bind(const Skeleton &skeleton, const WorldMesh &mesh, Diagnostic &error);

	// Reset to the bind pose, apply layers in priority order, then finish
	// before reading joint transforms or deforming the original mesh.
	void reset();
	// Shared gesture layers can target a different variant of the rig.
	enum LayerBinding { kRequireMatch, kSharedLayer };
	bool apply(const Common::Array<AnimationPose> &poses, float contribution,
	           const Common::Array<CinematicWeight> &weights, Diagnostic &error, LayerBinding binding = kRequireMatch);
	bool finish(Diagnostic &error);

	// After finish(), aim at an actor-space point. Apply the head before
	// the eyes. Empty source and limits inherit the module defaults.
	// Missing or unsupported joints leave the finished pose unchanged.
	bool lookAt(const Common::String &sourceJoint, const Math::Vector3d &target,
	            const Common::Array<float> &parameters, float contribution, Diagnostic &error);

	// Results are relative to the actor, before its scene transform.
	float jointWeight(uint64 id, const Common::Array<CinematicWeight> &weights) const;
	bool joint(uint64 id, AgentPose &out) const;
	bool skin(const WorldMesh &mesh, Common::Array<WorldVertex> &out, Diagnostic &error) const;

private:
	struct Bone {
		uint64 id = 0;
		int parent = -1;
		Math::Vector3d scale;
		AgentPose rest, bind, local, global;
		Common::Array<SkeletonGroup> groups;
		float weight(const Common::Array<CinematicWeight> &weights) const;
	};

	struct Binding {
		byte joints[3] = {};
	};

	int findJoint(uint64 id) const;
	bool buildSkeleton(const Skeleton &skeleton, Diagnostic &error);
	bool bindMesh(const WorldMesh &mesh, Diagnostic &error);
	Common::Array<Bone> _bones;
	Common::Array<Binding> _bindings;
	Common::String _meshName;
	bool _ready = false;
};

} // End of namespace Telltale

#endif
