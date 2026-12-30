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

#ifndef TELLTALE_WALK_BOXES_H
#define TELLTALE_WALK_BOXES_H

#include "telltale/resources.h"
#include "telltale/scene_inline.h"

namespace Telltale {

struct WalkTriangle {
	uint32 flags, normal;
	uint32 vertex[3];
	// Edge i runs from vertex i to vertex (i + 1) % 3. Boundaries have no neighbor.
	int32 neighbor[3], neighborEdge[3];
	uint32 edgeDirection[3], cornerDirection[3];
	float cornerScale[3];
	bool disabled = false;
};

struct WalkHit {
	SceneInlineVector position;
	uint32 triangle = 0;
	float distance = 0;
};

class WalkBoxes {
public:
	bool parse(const ByteBuffer &bytes, Diagnostic &error);
	bool load(const ResourceStore &store, const Common::String &name, Diagnostic &error);

	const Common::String &filename() const { return _filename; }
	const Common::Array<SceneInlineVector> &vertices() const { return _vertices; }
	const Common::Array<uint32> &vertexFlags() const { return _vertexFlags; }
	const Common::Array<WalkTriangle> &triangles() const { return _triangles; }
	const Common::Array<SceneInlineVector> &normals() const { return _normals; }

	// Runtime restrictions belong to the loaded scene, separate from file flags.
	bool disableTriangle(uint index);
	bool disableArea(const SceneInlineVector &center, float radius);
	bool enableAll();

	// All queries are in local space. Failures leave the output unchanged.
	bool nearestPoint(const SceneInlineVector &point, WalkHit &out) const;
	// Find the surface at the supplied XZ closest in height to point.y.
	bool elevation(const SceneInlineVector &point, WalkHit &out) const;
	// Two-sided ray. Distance is in scene units even for a non-unit direction.
	bool raycast(const SceneInlineVector &origin, const SceneInlineVector &direction, WalkHit &out) const;
	// A cursor just outside the mesh can select the closest visible edge.
	bool clickPosition(const SceneInlineVector &origin, const SceneInlineVector &direction, WalkHit &out) const;
	// Include the endpoints snapped to the nearest surfaces. Disconnected endpoints fail.
	bool findPath(const SceneInlineVector &start, const SceneInlineVector &end, Common::Array<SceneInlineVector> &out) const;

private:
	Common::String _filename;
	Common::Array<SceneInlineVector> _vertices, _normals;
	Common::Array<uint32> _vertexFlags;
	Common::Array<WalkTriangle> _triangles;
};

} // End of namespace Telltale

#endif
