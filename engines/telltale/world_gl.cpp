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


#include "telltale/world_gl.h"

#ifdef USE_OPENGL_SHADERS

#include "common/textconsole.h"
#include "graphics/opengl/context.h"
#include "graphics/surface.h"
#include "telltale/display.h"

namespace Telltale {
namespace {

const char kVertex[] = R"glsl(
in vec3 position;
in vec4 coords;
in vec4 color;
uniform vec4 projection;
uniform float nearPlane;
out vec4 uv;
out vec4 tint;
void main() {
	vec2 xy = position.xy * projection.xy + position.z * projection.zw;
	gl_Position = vec4(xy, position.z - 2.0 * nearPlane, position.z);
	uv = coords;
	tint = color;
}
)glsl";

const char kFragment[] = R"glsl(
in vec4 uv;
in vec4 tint;
uniform sampler2D diffuse;
uniform sampler2D lightmap;
uniform vec4 mode;
uniform vec2 hit;
OUTPUT
void main() {
	vec4 texel = texture(diffuse, uv.xy);
	float opacity = min(1.0, tint.a * mix(texel.a, 1.0, mode.x));
	if (opacity < mode.y)
		discard;
	vec3 light = tint.rgb;
	if (mode.z > 0.5) {
		vec3 baked = texture(lightmap, uv.zw).rgb;
		if (mode.z > 1.5)
			baked = baked * baked * (1.6 - 0.6 * baked);
		light += baked;
	}
	if (mode.w > 0.5)
		outColor = vec4(hit, 0.0, 1.0);
	else if (mode.w < -0.5)
		outColor = vec4(texel.rgb * light * opacity, opacity);
	else
		outColor = vec4(texel.rgb * light, opacity);
}
)glsl";

const char kDisplayVertex[] = R"glsl(
in vec4 point;
out vec2 uv;
void main() {
	gl_Position = vec4(point.xy, 0.0, 1.0);
	uv = point.zw;
}
)glsl";

const char kDisplayFragment[] = R"glsl(
in vec2 uv;
uniform sampler2D picture;
OUTPUT
void main() {
	outColor = vec4(texture(picture, uv).rgb, 1.0);
}
)glsl";

void allocate(GLuint &name, uint width, uint height, const byte *pixels, bool tile) {
	glGenTextures(1, &name);
	glBindTexture(GL_TEXTURE_2D, name);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	const GLint wrap = tile ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

} // End of anonymous namespace

WorldGL::~WorldGL() {
	resetTextures();
	if (_fbo)
		glDeleteFramebuffers(1, &_fbo);
	if (_depth)
		glDeleteRenderbuffers(1, &_depth);
	if (_color)
		glDeleteTextures(1, &_color);
	if (_buffer)
		glDeleteBuffers(1, &_buffer);
	if (_quad)
		glDeleteBuffers(1, &_quad);
}

void WorldGL::resetTextures() {
	for (auto &cache : _textures) {
		for (auto &entry : cache)
			glDeleteTextures(1, &entry._value);
		cache.clear();
	}
	_batches.clear();
	_vertices.clear();
	_hits.clear();
	_frame = nullptr;
}

bool WorldGL::initialize() {
	if (_initialized)
		return true;
	if (!OpenGLContext.enginesShadersSupported || !OpenGLContext.framebufferObjectSupported ||
	    !OpenGLContext.NPOTSupported || OpenGLContext.maxTextureSize < 2048)
		return false;
	const char *attributes[] = {"position", "coords", "color", nullptr};
	const char *screen[] = {"point", nullptr};
	if (!_scene.loadFromStrings("telltale_world", kVertex, kFragment, attributes, 120) ||
	    !_screen.loadFromStrings("telltale_display", kDisplayVertex, kDisplayFragment, screen, 120)) {
		warning("Telltale GL shader: %s %s", _scene.getError().c_str(), _screen.getError().c_str());
		return false;
	}
	GLint previous;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
	glActiveTexture(GL_TEXTURE0);
	allocate(_color, kScreenWidth, kScreenHeight, nullptr, false);
	glGenFramebuffers(1, &_fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _color, 0);
	glGenRenderbuffers(1, &_depth);
	glBindRenderbuffer(GL_RENDERBUFFER, _depth);
	const GLenum depth = OpenGLContext.type == OpenGL::kContextGL || OpenGLContext.OESDepth24 ?
	                     GL_DEPTH_COMPONENT24 : GL_DEPTH_COMPONENT16;
	glRenderbufferStorage(GL_RENDERBUFFER, depth, kScreenWidth, kScreenHeight);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, _depth);
	const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	glBindRenderbuffer(GL_RENDERBUFFER, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, previous);
	if (status != GL_FRAMEBUFFER_COMPLETE)
		return false;

	glGenBuffers(1, &_buffer);
	_scene.enableVertexAttribute("position", _buffer, 3, GL_FLOAT, GL_FALSE, sizeof(WorldPoint), 0);
	_scene.enableVertexAttribute("coords", _buffer, 4, GL_FLOAT, GL_FALSE, sizeof(WorldPoint), offsetof(WorldPoint, u));
	_scene.enableVertexAttribute("color", _buffer, 4, GL_FLOAT, GL_FALSE, sizeof(WorldPoint), offsetof(WorldPoint, red));
	_scene.setUniform("diffuse", 0);
	_scene.setUniform("lightmap", 1);

	const GLfloat points[] = {-1, -1, 0, 1,   1, -1, 1, 1,   -1, 1, 0, 0,   1, 1, 1, 0};
	_quad = OpenGL::Shader::createBuffer(GL_ARRAY_BUFFER, sizeof(points), points);
	_screen.enableVertexAttribute("point", _quad, 4, GL_FLOAT, GL_FALSE, 0, 0);
	_screen.setUniform("picture", 0);
	_screen.unbind();
	_initialized = glGetError() == GL_NO_ERROR;
	return _initialized;
}

