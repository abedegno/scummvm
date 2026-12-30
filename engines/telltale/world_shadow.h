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

#ifndef TELLTALE_WORLD_SHADOW_H
#define TELLTALE_WORLD_SHADOW_H

#include "telltale/agent_pose.h"
#include "telltale/world_mesh.h"

namespace Telltale {

class Cinematic;

class WorldShadow {
	struct Shape {
		WorldMesh mesh;
		Math::Vector3d offset;
		bool visible = true;

		bool prepare(const PropertySet &props);
	};

public:
	using Cache = Common::HashMap<Common::String, Common::SharedPtr<const Shape>, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>;

	// Share one cache across the actors in a single scene load.
	bool load(const ResourceStore &store, const Common::String &actor, const PropertySet *props, Cache &cache, Diagnostic &error);
	bool empty() const { return !_shape; }
	bool sample(const Cinematic *clip, float seconds, const AgentPose &body, AgentPose &out) const;
	// Valid after a successful sample. Positions are already scaled.
	const WorldMesh &mesh() const { return _shape->mesh; }

private:
	friend struct WorldShadowTestAccess;
	Common::SharedPtr<const Shape> _shape;
	Common::String _target;
};

} // End of namespace Telltale

#endif
