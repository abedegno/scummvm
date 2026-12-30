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

#ifndef TELLTALE_TEXTURES_H
#define TELLTALE_TEXTURES_H

#include "telltale/resources.h"

namespace Telltale {

struct RGBALevel {
	uint width = 0;
	uint height = 0;
	ByteBuffer pixels;
};

// Importers can request minification even when only the largest image is
// present in the archive. Both renderers use these exact filtered levels.
struct RGBAImage : public RGBALevel {
	bool makeMipmaps(uint byteLimit);
	uint byteSize() const;
	uint lastLevel() const { return _levels.size(); }
	const RGBALevel &level(uint index) const { return index ? _levels[index - 1] : *this; }

private:
	Common::Array<RGBALevel> _levels;
};

struct TextureDefinition {
	enum Format : byte { kBC3, kBC1, kX8R8G8B8, kX1R5G5B5, kA8R8G8B8, kInvalid };

	Common::String filename;
	uint32 width = 0;
	uint32 height = 0;
	// Native DDS level bytes. Keep the historical field name for BC3 callers.
	ByteBuffer bc3Blocks;
	Format format = kBC3;
	bool mipmapped = false; // Import setting. The embedded DDS contains only level zero.
};

class TextureReader {
public:
	static bool parse(const ByteBuffer &bytes, TextureDefinition &result, Diagnostic &error);
	static bool load(const ResourceStore &resources, const Common::String &name,
	                 TextureDefinition &result, Diagnostic &error);
	static bool decodeRGBA(const TextureDefinition &texture, ByteBuffer &result, Diagnostic &error);

	static bool validDimensions(uint32 width, uint32 height) {
		return width && height && width <= 4096 && height <= 4096 &&
		       width % 4 == 0 && height % 4 == 0 && width * height <= 16000000;
	}
private:
	friend class FontReader;
	static uint32 levelSize(TextureDefinition::Format format, uint32 pixels);
	static bool parsePayload(const ByteBuffer &bytes, uint32 offset, const Common::String &filename,
	                         bool font, TextureDefinition &result, Diagnostic &error);
};

} // End of namespace Telltale

#endif
