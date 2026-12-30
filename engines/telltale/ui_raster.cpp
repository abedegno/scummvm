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

#include "common/util.h"
#include "graphics/surface.h"
#include "telltale/ui_raster.h"

namespace Telltale {
namespace {

bool finiteValue(const float &value) {
	// Keep the check even in builds that assume finite floating-point arithmetic.
	uint32 bits;
	memcpy(&bits, &value, sizeof(bits));
	return (bits & 0x7f800000U) != 0x7f800000U;
}

bool validVertex(const UIVertex &p) {
	const float maxCoord = 1 << 20;
	return finiteValue(p.x) && finiteValue(p.y) && finiteValue(p.z) && finiteValue(p.u) && finiteValue(p.v) &&
	       fabs(p.x) <= maxCoord && fabs(p.y) <= maxCoord && p.z > 0;
}

// Interpolate texel coordinates divided by depth, with texel centers at integers.
struct Point {
	double x, y, u, v, q;

	Point(const UIVertex &p, const RGBAImage &image, bool perspective)
		: x(p.x), y(p.y), q(perspective ? 1.0 / p.z : 1.0) {
		u = (double(p.u) * image.width - .5) * q;
		v = (double(p.v) * image.height - .5) * q;
	}

	Point(const Point &a, const Point &b, double scanY) {
		const double t = (scanY - a.y) / (b.y - a.y);
		x = a.x + (b.x - a.x) * t;
		// The division in t can move an exact center tie across the boundary.
		const double center = floor(x) + .5;
		if ((center - a.x) * (b.y - a.y) == (scanY - a.y) * (b.x - a.x))
			x = center;
		y = scanY;
		u = a.u * (1 - t) + b.u * t;
		v = a.v * (1 - t) + b.v * t;
		q = a.q * (1 - t) + b.q * t;
	}
};

int firstPixel(double boundary) {
	return (int)ceil(boundary - .5);
}

void sample(byte *dst, const RGBAImage &image, double u, double v, const UITint &tint) {
	u = CLIP(u, 0.0, double(image.width - 1));
	v = CLIP(v, 0.0, double(image.height - 1));
	const uint x = (uint)u, y = (uint)v;
	const float fx = u - x, fy = v - y;
	const byte *top = image.pixels.data() + (y * image.width + x) * 4;
	const byte *bottom = y + 1 < image.height ? top + image.width * 4 : top;
	const uint next = x + 1 < image.width ? 4 : 0;
	float rgba[4];
	for (int i = 0; i < 4; ++i) {
		const float upper = top[i] + fx * (top[i + next] - top[i]);
		const float lower = bottom[i] + fx * (bottom[i + next] - bottom[i]);
		rgba[i] = upper + fy * (lower - upper);
	}
	const float alpha = rgba[3] * (tint.a / 255);
	const float keep = tint.additive ? 1 : 1 - alpha;
	dst[0] = (byte)MIN(255.f, dst[0] * keep + rgba[0] * tint.r * alpha + .5f);
	dst[1] = (byte)MIN(255.f, dst[1] * keep + rgba[1] * tint.g * alpha + .5f);
	dst[2] = (byte)MIN(255.f, dst[2] * keep + rgba[2] * tint.b * alpha + .5f);
	dst[3] = 255;
}

void copySpan(byte *dst, const byte *src, int count) {
	for (int x = 0; x < count; ++x, src += 4, dst += 4) {
		if (src[3] == 255) {
			memcpy(dst, src, 4);
		} else {
			for (int i = 0; i < 3; ++i)
				dst[i] = (src[i] * src[3] + dst[i] * (255 - src[3]) + 127) / 255;
			dst[3] = 255;
		}
	}
}

} // End of anonymous namespace

void UIRaster::triangle(Graphics::Surface &frame, const Common::Rect &clip, const RGBAImage &image,
                        const UIVertex &a, const UIVertex &b, const UIVertex &c, const UITint &tint) {
	if (!frame.getPixels() || frame.w <= 0 || frame.h <= 0 || frame.pitch < frame.w * 4 ||
	    int64(frame.pitch) * frame.h > 0x7fffffff || frame.format != Graphics::PixelFormat::createFormatRGBA32() ||
	    !image.width || !image.height || image.pixels.size() % 4 || uint64(image.width) * image.height != image.pixels.size() / 4)
		return;
	if (!validVertex(a) || !validVertex(b) || !validVertex(c) ||
	    !finiteValue(tint.r) || !finiteValue(tint.g) || !finiteValue(tint.b) || !finiteValue(tint.a))
		return;

	const bool perspective = a.z != b.z || a.z != c.z;
	Point p(a, image, perspective), m(b, image, perspective), q(c, image, perspective);
	if (p.y > m.y)
		SWAP(p, m);
	if (m.y > q.y)
		SWAP(m, q);
	if (p.y > m.y)
		SWAP(p, m);
	if ((m.x - p.x) * (q.y - p.y) == (q.x - p.x) * (m.y - p.y))
		return;

	const int top = MAX<int>(0, MAX<int>(clip.top, firstPixel(p.y)));
	const int bottom = MIN<int>(frame.h, MIN<int>(clip.bottom, firstPixel(q.y)));
	const int left = MAX<int>(0, clip.left);
	const int right = MIN<int>(frame.w, clip.right);
	if (top >= bottom || left >= right)
		return;

	const UITint color(CLIP(tint.r, 0.f, 4.f), CLIP(tint.g, 0.f, 4.f), CLIP(tint.b, 0.f, 4.f),
	                   CLIP(tint.a, 0.f, 1.f), tint.additive);
	// A one-to-one sprite can read texels directly, including on a clipped row.
	const double offsetX = p.u + .5 - p.x;
	const double offsetY = p.v + .5 - p.y;
	const bool direct = !perspective && !color.additive && color.r == 1 && color.g == 1 && color.b == 1 && color.a == 1 &&
	                    floor(offsetX) == offsetX && floor(offsetY) == offsetY &&
	                    m.u + .5 - m.x == offsetX && q.u + .5 - q.x == offsetX &&
	                    m.v + .5 - m.y == offsetY && q.v + .5 - q.y == offsetY;

	// Evaluate shared edges from top to bottom regardless of winding.
	// Half-open spans include centers on the top and left edges only.
	for (int y = top; y < bottom; ++y) {
		const double cy = y + .5;
		Point l(p, q, cy);
		Point r = cy < m.y ? Point(p, m, cy) : Point(m, q, cy);
		if (l.x > r.x)
			SWAP(l, r);
		const int x0 = MAX(left, firstPixel(l.x));
		const int x1 = MIN(right, firstPixel(r.x));
		if (x0 >= x1)
			continue;

		byte *dst = (byte *)frame.getBasePtr(x0, y);
		if (direct && offsetX + x0 >= 0 && offsetX + x1 <= image.width &&
		    offsetY + y >= 0 && offsetY + y < image.height) {
			const byte *src = image.pixels.data() + (uint(offsetY + y) * image.width + uint(offsetX + x0)) * 4;
			copySpan(dst, src, x1 - x0);
			continue;
		}

		const double scale = 1 / (r.x - l.x);
		if (perspective) {
			for (int x = x0; x < x1; ++x, dst += 4) {
				const double t = (x + .5 - l.x) * scale;
				const double z = 1 / (l.q * (1 - t) + r.q * t);
				sample(dst, image, (l.u * (1 - t) + r.u * t) * z, (l.v * (1 - t) + r.v * t) * z, color);
			}
		} else {
			const double du = (r.u - l.u) * scale, dv = (r.v - l.v) * scale;
			double u = l.u + (x0 + .5 - l.x) * du, v = l.v + (x0 + .5 - l.x) * dv;
			for (int x = x0; x < x1; ++x, dst += 4, u += du, v += dv)
				sample(dst, image, u, v, color);
		}
	}
}

} // End of namespace Telltale
