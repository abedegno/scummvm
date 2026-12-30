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

#ifndef TELLTALE_BLOWFISH_H
#define TELLTALE_BLOWFISH_H

#include "telltale/diagnostic.h"

namespace Telltale {

class Blowfish {
public:
	// The caller owns the returned cipher. Keys must contain 1 to 56 bytes.
	// Modified mode reads little-endian halves. Standard mode reads big-endian halves.
	static Blowfish *create(const byte *key, uint32 keySize, bool modified, Diagnostic &error);

	// Decrypt complete blocks in place, leaving any incomplete tail unchanged.
	bool decrypt(byte *data, uint32 size, Diagnostic &error) const;

private:
	Blowfish(const byte *key, uint32 keySize, bool modified);

	// Key expansion always uses the standard round order.
	void expandPair(uint32 &left, uint32 &right) const;
	uint32 roundFunction(uint32 value) const;

	uint32 _p[18];
	uint32 _s[4][256];
	const bool _modified;
};

} // End of namespace Telltale

#endif
