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

#ifndef TELLTALE_WORLD_TEXTURE_H
#define TELLTALE_WORLD_TEXTURE_H

#include "common/str.h"

namespace Telltale {

class Cinematic;
struct WorldPoint;
struct WorldVertex;

struct WorldTexture {
	Common::String name;

	// Apply only keyed controls, so another track can replace a scrolling texture.
	bool layer(const Cinematic &clip, uint target, uint64 source, float seconds);
	bool transformsUV() const;
	void map(const WorldVertex &vertex, WorldPoint &point) const;

private:
	float _offsetU = 0, _offsetV = 0;
	float _scaleU = 1, _scaleV = 1;
	float _cos = 1, _sin = 0;
};

} // End of namespace Telltale

#endif