GLuint WorldGL::texture(const RGBAImage &image, bool tile) {
	auto &cache = _textures[tile ? 1 : 0];
	auto it = cache.find(&image);
	if (it != cache.end())
		return it->_value;
	if (!image.width || !image.height || image.width > 4096 || image.height > 4096 ||
	    image.width > (uint)OpenGLContext.maxTextureSize || image.height > (uint)OpenGLContext.maxTextureSize ||
	    image.pixels.size() != 4 * image.width * image.height || _textures[0].size() + _textures[1].size() >= 1024)
		return 0;
	GLuint id;
	glActiveTexture(GL_TEXTURE0);
	allocate(id, image.width, image.height, image.pixels.data(), tile);
	for (uint i = 1; i <= image.lastLevel(); ++i) {
		const auto &level = image.level(i);
		glTexImage2D(GL_TEXTURE_2D, i, GL_RGBA, level.width, level.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, level.pixels.data());
	}
	if (image.lastLevel())
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	cache[&image] = id;
	return id;
}

bool WorldGL::begin(Graphics::Surface &frame, const Common::Rect &viewport, float focal, float nearPlane) {
	_frame = nullptr;
	if (!_initialized || frame.w != kScreenWidth || frame.h != kScreenHeight ||
	    frame.format != Graphics::PixelFormat::createFormatRGBA32() || !frame.getPixels() ||
	    frame.pitch != kScreenWidth * 4 || viewport.isEmpty() || !Common::Rect(frame.w, frame.h).contains(viewport) ||
	    !(focal > 0 && focal < 1e6f && nearPlane >= .0001f && nearPlane <= 1e6f))
		return false;
	_hasGlow = false;
	_viewport = viewport;
	_focal = focal;
	_near = nearPlane;
	_frame = &frame;
	_batches.clear();
	_vertices.resize(0);
	return true;
}

bool WorldGL::batch(const RGBAImage &image, const WorldPaint &paint, const Common::Array<WorldPoint> &vertices,
                    const uint16 *indices, uint count) {
	if (!_frame || !indices || count % 3 || count > 2000000u - _vertices.size() || _batches.size() >= 8192 ||
	    paint.actor > 0xffff)
		return false;
	const GLuint diffuse = texture(image, paint.tile);
	const GLuint map = paint.lightmap ? texture(*paint.lightmap, false) : 0;
	if (!diffuse || (paint.lightmap && !map))
		return false;
	const uint start = _vertices.size();
	for (uint i = 0; i < count; ++i) {
		if (indices[i] >= vertices.size()) {
			_vertices.resize(start);
			return false;
		}
		_vertices.push_back(vertices[indices[i]]);
	}
	_batches.push_back({paint, diffuse, map, start, count});
	_hasGlow |= paint.glow;
	return true;
}

void WorldGL::draw(Pass pass) {
	const bool picking = pass == kPick || pass == kBoxPick;
	const bool boxPicking = pass == kBoxPick;
	// Replay the marked batches against the finished scene depth.
	glClear(pass == kGlow ? GL_COLOR_BUFFER_BIT : GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	for (const auto &item : _batches) {
		const auto &paint = item.paint;
		// Transparent decoration never erases a selectable surface behind it.
		if ((!picking && paint.pickOnly) ||
		    (pass == kPick && ((_separateBoxPick && paint.pickOnly) || (!paint.actor && !paint.writeDepth && !paint.pickOnly))) ||
		    (boxPicking && !paint.pickOnly && !paint.writeDepth) ||
		    (pass == kGlow && !paint.glow))
			continue;
		if (paint.cullBack)
			glEnable(GL_CULL_FACE);
		else
			glDisable(GL_CULL_FACE);
		glDepthFunc(paint.testDepth ? GL_LEQUAL : GL_ALWAYS);
		const bool writeDepth = pass != kGlow && paint.writeDepth &&
		                        (!boxPicking || paint.pickOnly || paint.writePickDepth);
		glDepthMask(writeDepth ? GL_TRUE : GL_FALSE);
		if (picking) {
			glDisable(GL_BLEND);
			const uint actor = boxPicking && !paint.pickOnly ? 0 : paint.actor;
			_scene.setUniform("hit", Math::Vector2d((actor & 255) / 255.f, (actor >> 8) / 255.f));
		} else {
			glEnable(GL_BLEND);
			glBlendFuncSeparate(paint.blend == WorldPaint::kMultiply ? GL_DST_COLOR : GL_SRC_ALPHA,
			                    paint.blend == WorldPaint::kAdditive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA,
			                    GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		}
		const float cutoff = MAX(.5f, (float)paint.alphaTest) / 255;
		const float operation = picking ? 1 : paint.blend == WorldPaint::kMultiply ? -1 : 0;
		_scene.setUniform("mode", Math::Vector4d(paint.ignoreAlpha ? 1 : 0, cutoff, item.lightmap ? (paint.mapped ? 2 : 1) : 0, operation));
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, item.lightmap ? item.lightmap : item.diffuse);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, item.diffuse);
		glDrawArrays(GL_TRIANGLES, item.first, item.count);
	}
	glDepthMask(GL_TRUE);
}

