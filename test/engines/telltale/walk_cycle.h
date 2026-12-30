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
#include "telltale/walk_cycle.h"

class TelltaleWalkCycleTestSuite : public CxxTest::TestSuite {
	using Cycle = Telltale::WalkCycle;
	using Clock = Telltale::WalkClock;

	static Cycle cycle() {
		Cycle result;
		result.duration = 1;
		result.speed = 2;
		result.contacts.push_back(.25f);
		result.contacts.push_back(.75f);
		return result;
	}

public:
	void testDistanceDrivesTheStrideAndZeroTravelOnlyFades() {
		const auto gait = cycle();
		Clock clock;
		Common::Array<float> steps;
		TS_ASSERT(clock.advance(gait, .05f, .2f, 1, .15f, .2f, steps));
		TS_ASSERT_DELTA(clock.phase(), .1f, .00001f);
		TS_ASSERT_DELTA(clock.weight(), 1.f / 3, .00001f);
		TS_ASSERT(clock.advance(gait, .1f, .6f, 1, .15f, .2f, steps));
		TS_ASSERT_DELTA(clock.phase(), .4f, .00001f);
		TS_ASSERT_DELTA(clock.weight(), 1, .00001f);
		TS_ASSERT_EQUALS(steps.size(), 1u);
		TS_ASSERT_DELTA(steps.front(), .05f, .00001f);
		TS_ASSERT(clock.advance(gait, .1f, 0, 1, .15f, .2f, steps));
		TS_ASSERT(steps.empty());
		TS_ASSERT_DELTA(clock.phase(), .4f, .00001f);
		TS_ASSERT_DELTA(clock.weight(), .5f, .00001f);
		TS_ASSERT(clock.advance(gait, .1f, 0, 1, .15f, .2f, steps));
		TS_ASSERT_EQUALS(clock.weight(), 0);
		TS_ASSERT(steps.empty());
	}

	void testCoarseFramesDeliverEachContactOnceIncludingTheEndpoint() {
		const auto gait = cycle();
		Clock clock;
		Common::Array<float> steps;
		TS_ASSERT(clock.advance(gait, .5f, 2.5f, 0, 0, 0, steps));
		TS_ASSERT_EQUALS(steps.size(), 3u);
		if (steps.size() != 3)
			return;
		TS_ASSERT_DELTA(steps[0], .4f, .00001f);
		TS_ASSERT_DELTA(steps[1], .2f, .00001f);
		TS_ASSERT_EQUALS(steps[2], 0);
		TS_ASSERT_EQUALS(clock.weight(), 1);
		TS_ASSERT_EQUALS(clock.phase(), .25f);
		TS_ASSERT(clock.advance(gait, .1f, .25f, 0, 0, 0, steps));
		TS_ASSERT(steps.empty());
		TS_ASSERT_EQUALS(clock.phase(), .375f);
	}

	void testClampAndCycleChangeKeepNormalizedPhase() {
		auto gait = cycle();
		Clock clock;
		Common::Array<float> steps;
		TS_ASSERT(clock.advance(gait, .125f, .0625f, 1, 0, 0, steps));
		TS_ASSERT_EQUALS(clock.phase(), .125f);
		gait.duration = .5f;
		gait.speed = 4;
		TS_ASSERT(clock.advance(gait, .125f, .25f, 0, 0, 0, steps));
		TS_ASSERT_EQUALS(clock.phase(), .25f);
		TS_ASSERT_EQUALS(steps.size(), 1u);
		TS_ASSERT(clock.advance(gait, .25f, 0, 0, 0, 0, steps));
		TS_ASSERT_EQUALS(clock.weight(), 0);
	}

	void testPausedAndInvalidMotionCannotGenerateContacts() {
		auto gait = cycle();
		Clock clock;
		Common::Array<float> steps;
		TS_ASSERT(clock.advance(gait, 0, .5f, 1, .15f, .2f, steps));
		TS_ASSERT_EQUALS(clock.weight(), 0);
		TS_ASSERT_EQUALS(clock.phase(), 0);
		TS_ASSERT(!clock.advance(gait, .1f, -.1f, 0, 0, 0, steps));
		TS_ASSERT(!clock.advance(gait, .1f, 10000.f, 0, 0, 0, steps));
		gait.speed = 0;
		TS_ASSERT(!clock.advance(gait, .1f, .5f, 0, 0, 0, steps));
		TS_ASSERT(steps.empty());
		TS_ASSERT_EQUALS(clock.phase(), 0);
	}
};
