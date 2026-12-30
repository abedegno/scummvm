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

#ifndef TELLTALE_WORLD_GLOW_H
#define TELLTALE_WORLD_GLOW_H

#include "common/rect.h"
#include "telltale/diagnostic.h"

namespace Graphics {
struct Surface;
}

namespace Telltale {

class WorldGlow {
public:
	// The mask contains tightly packed, top-down RGBA for the viewport.
	// Its RGB already includes opacity. Both dimensions must be multiples of 8.
	bool composite(Graphics::Surface &frame, const Common::Rect &viewport, const ByteBuffer &mask);

private:
	struct RGB {
		float channel[3];
	};

	bool downsample(const byte *mask, int width, int height);
	void blur(int width, int height, bool vertical);
	Common::Array<RGB> _field, _scratch;
};

} // End of namespace Telltale

#endif
