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

#ifndef TELLTALE_UI_RASTER_H
#define TELLTALE_UI_RASTER_H

#include "common/rect.h"
#include "telltale/textures.h"
#include "telltale/ui_mesh.h"

namespace Graphics {
struct Surface;
}

namespace Telltale {

struct UITint {
	float r, g, b, a;
	bool additive;

	UITint(float red = 1, float green = 1, float blue = 1, float alpha = 1, bool add = false)
		: r(red), g(green), b(blue), a(alpha), additive(add) {}
};

class UIRaster {
public:
	// Both windings. Vertices carry screen positions, positive camera depth and normalized UVs.
	static void triangle(Graphics::Surface &frame, const Common::Rect &clip, const RGBAImage &image,
	                     const UIVertex &a, const UIVertex &b, const UIVertex &c, const UITint &tint);
};

} // End of namespace Telltale

#endif
