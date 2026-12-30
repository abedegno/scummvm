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
#include "test/engines/telltale/input_fixture.h"
#include "telltale/input_map.h"

class TelltaleInputMapTestSuite : public CxxTest::TestSuite {
public:
	void testNamedCallbacksAndPhases() {
		Telltale::InputMap map;
		Telltale::Diagnostic error;
		TS_ASSERT(map.parse(TelltaleFixtures::inputFixture(), error));
		TS_ASSERT_EQUALS(map.name(), "Demo.imap");
		TS_ASSERT_EQUALS(map.action(800, 0), "RollOn");
		TS_ASSERT_EQUALS(map.action(800, 1), "RollOff");
		TS_ASSERT(map.action(27, 0).empty());
	}

	void testMalformedMapDoesNotReplaceBindings() {
		Telltale::InputMap map;
		Telltale::Diagnostic error;
		const auto good = TelltaleFixtures::inputFixture();
		TS_ASSERT(map.parse(good, error));
		for (uint n = 0; n < good.size(); ++n) {
			TS_ASSERT(!map.parse(Telltale::ByteBuffer(good.data(), n), error));
			TS_ASSERT(!error.code.empty());
		}
		for (uint offset : {0u, 4u, 16u, 24u, 32u, 36u, 45u, 53u, 57u, 61u, 71u, 79u}) {
			auto bad = good;
			bad[offset] = 255;
			TS_ASSERT(!map.parse(bad, error));
		}
		auto duplicate = good;
		duplicate[71] = 0;
		TS_ASSERT(!map.parse(duplicate, error));
		auto tail = good;
		tail.push_back(0);
		TS_ASSERT(!map.parse(tail, error));
		TS_ASSERT_EQUALS(map.action(800, 1), "RollOff");
	}
};
