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

#ifndef TEST_TELLTALE_INPUT_FIXTURE_H
#define TEST_TELLTALE_INPUT_FIXTURE_H

#include "test/engines/telltale/fixtures.h"

namespace TelltaleFixtures {

inline void inputName(Telltale::ByteBuffer &data, const char *text) {
	uint n = strlen(text);
	TelltaleFixtures::word(data, n);
	data.push_back(Telltale::ByteBuffer((const byte *)text, n));
}

inline Telltale::ByteBuffer inputFixture(const char *filename = "Demo.imap") {
	using namespace TelltaleFixtures;
	Telltale::ByteBuffer data((const byte *)"ERTM", 4);
	for (uint32 value : {2u, 0x690a89e6u, 0xe4e87e07u, 0x4b417cdau, 0x67fc91b4u, 0xfc21c326u, 0xf88368fau})
		word(data, value);
	inputName(data, filename);
	word(data, 2);
	word(data, 800); word(data, 0); inputName(data, "RollOn");
	word(data, 800); word(data, 1); inputName(data, "RollOff");
	return data;
}

} // End of namespace TelltaleFixtures

#endif
