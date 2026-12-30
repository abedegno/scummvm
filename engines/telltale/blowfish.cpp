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

#include "telltale/blowfish.h"
#include "telltale/blowfish_constants.h"

#include "common/endian.h"
#include "common/util.h"

namespace Telltale {

namespace {

uint32 readHalf(const byte *data, bool littleEndian) {
	uint32 value;
	memcpy(&value, data, sizeof(value));
	return littleEndian ? FROM_LE_32(value) : FROM_BE_32(value);
}

void writeHalf(byte *data, uint32 value, bool littleEndian) {
	value = littleEndian ? TO_LE_32(value) : TO_BE_32(value);
	memcpy(data, &value, sizeof(value));
}

} // End of anonymous namespace

Blowfish *Blowfish::create(const byte *key, uint32 keySize, bool modified, Diagnostic &error) {
	error.clear();
	if (!key || keySize < 1 || keySize > 56) {
		error.code = "invalid-blowfish-key";
		error.detail = "Blowfish requires a key of 1 to 56 bytes";
		return nullptr;
	}

	return new Blowfish(key, keySize, modified);
}

Blowfish::Blowfish(const byte *key, uint32 keySize, bool modified) : _modified(modified) {
	memcpy(_p, kBlowfishInitialP, sizeof(_p));
	memcpy(_s, kBlowfishInitialS, sizeof(_s));
	if (modified)
		_s[0][118] = SWAP_BYTES_32(_s[0][118]);

	uint32 keyIndex = 0;
	for (uint32 &subkey : _p) {
		uint32 word = 0;
		for (int i = 0; i < 4; ++i) {
			word = (word << 8) | key[keyIndex];
			if (++keyIndex == keySize)
				keyIndex = 0;
		}
		subkey ^= word;
	}

	uint32 left = 0;
	uint32 right = 0;
	for (uint i = 0; i < ARRAYSIZE(_p); i += 2) {
		expandPair(left, right);
		_p[i] = left;
		_p[i + 1] = right;
	}
	for (auto &box : _s) {
		for (uint i = 0; i < ARRAYSIZE(box); i += 2) {
			expandPair(left, right);
			box[i] = left;
			box[i + 1] = right;
		}
	}

	// v7 permutes the expanded P-array only for data blocks.
	if (modified) {
		SWAP(_p[1], _p[3]);
		SWAP(_p[2], _p[4]);
	}
}

uint32 Blowfish::roundFunction(uint32 value) const {
	const uint32 sum = _s[0][value >> 24] + _s[1][(value >> 16) & 0xff];
	return (sum ^ _s[2][(value >> 8) & 0xff]) + _s[3][value & 0xff];
}

void Blowfish::expandPair(uint32 &left, uint32 &right) const {
	for (int i = 0; i < 16; ++i) {
		left ^= _p[i];
		right ^= roundFunction(left);
		SWAP(left, right);
	}
	SWAP(left, right);
	right ^= _p[16];
	left ^= _p[17];
}

bool Blowfish::decrypt(byte *data, uint32 size, Diagnostic &error) const {
	error.clear();
	if (size && !data) {
		error.code = "invalid-blowfish-buffer";
		error.detail = "Blowfish requires a buffer for nonempty input";
		return false;
	}

	for (; size >= 8; size -= 8, data += 8) {
		uint32 left = readHalf(data, _modified);
		uint32 right = readHalf(data + 4, _modified);
		for (int i = 17; i >= 2; --i) {
			left ^= _p[i];
			right ^= roundFunction(left);
			SWAP(left, right);
		}
		SWAP(left, right);
		writeHalf(data, left ^ _p[0], _modified);
		writeHalf(data + 4, right ^ _p[1], _modified);
	}

	return true;
}

} // End of namespace Telltale
