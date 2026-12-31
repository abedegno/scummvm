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


#include "graphics/surface.h"
#include "telltale/world_raster.h"

namespace Telltale {
namespace {

bool bounded(float n, float limit) {
	uint32 bits;
	memcpy(&bits, &n, sizeof(bits));
	return (bits & 0x7f800000U) != 0x7f800000U && fabsf(n) <= limit;
}

bool valid(const WorldPoint &p) {
	return bounded(p.x, 1e7f) && bounded(p.y, 1e7f) && bounded(p.z, 1e7f) &&
	       bounded(p.u, 65536) && bounded(p.v, 65536) && bounded(p.u1, 65536) && bounded(p.v1, 65536) &&
	       bounded(p.red, 64) && bounded(p.green, 64) && bounded(p.blue, 64) && bounded(p.alpha, 64);
}

WorldPoint intersection(const WorldPoint &a, const WorldPoint &b, float z) {
	// Compute both visits to a shared edge in the same direction.
	const double t = (z - double(a.z)) / (b.z - double(a.z));
	const double s = 1 - t;
	WorldPoint p(a.x * s + b.x * t, a.y * s + b.y * t, z, a.u * s + b.u * t, a.v * s + b.v * t);
	p.u1 = a.u1 * s + b.u1 * t;
	p.v1 = a.v1 * s + b.v1 * t;
	p.red = a.red * s + b.red * t;
	p.green = a.green * s + b.green * t;
	p.blue = a.blue * s + b.blue * t;
	p.alpha = a.alpha * s + b.alpha * t;
	return p;
}

struct Projected {
	double x, y;
	float q, u, v, u1, v1, r, g, b, alpha;

	Projected(const WorldPoint &p, const Common::Rect &rect, double focal) {
		// The original rasterizer places the first pixel center at (0, 0).
		const double h = focal / p.z;
		x = (rect.left + rect.right) * .5 - p.x * h;
		y = (rect.top + rect.bottom) * .5 - p.y * h;
		q = 1 / p.z;
		u = p.u * q;
		v = p.v * q;
		u1 = p.u1 * q;
		v1 = p.v1 * q;
		r = p.red * q;
		g = p.green * q;
		b = p.blue * q;
		alpha = p.alpha * q;
	}

	Projected(const Projected &a, const Projected &e, int scanY) {
		const double fraction = (scanY - a.y) / (e.y - a.y);
		x = a.x + (e.x - a.x) * fraction;
		y = scanY;
		const float t = fraction, s = 1 - fraction;
		q = a.q * s + e.q * t;
		u = a.u * s + e.u * t;
		v = a.v * s + e.v * t;
		u1 = a.u1 * s + e.u1 * t;
		v1 = a.v1 * s + e.v1 * t;
		r = a.r * s + e.r * t;
		g = a.g * s + e.g * t;
		b = a.b * s + e.b * t;
		alpha = a.alpha * s + e.alpha * t;
	}
};

int first(double value, int lo, int hi) {
	return value <= lo ? lo : value >= hi ? hi : (int)ceil(value);
}

struct Texel {
	uint start, next;
	float weight;

	Texel(float coord, uint size, bool tile) {
		float pos;
		if (tile) {
			pos = (coord - floorf(coord)) * size - .5f;
			if (pos < 0)
				pos += size;
			if (pos >= size)
				pos = 0;
		} else
			pos = CLIP(coord * size - .5f, 0.f, float(size - 1));
		start = (uint)pos;
		next = start + 1 == size ? (tile ? 0 : start) : start + 1;
		weight = pos - start;
	}
};

bool valid(const RGBAImage &image) {
	return image.width && image.height && image.width <= 4096 && image.height <= 4096 &&
	       image.width * image.height * 4 == image.pixels.size();
}

void bilinear(const RGBALevel &image, float u, float v, bool tile, float *sampled) {
	const Texel x(u, image.width, tile);
	const Texel y(v, image.height, tile);
	const byte *top = image.pixels.data() + y.start * image.width * 4;
	const byte *bottom = image.pixels.data() + y.next * image.width * 4;
	for (int k = 0; k < 4; ++k) {
		const uint i = x.start * 4 + k, j = x.next * 4 + k;
		const float a = top[i] + x.weight * (top[j] - top[i]);
		const float b = bottom[i] + x.weight * (bottom[j] - bottom[i]);
		sampled[k] = a + y.weight * (b - a);
	}
}

// Perspective-correct UVs are ratios of linear functions. Compute the
// screen gradients of u/z, v/z and 1/z once, then apply the quotient
// rule at each fragment to estimate the texels covered by a pixel.
struct Footprint {
	float ux, uy, vx, vy, qx, qy;

