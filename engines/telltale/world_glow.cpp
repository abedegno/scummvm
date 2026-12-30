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
#include "telltale/world_glow.h"

namespace Telltale {

static const int kBlockSize = 8;

// The block size, three radius-two passes and screen gain are empirical
// approximations measured against the 1024 x 576 world viewport.
bool WorldGlow::downsample(const byte *mask, int width, int height) {
	_field.resize(width * height);
	const int pitch = width * kBlockSize * 4;
	uint energy = 0;
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			uint sum[3] = {};
			for (int row = 0; row < kBlockSize; ++row) {
				const byte *p = mask + (y * kBlockSize + row) * pitch + x * kBlockSize * 4;
				for (int col = 0; col < kBlockSize; ++col, p += 4)
					for (int k = 0; k < 3; ++k)
						sum[k] += p[k];
			}
			for (int k = 0; k < 3; ++k) {
				_field[y * width + x].channel[k] = float(sum[k]) / (kBlockSize * kBlockSize);
				energy |= sum[k];
			}
		}
	}
	return energy != 0;
}

void WorldGlow::blur(int width, int height, bool vertical) {
	const int step = vertical ? width : 1;
	const int length = vertical ? height : width;
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			const int i = y * width + x;
			const int pos = vertical ? y : x;
			const int first = i - MIN(2, pos) * step;
			const int last = i + MIN(2, length - pos - 1) * step;
			RGB sum = {};
			for (int j = first; j <= last; j += step)
				for (int k = 0; k < 3; ++k)
					sum.channel[k] += _field[j].channel[k];
			// Off-screen samples are black, so the divisor stays constant.
			for (int k = 0; k < 3; ++k)
				_scratch[i].channel[k] = sum.channel[k] / 5;
		}
	}
	_field.swap(_scratch);
}

bool WorldGlow::composite(Graphics::Surface &frame, const Common::Rect &viewport, const ByteBuffer &mask) {
	if (!frame.getPixels() || frame.w <= 0 || frame.h <= 0 || frame.pitch < frame.w * 4 ||
	    frame.format != Graphics::PixelFormat::createFormatRGBA32() || int64(frame.pitch) * frame.h > 0x7fffffff ||
	    viewport.isEmpty() || viewport.left < 0 || viewport.top < 0 || viewport.right > frame.w ||
	    viewport.bottom > frame.h || viewport.width() * viewport.height() > 16000000 ||
	    viewport.width() % kBlockSize || viewport.height() % kBlockSize ||
	    mask.size() != 4u * viewport.width() * viewport.height())
		return false;

	const int width = viewport.width() / kBlockSize;
	const int height = viewport.height() / kBlockSize;
	if (!downsample(mask.data(), width, height))
		return true;
	_scratch.resize(width * height);
	for (int pass = 0; pass < 3; ++pass) {
		blur(width, height, false);
		blur(width, height, true);
	}

	// Interpolate between block centers. Clamp to the first and last
	// centers along each axis during the final half-block at each edge.
	for (int y = 0; y < viewport.height(); ++y) {
		byte *row = (byte *)frame.getBasePtr(viewport.left, viewport.top + y);
		const float v = CLIP((y + .5f) / kBlockSize - .5f, 0.f, float(height - 1));
		const RGB *top = &_field[int(v) * width];
		const RGB *bottom = &_field[MIN(int(v) + 1, height - 1) * width];
		const float t = v - int(v);
		RGB left = {};
		for (int i = 0; i <= width; ++i) {
			const int index = MIN(i, width - 1);
			RGB right;
			bool lit = false;
			for (int k = 0; k < 3; ++k) {
				right.channel[k] = top[index].channel[k] * (1 - t) + bottom[index].channel[k] * t;
				lit |= left.channel[k] > 0 || right.channel[k] > 0;
			}
			if (i == 0)
				left = right;
			if (lit) {
				const int start = i * kBlockSize - kBlockSize / 2;
				const int end = MIN(start + kBlockSize, int(viewport.width()));
				for (int x = MAX(0, start); x < end; ++x) {
					byte *p = row + 4 * x;
					const float u = (x + .5f - start) / kBlockSize;
					for (int k = 0; k < 3; ++k) {
						const float glow = left.channel[k] * (1 - u) + right.channel[k] * u;
						p[k] = (byte)MIN(255.f, p[k] + .5f + 4 * glow * (1 - p[k] / 255.f));
					}
				}
			}
			left = right;
		}
	}
	return true;
}

} // End of namespace Telltale
