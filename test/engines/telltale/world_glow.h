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


#include <cxxtest/TestSuite.h>
#include "graphics/surface.h"
#include "telltale/world_glow.h"

class TelltaleWorldGlowTestSuite : public CxxTest::TestSuite {
	using Buffer = Telltale::ByteBuffer;
	enum { kWidth = 160, kHeight = 128, kPitch = 4 * (kWidth + 6) + 1 };

	struct Target {
		Buffer data, mask;
		Graphics::Surface frame;
		Common::Rect viewport;
		Telltale::WorldGlow glow;

		Target(byte fill = 0) : data(kPitch * (kHeight + 8), fill), mask(kWidth * kHeight * 4),
		                       viewport(3, 5, 3 + kWidth, 5 + kHeight) {
			frame.init(kWidth + 6, kHeight + 8, kPitch, data.data(), Graphics::PixelFormat::createFormatRGBA32());
		}

		byte *pixel(int x, int y) {
			return (byte *)frame.getBasePtr(viewport.left + x, viewport.top + y);
		}

		bool composite() {
			return glow.composite(frame, viewport, mask);
		}
	};

public:
	void testScreenGainAndBlackBorderWithPaddedFrame() {
		Target target(51);
		for (uint i = 0; i < target.mask.size(); i += 4) {
			target.mask[i] = 16;
			target.mask[i + 1] = 40;
			target.mask[i + 2] = 90;
		}
		TS_ASSERT(target.composite());
		// A uniform row retains 51/125 of its original value at either edge.
		const byte center[] = {102, 179, 255, 51};
		const byte edge[] = {72, 103, 169, 51};
		const byte corner[] = {60, 72, 99, 51};
		TS_ASSERT_SAME_DATA(target.pixel(80, 60), center, 4);
		TS_ASSERT_SAME_DATA(target.pixel(0, 60), edge, 4);
		TS_ASSERT_SAME_DATA(target.pixel(80, 127), edge, 4);
		TS_ASSERT_SAME_DATA(target.pixel(0, 0), corner, 4);
		TS_ASSERT_SAME_DATA(target.pixel(159, 127), corner, 4);
		for (int y = 0; y < target.frame.h; ++y) {
			for (int i = 0; i < kPitch; ++i) {
				if (i % 4 == 3 || !target.viewport.contains(i / 4, y))
					TS_ASSERT_EQUALS(target.data[y * kPitch + i], 51);
			}
		}
	}

	void testBlockAverageAndBilinearPixelCenters() {
		Target target;
		for (int y = 0; y < kHeight; ++y) {
			for (int x = 0; x < kWidth; ++x) {
				byte *p = &target.mask[(y * kWidth + x) * 4];
				p[0] = x / 8 == 9 ? 255 : 0;
				p[1] = y / 8 == 7 ? 255 : 0;
				p[2] = p[0] && p[1] && y % 8 >= 4 ? 255 : 0;
			}
		}
		TS_ASSERT(target.composite());
		// The one-dimensional impulse response is (19,18,15,10,6,3,1)/125
		// on each side of the peak. The blue source fills half a block.
		const byte center[] = {155, 155, 12, 0};
		TS_ASSERT_SAME_DATA(target.pixel(75, 59), center, 4);
		TS_ASSERT_SAME_DATA(target.pixel(76, 60), center, 4);
		TS_ASSERT_EQUALS(target.pixel(61, 59)[0], 127);
		TS_ASSERT_EQUALS(target.pixel(61, 59)[2], 10);
		TS_ASSERT_EQUALS(target.pixel(89, 59)[0], 130);
		TS_ASSERT_EQUALS(target.pixel(75, 95)[1], 38);
		TS_ASSERT_EQUALS(target.pixel(75, 120)[1], 0);
	}

	void testBlackMaskIgnoresAlphaAndPreviousContents() {
		Target target(37);
		memset(target.mask.data(), 255, target.mask.size());
		TS_ASSERT(target.composite());
		TS_ASSERT_EQUALS(target.pixel(80, 60)[0], 255);
		const Buffer before = target.data;
		for (uint i = 0; i < target.mask.size(); i += 4)
			memset(&target.mask[i], 0, 3);
		TS_ASSERT(target.composite());
		TS_ASSERT_EQUALS(target.data, before);
		target.viewport = Common::Rect(8, 8);
		target.mask.resize(8 * 8 * 4);
		TS_ASSERT(target.composite());
		TS_ASSERT_EQUALS(target.data, before);
	}

	void testLitSingleColumnAfterResize() {
		Target target;
		memset(target.mask.data(), 255, target.mask.size());
		TS_ASSERT(target.composite());
		memset(target.data.data(), 0, target.data.size());
		target.viewport = Common::Rect(8, 128);
		target.mask.resize(8 * 128 * 4);
		TS_ASSERT(target.composite());
		// Only the center tap contributes on each horizontal pass.
		const byte center[] = {8, 8, 8, 0};
		const byte edge[] = {3, 3, 3, 0};
		TS_ASSERT_SAME_DATA(target.pixel(0, 64), center, 4);
		TS_ASSERT_SAME_DATA(target.pixel(7, 64), center, 4);
		TS_ASSERT_SAME_DATA(target.pixel(2, 127), edge, 4);
	}

	void testRejectInvalidSurfacesViewportsAndMaskSizesBeforeWriting() {
		Target target(23);
		const Buffer before = target.data;
		memset(target.mask.data(), 255, target.mask.size());
		Graphics::Surface empty;
		TS_ASSERT(!target.glow.composite(empty, target.viewport, target.mask));
		TS_ASSERT(!target.glow.composite(target.frame, Common::Rect(), target.mask));
		TS_ASSERT(!target.glow.composite(target.frame, Common::Rect(-1, 0, 159, 128), target.mask));
		TS_ASSERT(!target.glow.composite(target.frame, Common::Rect(7, 0, 167, 128), target.mask));
		TS_ASSERT(!target.glow.composite(target.frame, Common::Rect(0, 9, 160, 137), target.mask));
		target.frame.pitch = kPitch - 2;
		TS_ASSERT(!target.composite());
		target.frame.pitch = 0x7fffffff;
		TS_ASSERT(!target.composite());
		target.frame.pitch = kPitch;
		target.frame.format = Graphics::PixelFormat::createFormatCLUT8();
		TS_ASSERT(!target.composite());
		target.frame.format = Graphics::PixelFormat::createFormatRGBA32();
		target.mask.push_back(1);
		TS_ASSERT(!target.composite());
		target.mask.resize(kWidth * kHeight * 4 - 1);
		TS_ASSERT(!target.composite());
		target.mask.clear();
		TS_ASSERT(!target.composite());
		target.mask.resize(8 * 9 * 4);
		TS_ASSERT(!target.glow.composite(target.frame, Common::Rect(8, 9), target.mask));
		TS_ASSERT(!target.glow.composite(target.frame, Common::Rect(9, 8), target.mask));
		TS_ASSERT_EQUALS(target.data, before);
	}
};
