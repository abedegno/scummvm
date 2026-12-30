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

#include "common/ptr.h"
#include "telltale/blowfish.h"

class TelltaleBlowfishTestSuite : public CxxTest::TestSuite {
	void checkVector(const byte *key, uint32 keySize, bool modified,
	                 const byte *ciphertext, const byte *plaintext, uint32 size) {
		Telltale::Diagnostic error;
		Common::ScopedPtr<Telltale::Blowfish> cipher(Telltale::Blowfish::create(key, keySize, modified, error));
		TS_ASSERT(cipher.get());
		if (!cipher.get())
			return;

		alignas(uint32) byte buffer[18];
		memset(buffer, 0xa5, sizeof(buffer));
		byte *data = buffer + 1;
		memcpy(data, ciphertext, size);
		TS_ASSERT(cipher->decrypt(data, size, error));
		TS_ASSERT_SAME_DATA(data, plaintext, size);
		TS_ASSERT_EQUALS(buffer[0], 0xa5);
		TS_ASSERT_EQUALS(data[size], 0xa5);
	}

public:
	void test_standard_known_answer() {
		// Eric Young's published Blowfish ECB vectors.
		const byte zeros[8] = {};
		const byte ciphertext[] = { 0x4e, 0xf9, 0x97, 0x45, 0x61, 0x98, 0xdd, 0x78 };
		checkVector(zeros, sizeof(zeros), false, ciphertext, zeros, sizeof(ciphertext));

		const byte key[] = { 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10 };
		const byte plaintext[] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef };
		const byte encrypted[] = { 0x0a, 0xce, 0xab, 0x0f, 0xc6, 0xa0, 0xa2, 0x8d };
		checkVector(key, sizeof(key), false, encrypted, plaintext, sizeof(encrypted));
	}

	void test_modified_known_answers() {
		// Authored inputs encrypted with the pinned Telltale Explorer Python reader.
		const byte key[] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xab };
		const byte plaintext[] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77 };
		const byte ciphertext[] = { 0xca, 0x1a, 0x4c, 0x16, 0xf6, 0x95, 0x7e, 0xd4 };
		checkVector(key, sizeof(key), true, ciphertext, plaintext, sizeof(ciphertext));

		byte longKey[56];
		for (uint i = 0; i < sizeof(longKey); ++i)
			longKey[i] = i;
		const byte twoBlocks[] = {
			0xff, 0x80, 0xc3, 0x01, 0x97, 0x52, 0x64, 0xab,
			0x22, 0x3b, 0x6c, 0x44, 0x55, 0x06, 0x71, 0x18
		};
		const byte encryptedBlocks[] = {
			0x29, 0x8a, 0x0e, 0x3f, 0xe7, 0x19, 0x71, 0x15,
			0xe2, 0x3b, 0x5b, 0x14, 0x6f, 0xd7, 0xa6, 0x40
		};
		checkVector(longKey, sizeof(longKey), true, encryptedBlocks, twoBlocks, sizeof(encryptedBlocks));
	}

	void test_modes_differ_for_same_key_and_plaintext() {
		const byte zeros[8] = {};
		const byte ciphertext[] = { 0xab, 0x81, 0x63, 0x95, 0xee, 0x64, 0x0e, 0xa2 };
		checkVector(zeros, sizeof(zeros), true, ciphertext, zeros, sizeof(ciphertext));
	}

	void test_partial_block_tail() {
		const byte key[] = { 0x80 };
		const byte ciphertext[] = {
			0xb2, 0xd1, 0x6f, 0x3b, 0x57, 0xfb, 0x85, 0x80, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7
		};
		const byte plaintext[] = {
			0xaa, 0xaa, 0xbe, 0xef, 0x01, 0x35, 0x79, 0xbd, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7
		};
		const uint32 lengths[] = { 1, 7, 9, 15 };
		for (uint32 size : lengths)
			checkVector(key, sizeof(key), true, ciphertext, size < 8 ? ciphertext : plaintext, size);
	}

	void test_repeated_decrypt_independent() {
		const byte key[8] = {};
		const byte ciphertext[] = { 0xab, 0x81, 0x63, 0x95, 0xee, 0x64, 0x0e, 0xa2 };
		const byte plaintext[8] = {};
		Telltale::Diagnostic error;
		Common::ScopedPtr<Telltale::Blowfish> cipher(Telltale::Blowfish::create(key, sizeof(key), true, error));
		TS_ASSERT(cipher.get());
		if (!cipher.get())
			return;

		for (int i = 0; i < 3; ++i) {
			byte data[sizeof(ciphertext)];
			memcpy(data, ciphertext, sizeof(data));
			TS_ASSERT(cipher->decrypt(data, sizeof(data), error));
			TS_ASSERT_SAME_DATA(data, plaintext, sizeof(data));
		}
	}

	void test_invalid_keys() {
		const byte key[57] = {};
		Telltale::Diagnostic error;
		const uint32 invalidLengths[] = { 0, 57, 0xffffffff };
		for (uint32 size : invalidLengths) {
			Common::ScopedPtr<Telltale::Blowfish> cipher(Telltale::Blowfish::create(key, size, true, error));
			TS_ASSERT(!cipher.get());
			TS_ASSERT(!error.code.empty());
		}
		Common::ScopedPtr<Telltale::Blowfish> nullKey(Telltale::Blowfish::create(nullptr, 1, true, error));
		TS_ASSERT(!nullKey.get());
		TS_ASSERT(!error.code.empty());
	}

	void test_empty_input_clears_error() {
		const byte key[] = { 0 };
		Telltale::Diagnostic error;
		error.code = "previous error";
		Common::ScopedPtr<Telltale::Blowfish> cipher(Telltale::Blowfish::create(key, sizeof(key), true, error));
		TS_ASSERT(cipher.get());
		TS_ASSERT(error.code.empty());
		if (!cipher.get())
			return;

		TS_ASSERT(!cipher->decrypt(nullptr, 1, error));
		TS_ASSERT(!error.code.empty());
		TS_ASSERT(cipher->decrypt(nullptr, 0, error));
		TS_ASSERT(error.code.empty());
	}
};
