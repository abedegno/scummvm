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

#include "common/rect.h"
#include "graphics/surface.h"
#include "telltale/ui_raster.h"

class TelltaleUIRasterTestSuite : public CxxTest::TestSuite {
	using Image = Telltale::RGBAImage;
	using Tint = Telltale::UITint;
	using Vertex = Telltale::UIVertex;
	using Raster = Telltale::UIRaster;

	// Deliberately unaligned pixels with padding before, between and after the rows.
	struct Target {
		enum { kPitch = 19 };
		byte bytes[1 + 4 * kPitch];
		Graphics::Surface frame;

		Target() {
			memset(bytes, 0, sizeof(bytes));
			frame.init(4, 4, kPitch, bytes + 1, Graphics::PixelFormat::createFormatRGBA32());
		}

		byte *pixel(int x, int y) { return bytes + 1 + kPitch * y + 4 * x; }
	};

	static Image solid(byte r, byte g, byte b, byte a = 255) {
		Image image;
		image.width = image.height = 1;
		const byte rgba[] = {r, g, b, a};
		image.pixels = Telltale::ByteBuffer(rgba, sizeof(rgba));
		return image;
	}

	static Image ramp() {
		Image image;
		image.width = image.height = 2;
		const byte rgba[] = {0, 0, 0, 255, 208, 0, 0, 255, 0, 208, 0, 255, 208, 208, 192, 255};
		image.pixels = Telltale::ByteBuffer(rgba, sizeof(rgba));
		return image;
	}

	static void draw(Target &target, const Image &image, const Tint &tint = Tint()) {
		Raster::triangle(target.frame, Common::Rect(4, 4), image,
		                 {0, 0, 1, 0, 0}, {4, 0, 1, 1, 0}, {0, 4, 1, 0, 1}, tint);
	}

	static void check(const byte *p, int red, int green, int blue, int alpha = 255) {
		TS_ASSERT_EQUALS((int)p[0], red);
		TS_ASSERT_EQUALS((int)p[1], green);
		TS_ASSERT_EQUALS((int)p[2], blue);
		TS_ASSERT_EQUALS((int)p[3], alpha);
	}

public:
	void testSharedDiagonalBelongsToOneFaceForEitherWinding() {
		const Vertex a = {0, 0, 1, 0, 0}, b = {4, 0, 1, 1, 0};
		const Vertex c = {4, 4, 1, 1, 1}, d = {0, 4, 1, 0, 1};
		for (bool reverse : {false, true}) {
			Target target;
			const Common::Rect clip(4, 4);
			Raster::triangle(target.frame, clip, solid(200, 0, 0, 128), a, reverse ? c : b, reverse ? b : c, {});
			Raster::triangle(target.frame, clip, solid(0, 100, 0, 128), a, reverse ? d : c, reverse ? c : d, {});
			for (int y = 0; y < 4; ++y)
				for (int x = 0; x < 4; ++x)
					check(target.pixel(x, y), x >= y ? 100 : 0, x >= y ? 0 : 50, 0);
		}
	}

	void testClippedDiagonalIncludesExactCenterTies() {
		Target target;
		const Vertex a = {-10, -10, 1, 0, 0}, b = {9, -10, 1, 1, 0}, c = {9, 9, 1, 1, 1};
		Raster::triangle(target.frame, Common::Rect(4, 4), solid(42, 0, 0), a, b, c, {});
		for (int y = 0; y < 4; ++y)
			for (int x = 0; x < 4; ++x)
				TS_ASSERT_EQUALS(target.pixel(x, y)[0], x >= y ? 42 : 0);
	}

	void testHalfPixelBoundsIncludeOnlyTopAndLeft() {
		Target target;
		const Vertex a = {.5f, .5f, 1, 0, 0}, b = {3.5f, .5f, 1, 1, 0};
		const Vertex c = {3.5f, 3.5f, 1, 1, 1}, d = {.5f, 3.5f, 1, 0, 1};
		const Image image = solid(77, 0, 0);
		Raster::triangle(target.frame, Common::Rect(4, 4), image, a, b, d, {});
		Raster::triangle(target.frame, Common::Rect(4, 4), image, c, b, d, {});
		for (int y = 0; y < 4; ++y)
			for (int x = 0; x < 4; ++x)
				TS_ASSERT_EQUALS(target.pixel(x, y)[0], x < 3 && y < 3 ? 77 : 0);
	}

	void testScissorAndFrameClippingPreserveRowPadding() {
		Target target;
		const Image image = solid(9, 10, 11);
		const Vertex a = {-50000, -50000, 1, 0, 0}, b = {50000, 0, 1, 0, 0}, c = {0, 50000, 1, 0, 0};
		Raster::triangle(target.frame, Common::Rect(-300, 1, 3, 240), image, a, b, c, {});
		Raster::triangle(target.frame, Common::Rect(0, 0, 4, 0), image, a, b, c, {});
		Raster::triangle(target.frame, Common::Rect(5, 0, 7, 2), image, a, b, c, {});
		Target expected;
		const byte color[] = {9, 10, 11, 255};
		for (int y = 1; y < 4; ++y)
			for (int x = 0; x < 3; ++x)
				memcpy(expected.pixel(x, y), color, sizeof(color));
		TS_ASSERT_SAME_DATA(target.bytes, expected.bytes, sizeof(target.bytes));
	}

