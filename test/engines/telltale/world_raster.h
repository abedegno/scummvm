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
#include "telltale/world_raster.h"

class TelltaleWorldRasterTestSuite : public CxxTest::TestSuite {
	using Point = Telltale::WorldPoint;
	using Material = Telltale::WorldPaint;
	using Raster = Telltale::WorldRaster;
	using Image = Telltale::RGBAImage;

	struct Target {
		byte data[8 * 36] = {};
		Graphics::Surface frame;
		Raster raster;
		Target() {
			frame.init(8, 8, 36, data, Graphics::PixelFormat::createFormatRGBA32());
			raster.begin(frame, Common::Rect(1, 1, 7, 7), 1, 1);
		}
		byte *pixel(int x, int y) { return data + 36 * y + 4 * x; }
	};

	static Image solid(byte r, byte g, byte b, byte a = 255) {
		Image image;
		image.width = image.height = 1;
		const byte pixels[] = {r, g, b, a};
		image.pixels = Telltale::ByteBuffer(pixels, sizeof(pixels));
		return image;
	}

	static void quad(Target &target, const Image &image, const Material &paint, float z = 1) {
		const float s = 5 * z;
		Point a(s, s, z, 0, 0), b(-s, s, z, 1, 0), c(-s, -s, z, 1, 1), d(s, -s, z, 0, 1);
		target.raster.triangle(image, paint, a, b, c);
		target.raster.triangle(image, paint, a, d, c);
	}

public:
	void testBackFacesDoNotObscureOrBlockPickingThroughWalls() {
		Target target;
		Material paint;
		paint.actor = 1;
		quad(target, solid(71, 72, 73), paint, 4);

		const Point a(8, 8, 2, 0, 0), b(-8, 8, 2, 0, 0), c(0, -8, 2, 0, 0);
		const auto wall = solid(100, 0, 0);
		paint.actor = 2;
		paint.cullBack = true;
		target.raster.triangle(wall, paint, a, b, c);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 71);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 1u);
		target.raster.triangle(wall, paint, a, c, b);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 100);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 2u);
	}

	void testSelectionVolumesRespectDepthAndLeaveThePictureUntouched() {
		Target target;
		Material paint;
		paint.actor = 11;
		quad(target, solid(17, 34, 51), paint, 3);
		byte before[sizeof(target.data)];
		memcpy(before, target.data, sizeof(before));
		paint.pickOnly = true;
		paint.actor = 12;
		quad(target, solid(255, 255, 255), paint, 4);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 11U);
		quad(target, solid(255, 255, 255), paint, 2);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 12U);
		paint.actor = 13;
		quad(target, solid(255, 255, 255), paint, 2.5f);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 12U);
		TS_ASSERT_SAME_DATA(target.data, before, sizeof(before));
	}

	void testChildUseAreaCanPassItsDisabledParentWithoutPassingOtherOccluders() {
		Target target;
		Material parent;
		parent.writePickDepth = false;
		quad(target, solid(30, 30, 30), parent, 2);

		Material child;
		child.pickOnly = true;
		child.actor = 12;
		quad(target, solid(255, 255, 255), child, 3);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 12U);

		Target blocked;
		quad(blocked, solid(30, 30, 30), parent, 2);
		Material unrelated;
		quad(blocked, solid(10, 10, 10), unrelated, 1.5f);
		quad(blocked, solid(255, 255, 255), child, 3);
		TS_ASSERT_EQUALS(blocked.raster.pick(4, 4), 0U);
	}

	void testJointAttachedSiblingCanPassThroughOnlyItsAssembly() {
		Target target;
		Material assembly;
		assembly.writePickDepth = false;
		quad(target, solid(30, 30, 30), assembly, 2);
		quad(target, solid(60, 60, 60), assembly, 1.5f); // Joint-attached mounted mesh.

		Material wheel;
		wheel.pickOnly = true;
		wheel.actor = 17;
		quad(target, solid(255, 255, 255), wheel, 3);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 17U);

		Material unrelated;
		quad(target, solid(10, 10, 10), unrelated, 1.25f);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 0U);
	}

	void testMipmapBudgetAndRectangularLevels() {
		auto image = solid(0, 0, 0);
		image.width = 4;
		image.height = 2;
		image.pixels.resize(32);
		for (uint i = 0; i < 8; ++i) {
			byte *p = image.pixels.data() + i * 4;
			p[0] = (i & 1) ? 255 : 0;
			p[1] = i < 4 ? 0 : 64;
			p[2] = (i & 2) ? 200 : 100;
			p[3] = 255;
		}
		TS_ASSERT(!image.makeMipmaps(43));
		TS_ASSERT_EQUALS(image.lastLevel(), 0U);
		TS_ASSERT(image.makeMipmaps(44));
		TS_ASSERT_EQUALS(image.byteSize(), 44U);
		TS_ASSERT_EQUALS(image.lastLevel(), 2U);
		if (image.lastLevel() != 2)
			return;
		TS_ASSERT_EQUALS(image.level(0).pixels[0], 0);
		TS_ASSERT_EQUALS(image.level(1).width, 2U);
		TS_ASSERT_EQUALS(image.level(1).height, 1U);
		TS_ASSERT_EQUALS(image.level(1).pixels[2], 100);
		TS_ASSERT_EQUALS(image.level(1).pixels[6], 200);
		const byte pixel[] = {128, 32, 150, 255};
		TS_ASSERT_EQUALS(image.level(2).pixels, Telltale::ByteBuffer(pixel, sizeof(pixel)));
		TS_ASSERT(!image.makeMipmaps(42));
		TS_ASSERT_EQUALS(image.lastLevel(), 2U);
		image.pixels.pop_back();
		TS_ASSERT(!image.makeMipmaps(44));
	}

	void testMinifiedCheckerboardFiltersInBothAxes() {
		Image image;
		image.width = image.height = 8;
		image.pixels.resize(8 * 8 * 4);
		for (uint i = 0; i < 64; ++i) {
			byte *p = image.pixels.data() + i * 4;
			p[0] = i & 1 ? 255 : 0;
			p[1] = i & 8 ? 255 : 0;
			p[2] = 0;
			p[3] = 255;
		}
		Target target;
		Material paint;
		paint.tile = true;
		paint.actor = 9;
		// At the centre the base level is a pure black texel. Minify
		// by two along either axis to pick the half-resolution image.
		for (int axis = 0; axis < 2; ++axis) {
			const float u = axis ? .25f : 1, v = axis ? 1 : .25f;
			Point a(4, 4, 1, .0625f - u, .0625f - v);
			Point b(-12, 4, 1, .0625f + 3 * u, .0625f - v);
			Point c(4, -12, 1, .0625f - u, .0625f + 3 * v);
			auto mipped = image;
			TS_ASSERT(mipped.makeMipmaps(512));
			target.raster.triangle(image, paint, a, b, c);
			TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 0);
			target.raster.triangle(mipped, paint, a, b, c);
			TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 128);
			TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 128);
			TS_ASSERT_EQUALS(target.raster.pick(4, 4), 9U);
		}
	}

	void testMappedMaterialFiltersBakedLightBeforeApplyingItsResponse() {
		Target target;
		Material paint;
		auto map = solid(0, 0, 255);
		map.width = 2;
		map.pixels.push_back(solid(255, 0, 255).pixels);
		paint.lightmap = &map;
		paint.mapped = true;
		Point a(5, 5, 1, 0, 0), b(-5, 5, 1, 0, 0), c(0, -5, 1, 0, 0);
		a.u1 = b.u1 = c.u1 = .5f;
		a.red = b.red = c.red = 0;
		a.green = b.green = c.green = 2;
		a.blue = b.blue = c.blue = .25f;
		target.raster.triangle(solid(200, 100, 100), paint, a, b, c);
		// Half intensity becomes .325. The endpoints remain black and white.
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 65);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 200);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[2], 125);
	}

	void testLightMapUsesSecondCoordinateAndPreservesCoverage() {
		Target target;
		Material paint;
		auto map = solid(0, 0, 0);
		map.width = 2;
		map.pixels.push_back(solid(128, 64, 32, 0).pixels);
		paint.lightmap = &map;
		paint.actor = 4;
		Point a(5, 5, 1, 0, 0), b(-5, 5, 1, 0, 0), c(0, -5, 1, 0, 0);
		a.u1 = b.u1 = c.u1 = .75f;
		a.green = b.green = c.green = .5f;
		a.blue = b.blue = c.blue = .25f;
		target.raster.triangle(solid(100, 100, 100), paint, a, b, c);
		// Baked irradiance adds to the full, independent live intensity.
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 150);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 75);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[2], 38);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 4u);
		map.width = 4;
		paint.actor = 9;
		quad(target, solid(99, 99, 99), paint);
		TS_ASSERT_EQUALS(target.raster.pick(3, 3), 4u);
	}

	void testGlowUsesOnlyVisibleMarkedFragmentsAndPreservesOwners() {
		Graphics::Surface frame;
		frame.create(80, 80, Graphics::PixelFormat::createFormatRGBA32());
		const Common::Rect view(8, 8, 72, 72);
		Raster raster;
		Material emission, wall;
		emission.writeDepth = false;
		emission.blend = Material::kAdditive;
		wall.actor = 13;
		const auto light = solid(0, 128, 0, 128);
		const auto dark = solid(5, 5, 5);
		auto draw = [&](float z, const Image &image, const Material &paint) {
			raster.triangle(image, paint, Point(16 * z, 16 * z, z, 0, 0),
			                Point(-16 * z, 16 * z, z, 0, 0), Point(0, -16 * z, z, 0, 0));
		};
		for (int i = 0; i < 4; ++i) {
			frame.fillRect(Common::Rect(80, 80), frame.format.RGBToColor(0, 0, 0));
			TS_ASSERT(raster.begin(frame, view, 1, 1));
			emission.glow = i != 3;
			if (i == 0)
				draw(1, dark, wall);
			draw(2, light, emission);
			if (i == 1)
				draw(1, dark, wall);
			TS_ASSERT(raster.finish());
			// A wall in front, drawn in either order, blocks the halo.
			const byte *edge = (const byte *)frame.getBasePtr(55, 40);
			TS_ASSERT_EQUALS(edge[1] > 0, i == 2);
			TS_ASSERT_EQUALS(edge[0], 0);
			TS_ASSERT_EQUALS(((const byte *)frame.getBasePtr(5, 40))[1], 0);
			TS_ASSERT_EQUALS(raster.pick(40, 40), i < 2 ? 13u : 0u);
			TS_ASSERT_EQUALS(raster.pick(55, 40), 0u);
		}
		frame.free();
	}

	void testSharedBatchInterfaceRejectsBadIndices() {
		Target target;
		Material paint;
		auto image = solid(27, 73, 196);
		Telltale::WorldRenderer &renderer = target.raster;
		Common::Array<Point> vertices;
		vertices.push_back(Point(5, 5, 1, 0, 0));
		vertices.push_back(Point(-5, 5, 1, 0, 0));
		vertices.push_back(Point(0, -5, 1, 0, 0));
		uint16 indices[] = {0, 1, 3};
		TS_ASSERT(!renderer.batch(image, paint, vertices, indices, 3));
		TS_ASSERT(!renderer.batch(image, paint, vertices, indices, 2));
		TS_ASSERT(!renderer.batch(image, paint, vertices, nullptr, 3));
		indices[2] = 2;
		paint.actor = 316;
		TS_ASSERT(renderer.batch(image, paint, vertices, indices, 3));
		TS_ASSERT(renderer.finish());
		TS_ASSERT_EQUALS(renderer.pick(4, 4), 316u);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 73);
	}

	void testDepthOwnerAndReset() {
		Target target;
		Material paint;
		paint.actor = 7;
		quad(target, solid(14, 15, 16), paint, 2);
		paint.actor = 9;
		quad(target, solid(43, 33, 25), paint, 3);
		TS_ASSERT_EQUALS(target.raster.pick(3, 4), 7u);
		TS_ASSERT_EQUALS(target.pixel(3, 4)[0], 14);
		TS_ASSERT_EQUALS(target.raster.pick(8, 0), 0u);
		TS_ASSERT_EQUALS(target.raster.pick(-1, -1), 0u);
		TS_ASSERT(target.raster.begin(target.frame, Common::Rect(8, 8), 1, 1));
		TS_ASSERT_EQUALS(target.raster.pick(3, 4), 0u);
		quad(target, solid(66, 10, 2), paint, 10);
		TS_ASSERT_EQUALS(target.raster.pick(3, 4), 9u);
		TS_ASSERT_EQUALS(target.pixel(3, 4)[0], 66);
	}

	void testOverlayCanBypassDepthWithoutClearingHit() {
		Target target;
		Material paint;
		paint.actor = 7;
		quad(target, solid(1, 2, 3), paint);
		paint.actor = 0;
		paint.testDepth = false;
		paint.writeDepth = false;
		quad(target, solid(99, 99, 99), paint, 10);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 99);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 7u);
		paint.testDepth = true;
		paint.writeDepth = true;
		paint.actor = 8;
		quad(target, solid(9, 10, 11), paint, 2);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 99);
		TS_ASSERT_EQUALS(target.raster.pick(4, 4), 7u);
	}

	void testAlphaAndSharedEdges() {
		Target target;
		Material paint;
		paint.writeDepth = false;
		quad(target, solid(255, 0, 0, 128), paint);
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 9; ++x)
				TS_ASSERT_EQUALS(target.pixel(x, y)[0], x > 0 && x < 7 && y > 0 && y < 7 ? 128 : 0);
		}
		paint.blend = Material::kAdditive;
		quad(target, solid(148, 78, 7), paint, 3);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 255);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 78);
	}

	void testMultiplyDecalUsesWhiteAsNeutralAndHonoursOpacity() {
		Target target;
		Material paint;
		paint.writeDepth = false;
		quad(target, solid(200, 100, 80), paint);
		paint.blend = Material::kMultiply;
		quad(target, solid(255, 128, 0), paint);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 200);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 50);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[2], 0);
		quad(target, solid(0, 255, 255, 128), paint);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 100);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[1], 50);
	}

	void testCutoutDoesNotWriteDepthOrPick() {
		Target target;
		Material paint;
		paint.alphaTest = 128;
		paint.actor = 5;
		quad(target, solid(1, 2, 3, 84), paint, 1);
		TS_ASSERT_EQUALS(target.raster.pick(3, 3), 0u);
		paint.actor = 8;
		quad(target, solid(2, 100, 33), paint, 2);
		TS_ASSERT_EQUALS(target.pixel(3, 3)[1], 100);
		TS_ASSERT_EQUALS(target.raster.pick(3, 3), 8u);
	}

	void testNearClipInterpolates() {
		Target target;
		Material paint;
		const auto image = solid(120, 130, 140);
		Point a(6, 4, 2, 0, 0), b(-6, 4, 2, 0, 0), c(0, -4, 0, 0, 1);
		c.alpha = 0;
		target.raster.triangle(image, paint, a, b, c);
		TS_ASSERT_EQUALS(target.pixel(4, 3)[0], 80);
		TS_ASSERT_EQUALS(target.pixel(4, 5)[0], 0);
		quad(target, solid(1, 2, 3), paint, .99f);
		TS_ASSERT_EQUALS(target.pixel(4, 3)[0], 80);
	}

	void testPerspectiveAndWrap() {
		Target target;
		Material paint;
		Image image;
		image.width = 2;
		image.height = 1;
		const byte pixels[] = {200, 0, 0, 255, 0, 200, 0, 255};
		image.pixels = Telltale::ByteBuffer(pixels, sizeof(pixels));
		// At (4, 3) the two depths contribute with screen weights of 1/2
		// and reciprocal depths of 1 and 1/3. The sampled u is 3/8.
		Point a(2, 2, 1, .25f, 0), b(-6, 6, 3, .75f, 0), c(2, -2, 1, .25f, 0);
		target.raster.triangle(image, paint, a, b, c);
		TS_ASSERT_EQUALS(target.pixel(4, 3)[0], 150);
		TS_ASSERT_EQUALS(target.pixel(4, 3)[1], 50);
		paint.tile = true;
		a.u = b.u = c.u = -.25f;
		target.raster.triangle(image, paint, a, b, c);
		TS_ASSERT_EQUALS(target.pixel(4, 3)[1], 200);
	}

	void testInvalidTargetOrSourceDisablesWrites() {
		Target target;
		Material paint;
		Image image = solid(1, 2, 3);
		image.height = 2;
		quad(target, image, paint);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 0);
		TS_ASSERT(!target.raster.begin(target.frame, Common::Rect(8, 8), 1, 0));
		quad(target, solid(2, 5, 8), paint);
		TS_ASSERT_EQUALS(target.pixel(4, 4)[0], 0);
	}
};
