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

#include "common/endian.h"
#include "telltale/textures.h"

namespace Telltale {
namespace {

const uint32 kMaxTextureBytes = 16 * 1024 * 1024;
const uint32 kMaxNameBytes = 255;
const uint32 kNameOffset = 36;
const uint32 kPayloadHeaderSize = 69;
const uint32 kBumpHeaderSize = 77;
const uint32 kDDSHeaderSize = 128;

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

bool validTextureName(const Common::String &name) {
	const uint suffixLength = 6;
	return name.size() > suffixLength && name.size() <= kMaxNameBytes &&
	       Internal::isAsciiResourceName(name) && name.hasSuffixIgnoreCase(".d3dtx") &&
	       Internal::isFlatResourceName(name.substr(0, name.size() - suffixLength));
}

bool allZero(const byte *data, uint count) {
	for (uint i = 0; i < count; ++i)
		if (data[i])
			return false;
	return true;
}

bool validBumpHeader(const byte *p) {
	const byte *inner = p + kBumpHeaderSize;
	return !memcmp(p, "101110", 6) && READ_LE_UINT32(p + 6) == 1 &&
	       !memcmp(p + 14, inner + 14, 8) && allZero(p + 22, 8) && p[30] == '0' &&
	       READ_LE_UINT32(p + 31) == 0 && READ_LE_UINT32(p + 35) == 32 &&
	       allZero(p + 39, 8) && READ_LE_UINT32(p + 47) <= 2 && !READ_LE_UINT32(p + 51) &&
	       p[55] == '0' && p[56] == '0' &&
	       READ_LE_UINT32(p + 57) == 0 && READ_LE_UINT32(p + 61) == 2 && allZero(p + 65, 12);
}

TextureDefinition::Format wrapperFormat(const byte *p, bool nested) {
	if (nested)
		return READ_LE_UINT32(p + 10) == 21 ? TextureDefinition::kA8R8G8B8 : TextureDefinition::kInvalid;
	if (!memcmp(p + 10, "DXT1", 4))
		return TextureDefinition::kBC1;
	if (!memcmp(p + 10, "DXT5", 4))
		return TextureDefinition::kBC3;
	if (READ_LE_UINT32(p + 10) == 22)
		return TextureDefinition::kX8R8G8B8;
	if (READ_LE_UINT32(p + 10) == 24)
		return TextureDefinition::kX1R5G5B5;
	return TextureDefinition::kInvalid;
}

bool importAxis(uint32 size) {
	return size >= 32 && size <= 2048 && (size & (size - 1)) == 0;
}

bool validWrapper(const byte *p, bool font, TextureDefinition::Format format) {
	const uint32 tag = READ_LE_UINT32(p + 6);
	const uint32 width = READ_LE_UINT32(p + 14);
	const uint32 height = READ_LE_UINT32(p + 18);
	const uint32 auxiliary = READ_LE_UINT32(p + 22);
	const uint32 mode = READ_LE_UINT32(p + 31);
	const uint32 length = READ_LE_UINT32(p + 39);
	const uint32 variant = READ_LE_UINT32(p + 47);
	const uint32 flags = READ_LE_UINT32(p + 51);
	if (READ_LE_UINT32(p + 26) != auxiliary || p[30] != '0' || READ_LE_UINT32(p + 35) != 1 ||
	    READ_LE_UINT32(p + 43) != 0 || p[56] != '0' || READ_LE_UINT32(p + 57) != 0 ||
	    READ_LE_UINT32(p + 61) != 1 || p[55] != (mode == 1 ? '1' : '0'))
		return false;

	// The tag describes the source, not the stored DDS mip count.
	const bool single = !memcmp(p, "101110", 6) && tag == 1;
	const bool mipmapped = !memcmp(p, "111110", 6) && tag >= 6 && tag <= 13;
	const bool mipSize = mipmapped && MAX(width, height) == 1u << (tag - 1);
	const bool banner = !memcmp(p, "100010", 6) && tag == 1 && width == 1024 && height == 128;
	if (font)
		return format == TextureDefinition::kBC3 && single && !auxiliary && !mode && !length && variant == 2 && !flags;
	if (format == TextureDefinition::kA8R8G8B8) {
		if (!mipSize || tag > 11 || tag == 7)
			return false;
		return (width == height || (tag >= 9 && MIN(width, height) == 1u << (tag - 2))) &&
		       !auxiliary && mode == 3 && !length && variant == 0xffffffff && !flags;
	}
	if (format == TextureDefinition::kX8R8G8B8 || format == TextureDefinition::kX1R5G5B5) {
		if (width != height || auxiliary || mode || length || variant || flags)
			return false;
		if (format == TextureDefinition::kX8R8G8B8)
			return single && width == 4;
		return mipmapped && ((tag == 9 && width == 256) || (tag == 11 && width == 1024));
	}
	if (!memcmp(p, "110010", 6) && tag == 9 && width == 256 && height == 256)
		return format == TextureDefinition::kBC3 && !auxiliary && !mode && !length && variant == 1 && !flags;
	if (!memcmp(p, "110110", 6) && tag == 11 && width == 1024 && height == 128)
		return format == TextureDefinition::kBC1 && !auxiliary && !mode && !length && !variant && !flags;
	if (banner)
		return !auxiliary && !mode && !length && !flags && variant == (format == TextureDefinition::kBC3 ? 1u : 0u);
	if (format == TextureDefinition::kBC1) {
		if (mode || flags || (variant != 0 && variant != 2))
			return false;
		if (single)
			return width == height && (width == 256 || width == 512) && !variant && !auxiliary && !length;
		if (!mipSize || tag > 12)
			return false;
		if (tag == 12)
			return width == 2048 && (height == 1024 || height == 2048) && !auxiliary && !variant && !length;
		if (width != height && (tag < 8 || auxiliary || variant || length ||
		                        !importAxis(MIN(width, height)) || MIN(width, height) < 64))
			return false;
		// These two auxiliary sizes carry import metadata only. The DDS
		// still contains exactly one level.
		if (length)
			return !variant && width == 512 && ((auxiliary == 512 && length == 174912) ||
			                                   (auxiliary == 256 && length == 43840));
		if (variant == 2)
			return (!auxiliary && width == 1024) || (auxiliary == 128 && width == 512);
		return !auxiliary || (auxiliary == 128 && (width == 256 || width == 512)) ||
		       (auxiliary == 256 && width == 512) || (auxiliary == 512 && (width == 512 || width == 1024));
	}

	if ((!single && !mipmapped) || length || flags > 1 || variant > 2 || mode > 1)
		return false;
	if (mode)
		return single && !auxiliary && (variant == 1 || variant == 2) && !flags &&
		       importAxis(width) && importAxis(height);
	if (auxiliary)
		return tag == 8 && width == 128 && height == 128 && auxiliary == 128 && variant == 2 && !flags;
	if (!variant && single)
		return !flags && width == 256 && height == 64;
	if (!variant)
		return !flags && width == height && mipSize && tag >= 9 && tag <= 11;
	return tag <= 11 || (variant == 2 && !flags);
}

bool matchesImportSize(const byte *wrapper, uint32 width, uint32 height) {
	const uint32 tag = READ_LE_UINT32(wrapper + 6);
	const uint32 sourceWidth = READ_LE_UINT32(wrapper + 14);
	const uint32 sourceHeight = READ_LE_UINT32(wrapper + 18);
	// Light maps and high-resolution BC1 imports retain their source
	// rectangle. The stored level caps each axis independently.
	if ((tag == 1 && READ_LE_UINT32(wrapper + 31) == 1) || (tag == 12 && !memcmp(wrapper + 10, "DXT1", 4)))
		return width == MIN(sourceWidth, 1024u) && height == MIN(sourceHeight, 1024u);
	if (tag == 12 || tag == 13)
		return width == 1024 && height == 1024 && sourceHeight == 2048 &&
		       sourceWidth == (tag == 12 ? 2048u : 4096u);
	return sourceWidth == width && sourceHeight == height;
}

TextureDefinition::Format ddsFormat(const byte *dds) {
	if (memcmp(dds, "DDS ", 4) || READ_LE_UINT32(dds + 4) != 124 ||
	    READ_LE_UINT32(dds + 8) != 0x1007 || !allZero(dds + 20, 56) ||
	    READ_LE_UINT32(dds + 76) != 32 || !allZero(dds + 112, 16))
		return TextureDefinition::kInvalid;
	const uint32 flags = READ_LE_UINT32(dds + 80);
	const uint32 caps = READ_LE_UINT32(dds + 108);
	if (flags == 4 && caps == 0x1000 && allZero(dds + 88, 20)) {
		if (!memcmp(dds + 84, "DXT5", 4))
			return TextureDefinition::kBC3;
		if (!memcmp(dds + 84, "DXT1", 4))
			return TextureDefinition::kBC1;
	}
	if (READ_LE_UINT32(dds + 84) != 0)
		return TextureDefinition::kInvalid;
	const uint32 bits = READ_LE_UINT32(dds + 88);
	const uint32 red = READ_LE_UINT32(dds + 92);
	const uint32 green = READ_LE_UINT32(dds + 96);
	const uint32 blue = READ_LE_UINT32(dds + 100);
	const uint32 alpha = READ_LE_UINT32(dds + 104);
	if (bits == 32 && red == 0xff0000 && green == 0xff00 && blue == 0xff) {
		if (flags == 0x40 && !alpha && caps == 0x1000)
			return TextureDefinition::kX8R8G8B8;
		if (flags == 0x41 && alpha == 0xff000000 && caps == 0x1002)
			return TextureDefinition::kA8R8G8B8;
	}
	if (bits == 16 && red == 0x7c00 && green == 0x3e0 && blue == 0x1f &&
	    flags == 0x40 && !alpha && caps == 0x1000)
		return TextureDefinition::kX1R5G5B5;
	return TextureDefinition::kInvalid;
}

} // End of anonymous namespace

uint RGBAImage::byteSize() const {
	uint bytes = pixels.size();
	for (const auto &mip : _levels)
		bytes += mip.pixels.size();
	return bytes;
}

bool RGBAImage::makeMipmaps(uint byteLimit) {
	if (!width || !height || width > 4096 || height > 4096 || (width & (width - 1)) || (height & (height - 1)) ||
	    pixels.size() != width * height * 4 || pixels.size() > byteLimit)
		return false;

	Common::Array<RGBALevel> levels;
	const RGBALevel *previous = this;
	byteLimit -= pixels.size();
	while (previous->width > 1 || previous->height > 1) {
		RGBALevel next;
		next.width = MAX(1u, previous->width / 2);
		next.height = MAX(1u, previous->height / 2);
		const uint bytes = next.width * next.height * 4;
		if (bytes > byteLimit)
			return false;
		byteLimit -= bytes;
		next.pixels.resize(bytes);
		// Duplicate the last row or column when just one dimension
		// has reached one texel.
		const uint dx = previous->width > 1 ? 4 : 0;
		const uint dy = previous->height > 1 ? previous->width * 4 : 0;
		byte *out = next.pixels.data();
		for (uint y = 0; y < next.height; ++y) {
			const byte *row = previous->pixels.data() + y * 2 * dy;
			for (uint x = 0; x < next.width; ++x) {
				const byte *p = row + x * 8;
				for (uint k = 0; k < 4; ++k)
					*out++ = (p[k] + p[k + dx] + p[k + dy] + p[k + dx + dy] + 2) / 4;
			}
		}
		levels.push_back(Common::move(next));
		previous = &levels.back();
	}
	_levels = Common::move(levels);
	return true;
}

uint32 TextureReader::levelSize(TextureDefinition::Format format, uint32 pixels) {
	switch (format) {
	case TextureDefinition::kBC1:
		return pixels / 2;
	case TextureDefinition::kBC3:
		return pixels;
	case TextureDefinition::kX1R5G5B5:
		return pixels * 2;
	case TextureDefinition::kX8R8G8B8:
	case TextureDefinition::kA8R8G8B8:
		return pixels * 4;
	default:
		return 0;
	}
}

bool TextureReader::parse(const ByteBuffer &bytes, TextureDefinition &result, Diagnostic &error) {
	error.clear();
	if (bytes.size() > kMaxTextureBytes)
		return fail(error, "texture_size", "Texture exceeds read limit");
	if (bytes.size() < kNameOffset)
		return fail(error, "truncated_texture", "Missing texture descriptors or name length");

	const byte *data = bytes.data();
	if (memcmp(data, "ERTM", 4) || READ_LE_UINT32(data + 4) != 2 ||
	        READ_LE_UINT64(data + 8) != 0x3e249e7e6f38cce2ULL || READ_LE_UINT32(data + 16) != 0xf2c065b5 ||
	        READ_LE_UINT64(data + 20) != 0x84283cb979d71641ULL || READ_LE_UINT32(data + 28) != 0x1d4adba7)
		return fail(error, "unsupported_texture", "Expected ERTM texture descriptors");

	const uint32 nameLength = READ_LE_UINT32(data + 32);
	if (!nameLength || nameLength > kMaxNameBytes)
		return fail(error, "invalid_texture_name", "Invalid internal filename length");
	const uint32 endName = kNameOffset + nameLength;
	if (bytes.size() < endName + 4 + kPayloadHeaderSize + kDDSHeaderSize)
		return fail(error, "truncated_texture", "Truncated texture wrapper or DDS header");

	const Common::String filename((const char *)data + kNameOffset, nameLength);
	if (!validTextureName(filename))
		return fail(error, "invalid_texture_name", "Expected a flat internal .d3dtx filename");

	if (READ_LE_UINT32(data + endName) != 0)
		return fail(error, "texture_wrapper", "Expected empty import name");
	return parsePayload(bytes, endName + 4, filename, false, result, error);
}

bool TextureReader::parsePayload(const ByteBuffer &bytes, uint32 offset, const Common::String &filename,
                                 bool font, TextureDefinition &result, Diagnostic &error) {
	if (offset > bytes.size() || bytes.size() - offset < kPayloadHeaderSize + kDDSHeaderSize)
		return fail(error, "truncated_texture", "Missing texture payload");
	const byte *wrapper = bytes.data() + offset;
	// Bump maps wrap the ARGB level in a second texture record.
	const bool nested = !font && READ_LE_UINT32(wrapper + 10) == 51;
	if (nested) {
		if (bytes.size() - offset < kBumpHeaderSize + kPayloadHeaderSize + kDDSHeaderSize)
			return fail(error, "truncated_texture", "Missing nested texture payload");
		if (!validBumpHeader(wrapper))
			return fail(error, "texture_wrapper", "Invalid bump map wrapper");
		offset += kBumpHeaderSize;
		wrapper += kBumpHeaderSize;
	}
	const byte *dds = wrapper + kPayloadHeaderSize;
	const uint32 ddsSize = bytes.size() - offset - kPayloadHeaderSize;
	const TextureDefinition::Format format = wrapperFormat(wrapper, nested);
	if (format == TextureDefinition::kInvalid || !validWrapper(wrapper, font, format) || READ_LE_UINT32(wrapper + 65) != ddsSize)
		return fail(error, "texture_wrapper", "Unexpected texture wrapper or embedded DDS length");
	if (ddsFormat(dds) != format)
		return fail(error, "texture_dds", "Expected a matching single-level DDS header");

	const uint32 width = READ_LE_UINT32(dds + 16);
	const uint32 height = READ_LE_UINT32(dds + 12);
	if (!validDimensions(width, height) || !matchesImportSize(wrapper, width, height))
		return fail(error, "texture_dimensions", "Invalid or inconsistent DDS dimensions");

	const uint32 levelBytes = levelSize(format, width * height);
	if (ddsSize - kDDSHeaderSize != levelBytes)
		return fail(error, "texture_payload", "Expected exactly one DDS level");
	for (uint32 i = kDDSHeaderSize; i + kDDSHeaderSize <= ddsSize; ++i) {
		if (dds[i] == 'D' && ddsFormat(dds + i) != TextureDefinition::kInvalid)
			return fail(error, "texture_payload", "Duplicate DDS header in texture data");
	}

	TextureDefinition parsed;
	parsed.filename = filename;
	parsed.width = width;
	parsed.height = height;
	parsed.format = format;
	parsed.mipmapped = wrapper[1] == '1';
	parsed.bc3Blocks = ByteBuffer(dds + kDDSHeaderSize, levelBytes);
	result = Common::move(parsed);
	return true;
}

bool TextureReader::load(const ResourceStore &resources, const Common::String &name,
                         TextureDefinition &result, Diagnostic &error) {
	error.clear();
	if (!validTextureName(name)) {
		error.resource = name;
		return fail(error, "invalid_texture_name", "Expected a flat .d3dtx filename");
	}

	ByteBuffer bytes;
	Common::String archive;
	if (!resources.read(Common::Path(name), bytes, archive, error, kMaxTextureBytes))
		return false;
	TextureDefinition parsed;
	if (!parse(bytes, parsed, error)) {
		error.resource = name;
		return false;
	}
	// Chapter 1's default cursor was renamed after export. Keep the
	// archive member as its cache key and check all other names strictly.
	if (name.equalsIgnoreCase("cursor_default.d3dtx") && parsed.filename.equalsIgnoreCase("cursor_use.d3dtx") &&
	    parsed.width == 64 && parsed.height == 64 && parsed.format == TextureDefinition::kBC3)
		parsed.filename = name;
	if (!parsed.filename.equalsIgnoreCase(name)) {
		error.resource = name;
		return fail(error, "texture_name_mismatch", "Internal filename differs from requested member");
	}
	result = Common::move(parsed);
	return true;
}

} // End of namespace Telltale
