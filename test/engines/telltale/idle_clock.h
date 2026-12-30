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
#include "telltale/idle_clock.h"

class TelltaleIdleClockTestSuite : public CxxTest::TestSuite {
public:
	void testScenePhaseIsReproducibleAndScalesWithDuration() {
		using namespace Telltale;
		IdleClock a, b;
		PropertyValue scale, start;
		scale.type = PropertyValue::kRange;
		scale.components[0] = .75f;
		scale.components[1] = 1.25f;
		start.type = PropertyValue::kFloat;
		start.components[0] = -1;
		const uint64 key = 0x400000000000c000ULL;
		TS_ASSERT(a.configure(&scale, &start, key));
		TS_ASSERT(b.configure(&scale, &start, key));
		TS_ASSERT_EQUALS(a.rate(), .875f);
		TS_ASSERT_EQUALS(a.elapsed(0, 8), 6);
		TS_ASSERT_EQUALS(a.elapsed(4, 8), 9.5f);
		TS_ASSERT_EQUALS(a.elapsed(4, 4), 6.5f);
		TS_ASSERT_EQUALS(a.elapsed(4, 8), b.elapsed(4, 8));
		TS_ASSERT(b.configure(&scale, &start, key + 1));
		TS_ASSERT_DIFFERS(a.elapsed(4, 8), b.elapsed(4, 8));
	}

	void testForcedStartInSecondsAndExplicitRestart() {
		using namespace Telltale;
		IdleClock clock;
		TS_ASSERT_EQUALS(clock.elapsed(2, 8), 2);
		PropertyValue scale, start;
		scale.type = PropertyValue::kRange;
		scale.components[0] = scale.components[1] = 2;
		start.type = PropertyValue::kFloat;
		start.components[0] = .5f;
		TS_ASSERT(clock.configure(&scale, &start, 1));
		TS_ASSERT_EQUALS(clock.elapsed(3, 6), 6.5f);
		clock.restart(2.75f);
		TS_ASSERT_EQUALS(clock.elapsed(2, 6), 0);
		TS_ASSERT_EQUALS(clock.elapsed(2.75f, 6), 0);
		TS_ASSERT_EQUALS(clock.elapsed(3, 6), .25f);
		TS_ASSERT_EQUALS(clock.rate(), 1);
	}

	void testRejectsInvalidClockSettings() {
		using namespace Telltale;
		IdleClock clock;
		PropertyValue scale;
		scale.type = PropertyValue::kRange;
		scale.components[1] = 1;
		TS_ASSERT(!clock.configure(&scale, nullptr, 0));
		scale.components[0] = 2;
		TS_ASSERT(!clock.configure(&scale, nullptr, 0));
		scale.components[1] = 101;
		TS_ASSERT(!clock.configure(&scale, nullptr, 0));
		TS_ASSERT(!clock.configure(nullptr, &scale, 0));
		TS_ASSERT(clock.configure(nullptr, nullptr, 1));
		TS_ASSERT_EQUALS(clock.elapsed(7, 8), 7);
	}
};
