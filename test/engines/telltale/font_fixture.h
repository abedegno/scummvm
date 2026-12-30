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


#ifndef TEST_TELLTALE_FONT_FIXTURE_H
#define TEST_TELLTALE_FONT_FIXTURE_H

#include "common/endian.h"
#include "telltale/diagnostic.h"

namespace TelltaleFixtures {

inline Telltale::ByteBuffer testFont() {
	const uint atlas = 92 + 256 * 20;
	Telltale::ByteBuffer bytes(atlas + 4 + 2 * 13 + 69 + 128 + 32, 0);
	byte *p = bytes.data();
	memcpy(p, "ERTM", 4);
	WRITE_LE_UINT32(p + 4, 5);
	const uint64 types[] = {0x9a3a4a9e63375381ULL, 0xab4bfa2304c2292cULL, 0x53a0b3aa86983895ULL, 0x3e249e7e6f38cce2ULL, 0x84283cb979d71641ULL};
	const uint32 versions[] = {0x864dcb69, 0x6a38d623, 0xcb8abb04, 0xf2c065b5, 0x1d4adba7};
	for (uint i = 0; i < 5; ++i) {
		WRITE_LE_UINT64(p + 8 + 12 * i, types[i]);
		WRITE_LE_UINT32(p + 16 + 12 * i, versions[i]);
	}
	WRITE_LE_UINT32(p + 68, 7);
	memcpy(p + 72, "Example1", 8);
	WRITE_LE_UINT32(p + 80, 0x40800000); // Four-pixel line.
	WRITE_LE_UINT32(p + 84, 0x3f000000);
	WRITE_LE_UINT32(p + 88, 256);
	for (uint i = 0; i < 256; ++i) {
		byte *glyph = p + 92 + i * 20;
		WRITE_LE_UINT32(glyph + 8, i == 'a' ? 0x3f000000 : 0);
		WRITE_LE_UINT32(glyph + 16, 0x3f800000);
	}
	p += atlas;
	WRITE_LE_UINT32(p, 1);
	for (uint i = 0; i < 2; ++i) {
		p += i ? 13 : 4;
		WRITE_LE_UINT32(p, 9);
		memcpy(p + 4, "atlas.tga", 9);
	}
	p += 13;
	memcpy(p, "101110", 6);
	WRITE_LE_UINT32(p + 6, 1);
	memcpy(p + 10, "DXT5", 4);
	WRITE_LE_UINT32(p + 14, 8);
	WRITE_LE_UINT32(p + 18, 4);
	p[30] = '0';
	WRITE_LE_UINT32(p + 35, 1);
	WRITE_LE_UINT32(p + 47, 2);
	memcpy(p + 55, "00", 2);
	WRITE_LE_UINT32(p + 61, 1);
	WRITE_LE_UINT32(p + 65, 160);
	p += 69;
	memcpy(p, "DDS ", 4);
	WRITE_LE_UINT32(p + 4, 124);
	WRITE_LE_UINT32(p + 8, 0x1007);
	WRITE_LE_UINT32(p + 12, 4);
	WRITE_LE_UINT32(p + 16, 8);
	WRITE_LE_UINT32(p + 76, 32);
	WRITE_LE_UINT32(p + 80, 4);
	memcpy(p + 84, "DXT5", 4);
	WRITE_LE_UINT32(p + 108, 0x1000);
	p[128] = 255;
	WRITE_LE_UINT16(p + 136, 0xffff);
	return bytes;
}

} // End of namespace TelltaleFixtures

#endif
