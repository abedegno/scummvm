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


#ifndef TELLTALE_WORLD_GL_H
#define TELLTALE_WORLD_GL_H

#include "telltale/world_raster.h"

#ifdef USE_OPENGL_SHADERS

#include "common/hash-ptr.h"
#include "common/hashmap.h"
#include "graphics/opengl/shader.h"

namespace Telltale {

// Off-screen at the original logical resolution. Matching the software
// compositor's coordinates lets the same menus and subtitle actors sit
// over either rendering path.
class WorldGL : public WorldRenderer {
public:
	~WorldGL() override;

	bool initialize();
	bool present(const Graphics::Surface &output, int width, int height);
	void resetTextures();

	bool begin(Graphics::Surface &frame, const Common::Rect &viewport, float focal, float nearPlane) override;
	bool batch(const RGBAImage &image, const WorldPaint &paint, const Common::Array<WorldPoint> &vertices,
	           const uint16 *indices, uint count) override;
	bool finish() override;
	uint32 pick(int x, int y) const override;

private:
	struct Batch {
		WorldPaint paint;
		GLuint diffuse, lightmap;
		uint first, count;
	};

	GLuint texture(const RGBAImage &image, bool tile);
	enum Pass { kPick, kBoxPick, kScene, kGlow };
	void draw(Pass pass);

	OpenGL::Shader _scene, _screen;
	GLuint _buffer = 0, _quad = 0, _color = 0, _depth = 0, _fbo = 0;
	Common::HashMap<const RGBAImage *, GLuint> _textures[2]; // Clamped and tiled samplers.
	Common::Array<WorldPoint> _vertices;
	Common::Array<Batch> _batches;
	ByteBuffer _hits;
	ByteBuffer _boxHits;
	Graphics::Surface *_frame = nullptr;
	Common::Rect _viewport;
	float _focal = 0, _near = 0;
	bool _initialized = false;
	bool _separateBoxPick = false;
};

} // End of namespace Telltale

#endif
#endif
