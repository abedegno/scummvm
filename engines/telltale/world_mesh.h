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

#ifndef TELLTALE_WORLD_MESH_H
#define TELLTALE_WORLD_MESH_H

#include "telltale/property_sets.h"

namespace Telltale {

struct WorldVertex {
	float x = 0, y = 0, z = 0;
	float u = 0, v = 0, u1 = 0, v1 = 0;
	float nx = 0, ny = 0, nz = 0;
	float alpha = 1;
	float weights[3] = {};
	byte joints[3] = {};
};

struct WorldBatch {
	uint32 minVertex = 0, maxVertex = 0, startIndex = 0, triangleCount = 0;
	uint32 materialMode = 0, palette = 0;
	bool glow = false, twoSided = false;
	Common::String material, textures[8];

	Common::String texture(uint slot, const Common::Array<PropertyValue::TextureOverride> &overrides) const;
};

struct WorldMesh {
	// Subtractive quads must never reach the ordinary world or UI blend paths.
	enum Usage { kWorld, kVignette, kDisplay };

	Common::String filename;
	Common::Array<WorldVertex> vertices;
	Common::Array<uint16> indices;
	Common::Array<WorldBatch> batches;
	// Empty for static meshes. Each skinned batch selects its own joint table.
	Common::Array<Common::Array<uint64> > palettes;
	bool hasUV1 = false, hasAlpha = false;

	bool parse(const ByteBuffer &bytes, Diagnostic &error);
	bool load(const ResourceStore &store, const Common::String &name, Diagnostic &error);
	bool load(const ResourceStore &store, const Common::String &name, Diagnostic &error, Usage usage);
};

} // End of namespace Telltale

#endif
