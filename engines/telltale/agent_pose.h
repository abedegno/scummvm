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

#ifndef TELLTALE_AGENT_POSE_H
#define TELLTALE_AGENT_POSE_H

#include "math/quat.h"
#include "math/vector3d.h"

namespace Telltale {

struct AgentPose {
	Math::Vector3d position;
	Math::Quaternion rotation;
};

// Optional, frame-local motion for resolving a rendered agent or camera.
// The simulation retains the original scene-space blocking and attachments.
class PoseSource {
public:
	virtual ~PoseSource() {}
	// A nested clip can temporarily bind a target to a different actor.
	virtual bool attachment(uint agent, int &parent, uint64 &joint) const { return false; }
	virtual void local(uint agent, AgentPose &pose) const = 0;
	virtual bool joint(uint agent, uint64 symbol, AgentPose &pose) const = 0;
};

} // End of namespace Telltale

#endif
