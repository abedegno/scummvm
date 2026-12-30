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
#include "telltale/world_light.h"

class TelltaleWorldLightTestSuite : public CxxTest::TestSuite {
	using Vec = Math::Vector3d;

public:
	void testAmbientAndDirectionalUseSeparateTerms() {
		Telltale::WorldLightGroup group;
		group.ambient = Vec(.2f, .1f, .01f);
		Telltale::WorldLight sun;
		sun.directional = true;
		sun.origin = Vec(0, -1, 0);
		sun.color = Vec(1, .4f, -.2f);
		group.lights.push_back(sun);
		const Vec p(3, 4, 5);
		const Vec upper = group.shade(p, Vec(0, 1, 0));
		const Vec lower = group.shade(p, Vec(0, -1, 0));
		TS_ASSERT_DELTA(upper.x(), .2f, .0001f);
		TS_ASSERT_DELTA(lower.y(), .5f, .0001f);
		TS_ASSERT_EQUALS(lower.z(), 0.f);
	}

	void testMappedMaterialAttenuatesInRangeAndKeepsFlashIntensity() {
		Telltale::WorldLightGroup group;
		group.ambient = Vec(.2f, .1f, 0);
		Telltale::WorldLight lamp;
		lamp.origin = Vec(0, 0, 0);
		lamp.color = Vec(1, .4f, .2f);
		lamp.minimum = 2;
		lamp.maximum = 4;
		group.lights.push_back(lamp);
		lamp.directional = true;
		lamp.origin = Vec(0, 0, 1);
		lamp.color = Vec(1.5f, 0, -2);
		group.lights.push_back(lamp);

		const Vec normal(0, 0, 1);
		const Vec middle(0, 0, -3);
		const auto mapped = group.shade(middle, normal, true);
		TS_ASSERT_DELTA(mapped.x(), 1.95f, .0001f);
		TS_ASSERT_DELTA(mapped.y(), .2f, .0001f);
		TS_ASSERT_EQUALS(mapped.z(), 0.f);
		TS_ASSERT_DELTA(group.shade(Vec(0, 0, -2), normal, true).x(), 2.7f, .0001f);
		TS_ASSERT_DELTA(group.shade(Vec(0, 0, -4), normal, true).x(), 1.7f, .0001f);
		TS_ASSERT_EQUALS(group.shade(middle, normal).x(), 1.f);
	}

	void testPointLightRangeAndNormal() {
		Telltale::WorldLightGroup group;
		Telltale::WorldLight lamp;
		lamp.origin = Vec(0, 0, 0);
		lamp.color = Vec(1, .4f, .2f);
		lamp.minimum = 2;
		lamp.maximum = 4;
		group.lights.push_back(lamp);
		const Vec n(0, 0, 1);
		TS_ASSERT_EQUALS(group.shade(Vec(0, 0, 1), n).x(), 0.f);
		TS_ASSERT_EQUALS(group.shade(Vec(0, 0, 0), n).x(), 0.f);
		TS_ASSERT_EQUALS(group.shade(Vec(0, 0, -1), n).x(), 1.f);
		TS_ASSERT_DELTA(group.shade(Vec(0, 0, -3), n).y(), .2f, .0001f);
		TS_ASSERT_EQUALS(group.shade(Vec(0, 0, -4), n).x(), 0.f);
		group.lights[0].minimum = 4;
		TS_ASSERT_EQUALS(group.shade(Vec(0, 0, -3), n).x(), 1.f);
	}
};
