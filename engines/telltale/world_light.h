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


#ifndef TELLTALE_WORLD_LIGHT_H
#define TELLTALE_WORLD_LIGHT_H

#include "telltale/agent_pose.h"
#include "telltale/diagnostic.h"

namespace Telltale {

class ScriptScheduler;
class WorldMotion;

struct WorldLight {
	bool directional = false;
	Math::Vector3d origin, color;
	float minimum = 0, maximum = 0;
};

struct WorldLightGroup {
	Math::Vector3d ambient = Math::Vector3d(0, 0, 0);
	Common::Array<WorldLight> lights;

	Math::Vector3d shade(const Math::Vector3d &position, const Math::Vector3d &normal, bool mapped = false) const;
};

class WorldLighting {
public:
	bool load(const ScriptScheduler &scheduler, uint scene, Diagnostic &error);
	bool sample(const ScriptScheduler &scheduler, const WorldMotion &motion, const AgentPose &camera, Diagnostic &error);
	const WorldLightGroup *group(const Common::String &name) const;

private:
	friend struct WorldMotionTestAccess;
	struct Source {
		uint agent = 0;
		int type = 0;
		Common::Array<uint> groups;
		Math::Vector3d color;
		float intensity = 1, minimum = 0, maximum = 0;
	};
	uint _scene = 0, _sceneAgent = 0xffffffff;
	Common::Array<Source> _sources;
	Common::Array<Common::String> _names;
	Common::Array<WorldLightGroup> _groups;
};

} // End of namespace Telltale

#endif
