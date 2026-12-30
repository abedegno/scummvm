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

#ifndef TELLTALE_SKELETON_H
#define TELLTALE_SKELETON_H

#include "telltale/diagnostic.h"

namespace Telltale {

struct SkeletonGroup {
	Common::String name;
	float weight = 0;
};

struct SkeletonJoint {
	uint64 name = 0;
	uint64 parent = 0;
	int32 parentIndex = -1;
	// Retain the authored values in wire order. Pose evaluation is separate.
	float components[23] = {};
	Common::Array<SkeletonGroup> groups;
};

struct Skeleton {
	Common::Array<SkeletonJoint> joints;
};

class SkeletonReader {
public:
	static bool parse(const ByteBuffer &bytes, Skeleton &result, Diagnostic &error);
};

} // End of namespace Telltale

#endif
