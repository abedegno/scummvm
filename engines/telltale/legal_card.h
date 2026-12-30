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

#ifndef TELLTALE_LEGAL_CARD_H
#define TELLTALE_LEGAL_CARD_H

#include "telltale/display.h"
#include "telltale/scene_inline.h"
#include "telltale/scenes.h"
#include "telltale/textures.h"

namespace Graphics {
struct Surface;
}

namespace Telltale {

struct CardLayer : public RGBAImage {
	SceneInlineVector position;
	float scale = 1.0f;
};

class LegalCard {
public:
	enum { kWidth = kScreenWidth, kHeight = kScreenHeight, kArtworkCount = 4 };

	bool load(const ResourceStore &store, const SceneDefinition &scene, Diagnostic &error);
	void draw(Graphics::Surface &frame, uint page = 0, byte background = 0) const;
	const ByteBuffer &artwork(uint index) const { return _artwork[index].pixels; }

private:
	SceneInlineVector _camera;
	float _pixelsPerUnit = 0;
	CardLayer _artwork[kArtworkCount];
	CardLayer _notice;
};

} // End of namespace Telltale

#endif