	void testBilinearAtPixelCentersAndTextureEdges() {
		Target target;
		draw(target, ramp());
		check(target.pixel(0, 0), 0, 0, 0);
		check(target.pixel(2, 0), 156, 0, 0);
		check(target.pixel(1, 1), 52, 52, 12);
		check(target.pixel(0, 2), 0, 156, 0);
		Raster::triangle(target.frame, Common::Rect(4, 4), ramp(),
		                 {0, 0, 1, 3, -1}, {4, 0, 1, 3, -1}, {0, 4, 1, 3, -1}, {});
		check(target.pixel(1, 1), 208, 0, 0);
	}

	void testOneToOneSpriteWithOffsetClipAndMixedAlpha() {
		Target target;
		const Vertex a = {1, 1, 2, 0, 0}, b = {3, 1, 2, 1, 0};
		const Vertex c = {3, 3, 2, 1, 1}, d = {1, 3, 2, 0, 1};
		Image image = ramp();
		image.pixels[7] = 128;
		image.pixels[11] = 0;
		const Common::Rect clip(1, 1, 3, 3);
		Raster::triangle(target.frame, clip, image, a, b, c, {});
		Raster::triangle(target.frame, clip, image, d, a, c, {});
		check(target.pixel(1, 1), 0, 0, 0);
		check(target.pixel(2, 1), 104, 0, 0);
		check(target.pixel(1, 2), 0, 0, 0);
		check(target.pixel(2, 2), 208, 208, 192);
		check(target.pixel(3, 2), 0, 0, 0, 0);

		Raster::triangle(target.frame, Common::Rect(2, 1, 3, 2), image, a, b, c, {});
		check(target.pixel(2, 1), 156, 0, 0);
		check(target.pixel(2, 2), 208, 208, 192);
	}

	void testPerspectiveDividesInterpolatedUVByReciprocalDepth() {
		Target target;
		const Vertex a = {0, 0, 1, .25f, .25f}, b = {4, 0, 2, .75f, .25f}, c = {0, 4, 1, .25f, .75f};
		Raster::triangle(target.frame, Common::Rect(1, 0, 2, 1), ramp(), a, b, c, {});
		// Screen weights 4:3:1 become 8:3:2. The affine sample would be (78, 26, 9).
		check(target.pixel(1, 0), 48, 32, 7);
		check(target.pixel(0, 0), 0, 0, 0, 0);
	}

	void testBilinearAlphaAndTintModulateSourceOver() {
		Target target;
		draw(target, solid(40, 80, 120));
		Image image = ramp();
		image.pixels[3] = 0;
		Raster::triangle(target.frame, Common::Rect(4, 4), image,
		                 {0, 0, 1, .5f, .5f}, {4, 0, 1, .5f, .5f}, {0, 4, 1, .5f, .5f},
		                 {.5f, 1, 2, .5f});
		// Center sample (104, 104, 48) with 3/4 coverage and 1/2 tint alpha.
		check(target.pixel(1, 1), 45, 89, 111);
		draw(target, solid(255, 255, 255, 0));
		check(target.pixel(1, 1), 45, 89, 111);
	}

	void testAdditiveAndClampedGains() {
		Target target;
		draw(target, solid(10, 70, 230));
		draw(target, solid(50, 80, 120, 128), {8, 0, 1, .5f, true});
		check(target.pixel(1, 1), 60, 70, 255);
		draw(target, solid(10, 70, 230), {6, -1, 2, 10});
		check(target.pixel(1, 1), 40, 0, 255);
		draw(target, solid(255, 255, 255), {1, 1, 1, -1});
		check(target.pixel(1, 1), 40, 0, 255);
	}

	void testInvalidVerticesAndTintsDoNotDraw() {
		Target target;
		const Common::Rect clip(4, 4);
		const Image image = solid(1, 2, 3);
		const Vertex a = {0, 0, 1, 0, 0}, b = {4, 0, 1, 1, 0}, c = {0, 4, 1, 0, 1};
		for (uint32 bits : {0x7fc00000U, 0x7f800000U, 0xff800000U}) {
			float bad = READ_FLOAT32(&bits);
			for (float Vertex::*field : {&Vertex::x, &Vertex::y, &Vertex::z, &Vertex::u, &Vertex::v}) {
				Vertex invalid = a;
				invalid.*field = bad;
				Raster::triangle(target.frame, clip, image, invalid, b, c, {});
			}
			for (float Tint::*field : {&Tint::r, &Tint::g, &Tint::b, &Tint::a}) {
				Tint tint;
				tint.*field = bad;
				draw(target, image, tint);
			}
		}
		for (float depth : {-1.f, 0.f})
			Raster::triangle(target.frame, clip, image, a, {4, 0, depth, 1, 0}, c, {});
		Raster::triangle(target.frame, clip, image, a, b, {0, 1.e37f, 1, 0, 1}, {});
		Raster::triangle(target.frame, clip, image, a, {1, 1, 1, 0, 0}, {4, 4, 1, 0, 0}, {});
		Target expected;
		TS_ASSERT_SAME_DATA(target.bytes, expected.bytes, sizeof(target.bytes));
	}

	void testInvalidSourceAndDestinationDoNotDraw() {
		Target target;
		Image image = solid(1, 2, 3);
		image.width = 0x80000001U;
		draw(target, image);
		image.width = 2;
		draw(target, image);
		image.width = 0;
		draw(target, image);
		image.width = 1;
		target.frame.format = Graphics::PixelFormat::createFormatCLUT8();
		draw(target, image);
		target.frame.format = Graphics::PixelFormat::createFormatRGBA32();
		target.frame.pitch = 15;
		draw(target, image);
		target.frame.pitch = 0x7fffffff;
		draw(target, image);
		Target expected;
		TS_ASSERT_SAME_DATA(target.bytes, expected.bytes, sizeof(target.bytes));
	}
};