bool WorldGL::finish() {
	if (!_frame)
		return false;
	GLint previous, viewport[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
	glGetIntegerv(GL_VIEWPORT, viewport);
	glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
	const int w = _viewport.width(), h = _viewport.height();
	glViewport(_viewport.left, _viewport.top, w, h);
	// The inverted readback projection preserves clockwise front faces.
	glFrontFace(GL_CW);
	glDisable(GL_DITHER);
	glDisable(GL_SCISSOR_TEST);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LEQUAL);
	glDepthMask(GL_TRUE);
	glClearColor(0, 0, 0, 1);
	glBindBuffer(GL_ARRAY_BUFFER, _buffer);
	glBufferData(GL_ARRAY_BUFFER, _vertices.size() * sizeof(WorldPoint), _vertices.data(), GL_STREAM_DRAW);
	_scene.use(true);
	// Invert the projection into the top-to-bottom readback. A half-pixel
	// shift aligns GL pixel centers with the original integer grid.
	_scene.setUniform("projection", Math::Vector4d(-2 * _focal / w, -2 * _focal / h, 1.f / w, 1.f / h));
	_scene.setUniform1f("nearPlane", _near);
	_hits.resize(w * h * 4);
	_separateBoxPick = false;
	for (const auto &item : _batches)
		if (!item.paint.pickOnly && !item.paint.writePickDepth) {
			_separateBoxPick = true;
			break;
		}
	draw(kPick);
	glReadPixels(_viewport.left, _viewport.top, w, h, GL_RGBA, GL_UNSIGNED_BYTE, _hits.data());
	if (_separateBoxPick) {
		_boxHits.resize(w * h * 4);
		draw(kBoxPick);
		glReadPixels(_viewport.left, _viewport.top, w, h, GL_RGBA, GL_UNSIGNED_BYTE, _boxHits.data());
	} else {
		_boxHits.resize(0);
	}
	draw(kScene);
	glReadPixels(0, 0, kScreenWidth, kScreenHeight, GL_RGBA, GL_UNSIGNED_BYTE, _frame->getPixels());
	if (_hasGlow) {
		_glowMask.resize(w * h * 4);
		draw(kGlow);
		glReadPixels(_viewport.left, _viewport.top, w, h, GL_RGBA, GL_UNSIGNED_BYTE, _glowMask.data());
	}
	_scene.unbind();
	glDisable(GL_CULL_FACE);
	glFrontFace(GL_CCW);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
	glBindFramebuffer(GL_FRAMEBUFFER, previous);
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	Graphics::Surface *frame = _frame;
	_frame = nullptr;
	return glGetError() == GL_NO_ERROR && (!_hasGlow || _glow.composite(*frame, _viewport, _glowMask));
}

uint32 WorldGL::pick(int x, int y) const {
	if (_frame || _hits.empty() || !_viewport.contains(x, y))
		return 0;
	const uint index = ((y - _viewport.top) * _viewport.width() + x - _viewport.left) * 4;
	if (!_boxHits.empty()) {
		const uint32 box = _boxHits[index] + (_boxHits[index + 1] << 8);
		if (box)
			return box;
	}
	return _hits[index] + (_hits[index + 1] << 8);
}

bool WorldGL::present(const Graphics::Surface &output, int width, int height) {
	if (!_initialized || !output.getPixels() || output.w != kScreenWidth || output.h != kScreenHeight ||
	    output.pitch != kScreenWidth * 4 || output.format != Graphics::PixelFormat::createFormatRGBA32() ||
	    width <= 0 || height <= 0)
		return false;
	glViewport(0, 0, width, height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, _color);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, output.w, output.h, GL_RGBA, GL_UNSIGNED_BYTE, output.getPixels());
	_screen.use(true);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	_screen.unbind();
	return glGetError() == GL_NO_ERROR;
}

} // End of namespace Telltale

#endif
