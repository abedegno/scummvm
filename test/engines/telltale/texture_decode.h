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
#include "telltale/textures.h"

class TelltaleTextureDecodeTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using TextureDefinition = Telltale::TextureDefinition;
	using TextureReader = Telltale::TextureReader;

	void checkPalette(byte first, byte second, const byte *alpha) {
		// Alpha selectors 0..7 then 7..0. Blue precedes red to exercise BC3's four-color rule.
		const byte block[] = {
			first, second, 0x88, 0xc6, 0xfa, 0x77, 0x39, 0x05,
			0x1f, 0, 0, 0xf8, 0xe4, 0xe4, 0xe4, 0xe4
		};
		TextureDefinition texture;
		texture.width = texture.height = 4;
		texture.bc3Blocks = ByteBuffer(block, sizeof(block));
		ByteBuffer pixels;
		Diagnostic error;
		TS_ASSERT(TextureReader::decodeRGBA(texture, pixels, error));
		TS_ASSERT_EQUALS(pixels.size(), 64U);
		if (pixels.size() != 64)
			return;

		const byte red[] = {0, 255, 85, 170};
		for (uint i = 0; i < 16; ++i) {
			TS_ASSERT_EQUALS(pixels[i * 4], red[i % 4]);
			TS_ASSERT_EQUALS(pixels[i * 4 + 1], 0);
			TS_ASSERT_EQUALS(pixels[i * 4 + 2], 255 - red[i % 4]);
			TS_ASSERT_EQUALS(pixels[i * 4 + 3], alpha[i < 8 ? i : 15 - i]);
		}
	}

	void checkFailure(uint32 width, uint32 height, uint32 size, const char *code,
	                  TextureDefinition::Format format = TextureDefinition::kBC3) {
		TextureDefinition texture;
		texture.width = width;
		texture.height = height;
		texture.format = format;
		texture.filename = "sample.d3dtx";
		texture.bc3Blocks.resize(size);
		Diagnostic error;
		ByteBuffer pixels(1, 42);
		TS_ASSERT(!TextureReader::decodeRGBA(texture, pixels, error));
		TS_ASSERT_EQUALS(error.code, code);
		TS_ASSERT_EQUALS(error.resource, texture.filename);
		TS_ASSERT_EQUALS(pixels, ByteBuffer(1, 42));
	}

public:
	void testAlphaAndStraightColors() {
		const byte descending[] = {255, 0, 218, 182, 145, 109, 72, 36};
		const byte ascending[] = {10, 212, 50, 90, 131, 171, 0, 255};
		const byte equal[] = {42, 42, 42, 42, 42, 42, 0, 255};
		checkPalette(255, 0, descending);
		checkPalette(10, 212, ascending);
		checkPalette(42, 42, equal);
	}

	void testBlockPlacement() {
		TextureDefinition texture;
		texture.width = 12;
		texture.height = 8;
		for (byte i = 0; i < 6; ++i) {
			ByteBuffer block(16, 0);
			block[0] = i;
			block[9] = 0x04; // Green 32/63
			texture.bc3Blocks.push_back(block);
		}

		Diagnostic error;
		ByteBuffer pixels;
		TS_ASSERT(TextureReader::decodeRGBA(texture, pixels, error));
		TS_ASSERT_EQUALS(pixels.size(), 384U);
		if (pixels.size() != 384)
			return;
		for (uint i = 0; i < 96; ++i) {
			TS_ASSERT_EQUALS(pixels[i * 4 + 1], 130);
			TS_ASSERT_EQUALS(pixels[i * 4 + 3], (i / 48) * 3 + (i % 12) / 4);
		}
	}

	void testRejectsInvalidDimensionsAndPayload() {
		checkFailure(0, 4, 0, "texture_dimensions");
		checkFailure(4, 6, 24, "texture_dimensions");
		checkFailure(4100, 4, 16400, "texture_dimensions");
		checkFailure(4096, 4096, 0, "texture_dimensions");
		checkFailure(0x40000004, 4, 16, "texture_dimensions");
		checkFailure(4, 4, 15, "texture_payload");
		checkFailure(4, 4, 17, "texture_payload");
		checkFailure(4, 4, 7, "texture_payload", TextureDefinition::kBC1);
		checkFailure(4, 4, 16, "texture_payload", TextureDefinition::kBC1);
		checkFailure(4, 4, 31, "texture_payload", TextureDefinition::kX1R5G5B5);
		checkFailure(4, 4, 65, "texture_payload", TextureDefinition::kX8R8G8B8);
		checkFailure(4, 4, 16, "texture_payload", TextureDefinition::kA8R8G8B8);
		checkFailure(4, 4, 8, "texture_payload", static_cast<TextureDefinition::Format>(255));
	}
};
