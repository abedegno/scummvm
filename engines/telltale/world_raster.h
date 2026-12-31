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


#ifndef TELLTALE_WORLD_RASTER_H
#define TELLTALE_WORLD_RASTER_H

#include "common/rect.h"
#include "telltale/textures.h"
#include "telltale/world_glow.h"

namespace Graphics {
struct Surface;
}

namespace Telltale {

// Camera coordinates. The camera looks along +Z, with +X to the left.
struct WorldPoint {
	float x = 0, y = 0, z = 0, u = 0, v = 0, u1 = 0, v1 = 0;
	float red = 1, green = 1, blue = 1, alpha = 1;

	WorldPoint() {}
	WorldPoint(float px, float py, float pz, float s, float t) : x(px), y(py), z(pz), u(s), v(t) {}
};

struct WorldPaint {
	enum Blend { kNormal, kAdditive, kMultiply };
	static Blend blendFor(uint32 mode) {
		return (mode == 5 || mode == 8) ? kAdditive : mode == 6 ? kMultiply : kNormal;
	}
	const RGBAImage *lightmap = nullptr;
	uint32 actor = 0;
	bool pickOnly = false, cullBack = false;
	bool testDepth = true, writeDepth = true, writePickDepth = true;
	Blend blend = kNormal;
	bool glow = false;
	bool mapped = false; // Lightmap with a separate bump map.
	bool tile = false;
	bool ignoreAlpha = false;
	byte alphaTest = 0;
};

// Batches use the same camera coordinates and coverage rules on both
// rendering paths. Texture references live until the world view is reset.
class WorldRenderer {
public:
	virtual ~WorldRenderer() {}
	virtual bool begin(Graphics::Surface &frame, const Common::Rect &viewport, float focal, float nearPlane) = 0;
	virtual bool batch(const RGBAImage &image, const WorldPaint &paint, const Common::Array<WorldPoint> &vertices,
	                   const uint16 *indices, uint count) = 0;
	virtual bool finish() = 0;
	virtual uint32 pick(int x, int y) const = 0;

protected:
	WorldGlow _glow;
	ByteBuffer _glowMask;
	bool _hasGlow = false;
};

// Clip before projection. Keep the depth buffer and hit-test buffer in the
// same space so occluded faces and cut-out texels cannot select an actor.
class WorldRaster : public WorldRenderer {
public:
	bool begin(Graphics::Surface &frame, const Common::Rect &viewport, float focal, float nearPlane) override;
	bool batch(const RGBAImage &image, const WorldPaint &paint, const Common::Array<WorldPoint> &vertices,
	           const uint16 *indices, uint count) override;
	bool finish() override;
	void triangle(const RGBAImage &image, const WorldPaint &paint,
	              const WorldPoint &a, const WorldPoint &b, const WorldPoint &c);
	uint32 pick(int x, int y) const override;

private:
	void draw(const RGBAImage &image, const WorldPaint &paint,
	          const WorldPoint &a, const WorldPoint &b, const WorldPoint &c);
	Graphics::Surface *_frame = nullptr;
	Common::Rect _rect;
	float _focal = 0, _near = 0;
	Common::Array<float> _depth;
	Common::Array<float> _pickDepth;
	Common::Array<uint32> _actor;
};

} // End of namespace Telltale

#endif