	void setup(const Projected &a, const Projected &b, const Projected &c, bool secondary) {
		const double x1 = b.x - a.x, x2 = c.x - a.x;
		const double y1 = b.y - a.y, y2 = c.y - a.y;
		const double inv = 1.0 / (x1 * y2 - x2 * y1);
		auto gradient = [&](double b1, double c1, float &dx, float &dy) {
			dx = (b1 * y2 - c1 * y1) * inv;
			dy = (c1 * x1 - b1 * x2) * inv;
		};
		if (secondary) {
			gradient(b.u1 - a.u1, c.u1 - a.u1, ux, uy);
			gradient(b.v1 - a.v1, c.v1 - a.v1, vx, vy);
		} else {
			gradient(b.u - a.u, c.u - a.u, ux, uy);
			gradient(b.v - a.v, c.v - a.v, vx, vy);
		}
		gradient(b.q - a.q, c.q - a.q, qx, qy);
	}

	float area(const RGBAImage &image, float u, float v, float z) const {
		const float dux = (ux - u * qx) * image.width;
		const float dvx = (vx - v * qx) * image.height;
		const float duy = (uy - u * qy) * image.width;
		const float dvy = (vy - v * qy) * image.height;
		return MAX(dux * dux + dvx * dvx, duy * duy + dvy * dvy) * z * z;
	}
};

void sample(const RGBAImage &image, const Footprint &gradient, float u, float v, float z, bool tile, float *rgba) {
	const uint last = image.lastLevel();
	const float area = last ? gradient.area(image, u, v, z) : 0;
	if (!(area > 1)) {
		bilinear(image, u, v, tile, rgba);
		return;
	}
	const float level = .5f * log2f(area);
	if (level >= last) {
		bilinear(image.level(last), u, v, tile, rgba);
		return;
	}
	const uint lower = (uint)level;
	float other[4];
	bilinear(image.level(lower), u, v, tile, rgba);
	bilinear(image.level(lower + 1), u, v, tile, other);
	for (int i = 0; i < 4; ++i)
		rgba[i] += (other[i] - rgba[i]) * (level - lower);
}

bool shade(const RGBAImage &image, const WorldPaint &paint, byte *dst, byte *mask,
           const Footprint &diffuse, const Footprint &lightmap, float z,
           const Projected &l, const Projected &r, float s, float t) {
	float sampled[4];
	sample(image, diffuse, l.u * s + r.u * t, l.v * s + r.v * t, z, paint.tile, sampled);
	const float opacity = (paint.ignoreAlpha ? 255.f : sampled[3]) * (l.alpha * s + r.alpha * t);
	if (opacity < .5f || opacity < paint.alphaTest)
		return false;
	float tint[] = {l.r * s + r.r * t, l.g * s + r.g * t, l.b * s + r.b * t};
	if (paint.lightmap) {
		float light[4];
		sample(*paint.lightmap, lightmap, l.u1 * s + r.u1 * t, l.v1 * s + r.v1 * t, z, false, light);
		// Approximate the bump-mapped shader's response to filtered
		// irradiance. This still uses vertex normals. Keep in sync with GL.
		for (int k = 0; k < 3; ++k) {
			const float b = light[k] / 255;
			tint[k] += paint.mapped ? b * b * (1.6f - .6f * b) : b;
		}
	}
	const float alpha = MIN(1.f, opacity / 255);
	const float keep = paint.blend == WorldPaint::kAdditive ? 1 : 1 - alpha;
	for (uint k = 0; k < 3; ++k) {
		const float source = sampled[k] * tint[k] * alpha;
		const float contribution = paint.blend == WorldPaint::kMultiply ? source * dst[k] / 255 : source;
		dst[k] = (byte)CLIP(dst[k] * keep + contribution + .5f, 0.f, 255.f);
		if (mask && paint.glow)
			mask[k] = (byte)CLIP(mask[k] * keep + contribution + .5f, 0.f, 255.f);
	}
	// A later opaque layer can hide an earlier emitter. Decals and
	// other non-depth-writing overlays leave it intact.
	if (mask && !paint.glow && paint.writeDepth)
		mask[0] = mask[1] = mask[2] = 0;
	dst[3] = 255;
	return true;
}

} // End of anonymous namespace

bool WorldRaster::begin(Graphics::Surface &frame, const Common::Rect &viewport, float focal, float nearPlane) {
	_frame = nullptr;
	if (!frame.getPixels() || frame.w <= 0 || frame.h <= 0 || frame.pitch < frame.w * 4 ||
	    frame.format != Graphics::PixelFormat::createFormatRGBA32() || int64(frame.pitch) * frame.h > 0x7fffffff ||
	    viewport.isEmpty() || viewport.left < 0 || viewport.top < 0 || viewport.right > frame.w ||
	    viewport.bottom > frame.h || viewport.width() * viewport.height() > 16000000 ||
	    !bounded(focal, 1e6f) || focal <= 0 || !bounded(nearPlane, 1e6f) || nearPlane < .0001f)
		return false;
	_hasGlow = false;
	_rect = viewport;
	_frame = &frame;
	_focal = focal;
	_near = nearPlane;
	const uint area = _rect.width() * _rect.height();
	_depth.resize(area);
	_pickDepth.resize(area);
	_actor.resize(area);
	memset(_depth.data(), 0, area * sizeof(float));
	memset(_pickDepth.data(), 0, area * sizeof(float));
	memset(_actor.data(), 0, area * sizeof(uint32));
	return true;
}

bool WorldRaster::finish() {
	if (!_frame)
		return false;
	if (!_hasGlow)
		return true;
	_hasGlow = false;
	return _glow.composite(*_frame, _rect, _glowMask);
}

uint32 WorldRaster::pick(int x, int y) const {
	if (!_frame || x < _rect.left || x >= _rect.right || y < _rect.top || y >= _rect.bottom)
		return 0;
	return _actor[(y - _rect.top) * _rect.width() + x - _rect.left];
}

bool WorldRaster::batch(const RGBAImage &image, const WorldPaint &paint, const Common::Array<WorldPoint> &vertices,
                        const uint16 *indices, uint count) {
	if (!_frame || !indices || count % 3 || !valid(image) || (paint.lightmap && !valid(*paint.lightmap)))
		return false;
	for (uint i = 0; i < count; ++i)
		if (indices[i] >= vertices.size())
			return false;
	for (uint i = 0; i < count; i += 3)
		triangle(image, paint, vertices[indices[i]], vertices[indices[i + 1]], vertices[indices[i + 2]]);
	return true;
}

void WorldRaster::triangle(const RGBAImage &image, const WorldPaint &paint,
                           const WorldPoint &a, const WorldPoint &b, const WorldPoint &c) {
	if (!_frame || !valid(image) || (paint.lightmap && !valid(*paint.lightmap)) ||
	    !valid(a) || !valid(b) || !valid(c))
		return;
	if (paint.glow && !_hasGlow) {
		_glowMask.resize(4 * _depth.size());
		memset(_glowMask.data(), 0, _glowMask.size());
		_hasGlow = true;
	}
	if (a.z >= _near && b.z >= _near && c.z >= _near) {
		draw(image, paint, a, b, c);
		return;
	}
	if (a.z < _near && b.z < _near && c.z < _near)
		return;
	WorldPoint clipped[4];
	uint n = 0;
	const WorldPoint *previous = &c;
	const WorldPoint *corners[] = {&a, &b, &c};
	for (const auto *point : corners) {
		if (previous->z < _near && point->z >= _near)
			clipped[n++] = intersection(*previous, *point, _near);
		else if (point->z < _near && previous->z >= _near)
			clipped[n++] = intersection(*point, *previous, _near);
		if (point->z >= _near)
			clipped[n++] = *point;
		previous = point;
	}
	for (uint i = 2; i < n; ++i)
		draw(image, paint, clipped[0], clipped[i - 1], clipped[i]);
}

void WorldRaster::draw(const RGBAImage &image, const WorldPaint &paint,
                       const WorldPoint &a, const WorldPoint &b, const WorldPoint &c) {
	Projected p(a, _rect, _focal), m(b, _rect, _focal), q(c, _rect, _focal);
	// In this projection a face pointing towards the camera has negative signed area.
	if (paint.cullBack && (m.x - p.x) * (q.y - p.y) > (q.x - p.x) * (m.y - p.y))
		return;
	if (p.y > m.y)
		SWAP(p, m);
	if (m.y > q.y)
		SWAP(m, q);
	if (p.y > m.y)
		SWAP(p, m);
	if (q.y <= _rect.top || p.y >= _rect.bottom ||
	    (p.x < _rect.left && m.x < _rect.left && q.x < _rect.left) ||
	    (p.x >= _rect.right && m.x >= _rect.right && q.x >= _rect.right) ||
	    (m.x - p.x) * (q.y - p.y) == (q.x - p.x) * (m.y - p.y))
		return;
	Footprint diffuse, lightmap;
	if (image.lastLevel())
		diffuse.setup(p, m, q, false);
	if (paint.lightmap && paint.lightmap->lastLevel())
		lightmap.setup(p, m, q, true);
	const int top = first(p.y, _rect.top, _rect.bottom);
	const int end = first(q.y, _rect.top, _rect.bottom);
	for (int y = top; y < end; ++y) {
		Projected left(p, q, y);
		Projected right = y < m.y ? Projected(p, m, y) : Projected(m, q, y);
		if (left.x > right.x)
			SWAP(left, right);
		const int x0 = first(left.x, _rect.left, _rect.right);
		const int x1 = first(right.x, _rect.left, _rect.right);
		if (x0 >= x1)
			continue;
		const uint start = (y - _rect.top) * _rect.width() + x0 - _rect.left;
		float *depth = _depth.data() + start;
		float *pickDepth = _pickDepth.data() + start;
		uint32 *owner = _actor.data() + start;
		byte *dst = (byte *)_frame->getBasePtr(x0, y);
		byte *mask = _hasGlow && (paint.glow || paint.writeDepth) ? _glowMask.data() + 4 * start : nullptr;
		const double scale = 1 / (right.x - left.x);
		for (int x = x0; x < x1; ++x, dst += 4, ++depth, ++pickDepth, ++owner) {
			const double frac = (x - left.x) * scale;
			const float t = frac, s = 1 - frac;
			const float zInv = left.q * s + right.q * t;
			float &testDepth = paint.pickOnly ? *pickDepth : *depth;
			if (paint.testDepth && zInv < testDepth)
				continue;
			const float z = 1 / zInv;
			if (!paint.pickOnly && !shade(image, paint, dst, mask ? mask + 4 * (x - x0) : nullptr,
			                              diffuse, lightmap, z, left, right, s * z, t * z))
				continue;
			if (paint.writeDepth) {
				if (paint.pickOnly)
					*pickDepth = zInv;
				else {
					*depth = zInv;
					if (paint.writePickDepth)
						*pickDepth = zInv;
				}
			}
			if (paint.actor || paint.writeDepth)
				*owner = paint.actor;
		}
	}
}

} // End of namespace Telltale
