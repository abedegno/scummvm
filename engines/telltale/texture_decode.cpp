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

#include "telltale/textures.h"
#include "common/endian.h"

namespace Telltale {

static void unpackRGB565(uint16 value, byte *rgb) {
	rgb[0] = ((value >> 11) * 255 + 15) / 31;
	rgb[1] = (((value >> 5) & 63) * 255 + 31) / 63;
	rgb[2] = ((value & 31) * 255 + 15) / 31;
}

static void decodeBlock(const byte *block, byte *pixels, uint32 pitch, bool bc3) {
	byte alpha[8] = {255};
	uint64 alphaIndices = 0;
	if (bc3) {
		alpha[0] = block[0];
		alpha[1] = block[1];
		const int steps = alpha[0] > alpha[1] ? 7 : 5;
		for (int i = 1; i < steps; ++i)
			alpha[i + 1] = ((steps - i) * alpha[0] + i * alpha[1]) / steps;
		if (steps == 5)
			alpha[7] = 255;
		alphaIndices = READ_LE_UINT64(block) >> 16;
		block += 8;
	}

	const uint16 first = READ_LE_UINT16(block);
	const uint16 second = READ_LE_UINT16(block + 2);
	const bool transparent = !bc3 && first <= second;
	byte rgb[4][3];
	unpackRGB565(first, rgb[0]);
	unpackRGB565(second, rgb[1]);
	for (int c = 0; c < 3; ++c) {
		if (transparent) {
			rgb[2][c] = (rgb[0][c] + rgb[1][c]) / 2;
			rgb[3][c] = 0;
		} else {
			rgb[2][c] = (2 * rgb[0][c] + rgb[1][c]) / 3;
			rgb[3][c] = (rgb[0][c] + 2 * rgb[1][c]) / 3;
		}
	}

	uint32 colorIndices = READ_LE_UINT32(block + 4);
	for (int y = 0; y < 4; ++y) {
		for (int x = 0; x < 4; ++x) {
			byte *pixel = pixels + y * pitch + x * 4;
			const uint color = colorIndices & 3;
			memcpy(pixel, rgb[color], 3);
			pixel[3] = transparent && color == 3 ? 0 : alpha[alphaIndices & 7];
			colorIndices >>= 2;
			alphaIndices >>= 3;
		}
	}
}

bool TextureReader::decodeRGBA(const TextureDefinition &texture, ByteBuffer &result, Diagnostic &error) {
	error.clear();
	if (!validDimensions(texture.width, texture.height)) {
		error.code = "texture_dimensions";
		error.resource = texture.filename;
		error.detail = "Invalid texture dimensions";
		return false;
	}

	const uint32 pixelCount = texture.width * texture.height;
	const uint32 expected = levelSize(texture.format, pixelCount);
	if (!expected || texture.bc3Blocks.size() != expected) {
		error.code = "texture_payload";
		error.resource = texture.filename;
		error.detail = "Incorrect texture data size";
		return false;
	}

	ByteBuffer pixels(pixelCount * 4);
	const byte *src = texture.bc3Blocks.data();
	if (texture.format == TextureDefinition::kBC3 || texture.format == TextureDefinition::kBC1) {
		const bool bc3 = texture.format == TextureDefinition::kBC3;
		for (uint32 y = 0; y < texture.height; y += 4) {
			for (uint32 x = 0; x < texture.width; x += 4) {
				decodeBlock(src, pixels.data() + (y * texture.width + x) * 4, texture.width * 4, bc3);
				src += bc3 ? 16 : 8;
			}
		}
	} else if (texture.format == TextureDefinition::kX1R5G5B5) {
		for (uint32 i = 0; i < pixelCount; ++i, src += 2) {
			const uint16 value = READ_LE_UINT16(src);
			for (int c = 0; c < 3; ++c)
				pixels[4 * i + c] = (((value >> (10 - c * 5)) & 31) * 255 + 15) / 31;
			pixels[4 * i + 3] = 255;
		}
	} else {
		for (uint32 i = 0; i < pixelCount; ++i, src += 4) {
			pixels[4 * i] = src[2];
			pixels[4 * i + 1] = src[1];
			pixels[4 * i + 2] = src[0];
			pixels[4 * i + 3] = texture.format == TextureDefinition::kA8R8G8B8 ? src[3] : 255;
		}
	}
	result.swap(pixels);
	return true;
}

} // End of namespace Telltale
