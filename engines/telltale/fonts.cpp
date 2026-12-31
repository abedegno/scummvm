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
#include "telltale/fonts.h"

namespace Telltale {
namespace {

const uint kMaxFontBytes = 4 * 1024 * 1024;
const uint kGlyphSize = 20;

bool fail(Diagnostic &error, const char *detail) {
	error.code = "font_format";
	error.detail = detail;
	return false;
}

bool readName(const ByteBuffer &bytes, uint32 &offset, Common::String &name) {
	if (bytes.size() - offset < 4)
		return false;
	uint32 len = READ_LE_UINT32(bytes.data() + offset);
	offset += 4;
	if (!len || len > 255 || len > bytes.size() - offset)
		return false;
	name = Common::String((const char *)bytes.data() + offset, len);
	offset += len;
	return Internal::isAsciiResourceName(name);
}

bool coordinate(const byte *p, uint extent, int16 &value) {
	float v = READ_LE_FLOAT32(p);
	if (!(v >= 0 && v <= 1))
		return false;
	float position = v * extent;
	value = (int16)(position + 0.5f);
	return fabs(position - value) < 0.001f;
}

} // End of anonymous namespace

// Wrap at spaces before scaling the glyphs. Keep internal spacing and do not
// split a long word. A CRLF pair is one explicit line break.
bool layoutText(const Common::String &text, const Common::Rect *glyphs, float widthUnits,
                float kerning, Common::Array<FontLine> &lines, uint lineLimit) {
	if (!(widthUnits >= 0 && widthUnits <= 256 && kerning > 0 && kerning < 10) ||
	    !lineLimit || lineLimit > 4096)
		return false;
	// At the reference resolution a width unit spans 100 unscaled pixels.
	const float limit = widthUnits * 100 / kerning;
	uint i = 0, width = 0, spaces = 0, first = 0, end = 0;
	while (i < text.size()) {
		const byte c = text[i];
		if (c == '\r' || c == '\n') {
			lines.push_back({first, end, width});
			if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
				++i;
			first = end = ++i;
			width = spaces = 0;
		} else if (c == ' ') {
			spaces += glyphs[c].width();
			++i;
		} else {
			const uint start = i;
			uint word = 0;
			while (i < text.size() && text[i] != ' ' && text[i] != '\r' && text[i] != '\n') {
				const uint advance = glyphs[(byte)text[i++]].width();
				if (!advance)
					return false;
				word += advance;
			}
			if (width && limit > 0 && width + spaces + word > limit) {
				lines.push_back({first, end, width});
				first = start;
				width = spaces = 0;
			}
			width += spaces + word;
			end = i;
			spaces = 0;
		}
		if (width > 32768 || lines.size() >= lineLimit)
			return false;
	}
	lines.push_back({first, end, width});
	return true;
}

bool FontDefinition::renderCentered(const Common::String &text, RGBAImage &result, Diagnostic &error) const {
	return renderText(text, 2, result, error);
}

bool FontDefinition::renderText(const Common::String &text, uint alignment, RGBAImage &result, Diagnostic &error) const {
	if (alignment != 1 && alignment != 2 && alignment != 4)
		return fail(error, "Invalid horizontal text alignment");
	error.clear();
	if (text.empty() || text.size() > 32768 || !lineHeight || lineHeight > 4096)
		return fail(error, "Invalid text length or line height");

	RGBAImage staged;
	Common::Array<uint> widths;
	widths.push_back(0);
	for (uint i = 0; i < text.size(); ++i) {
		if (text[i] == '\n') {
			widths.push_back(0);
			continue;
		}
		const Common::Rect &glyph = glyphs[(byte)text[i]];
		if (glyph.left < 0 || glyph.top < 0 || glyph.right <= glyph.left ||
		    glyph.right > (int)atlas.width || glyph.bottom > (int)atlas.height ||
		    glyph.bottom - glyph.top != (int)lineHeight)
			return fail(error, "Missing or invalid glyph");
		widths.back() += glyph.width();
		staged.width = MAX(staged.width, widths.back());
	}

	staged.height = lineHeight * widths.size();
	if (!staged.width || staged.width > 8192 || staged.height > 4096 || staged.width * staged.height > 4194304)
		return fail(error, "Text exceeds bitmap limits");
	ByteBuffer pixels;
	if (!TextureReader::decodeRGBA(atlas, pixels, error))
		return false;

	staged.pixels.resize(staged.width * staged.height * 4, 0);
	uint line = 0;
	auto origin = [&](uint index) {
		const uint room = staged.width - widths[index];
		return alignment == 1 ? 0u : alignment == 2 ? room / 2 : room;
	};
	uint x = origin(line);
	for (uint i = 0; i < text.size(); ++i) {
		if (text[i] == '\n') {
			x = origin(++line);
			continue;
		}
		const Common::Rect &glyph = glyphs[(byte)text[i]];
		for (uint y = 0; y < lineHeight; ++y) {
			byte *dst = staged.pixels.data() + 4 * ((line * lineHeight + y) * staged.width + x);
			const byte *src = pixels.data() + 4 * ((glyph.top + y) * atlas.width + glyph.left);
			memcpy(dst, src, glyph.width() * 4);
		}
		x += glyph.width();
	}
	result = Common::move(staged);
	return true;
}

bool FontReader::parse(const ByteBuffer &bytes, FontDefinition &result, Diagnostic &error) {
	error.clear();
	if (bytes.size() < 68 || bytes.size() > kMaxFontBytes || memcmp(bytes.data(), "ERTM", 4) ||
	    READ_LE_UINT32(bytes.data() + 4) != 5)
		return fail(error, "Invalid font envelope");

	const uint64 types[] = {0x9a3a4a9e63375381ULL, 0xab4bfa2304c2292cULL, 0x53a0b3aa86983895ULL,
	                        0x3e249e7e6f38cce2ULL, 0x84283cb979d71641ULL};
	const uint32 versions[] = {0x864dcb69, 0x6a38d623, 0xcb8abb04, 0xf2c065b5, 0x1d4adba7};
	for (uint i = 0; i < ARRAYSIZE(types); ++i) {
		const byte *descriptor = bytes.data() + 8 + 12 * i;
		if (READ_LE_UINT64(descriptor) != types[i] || READ_LE_UINT32(descriptor + 8) != versions[i])
			return fail(error, "Unsupported font descriptors");
	}

	uint32 pos = 68;
	Common::String name;
	if (!readName(bytes, pos, name) || bytes.size() - pos < 13 + 256 * kGlyphSize + 4)
		return fail(error, "Truncated font tables");
	const byte *header = bytes.data() + pos;
	const float height = READ_LE_FLOAT32(header + 1);
	if (header[0] != '1' || !(height >= 1 && height <= 4096) || height != (uint)height ||
	    READ_LE_FLOAT32(header + 5) != 0.5f || READ_LE_UINT32(header + 9) != 256)
		return fail(error, "Unsupported font metrics");

	const byte *glyph = header + 13;
	pos += 13 + 256 * kGlyphSize;
	if (READ_LE_UINT32(bytes.data() + pos) != 1)
		return fail(error, "Expected one font texture");
	pos += 4;
	Common::String atlasName, importName;
	if (!readName(bytes, pos, atlasName) || !readName(bytes, pos, importName) ||
	    !atlasName.hasSuffixIgnoreCase(".tga") || atlasName != importName)
		return fail(error, "Invalid font texture names");

	FontDefinition staged;
	if (!TextureReader::parsePayload(bytes, pos, atlasName, true, staged.atlas, error))
		return false;
	staged.lineHeight = (uint)height;
	for (Common::Rect &rect : staged.glyphs) {
		if (READ_LE_UINT32(glyph) != 0 ||
		    !coordinate(glyph + 4, staged.atlas.width, rect.left) ||
		    !coordinate(glyph + 8, staged.atlas.width, rect.right) ||
		    !coordinate(glyph + 12, staged.atlas.height, rect.top) ||
		    !coordinate(glyph + 16, staged.atlas.height, rect.bottom) ||
		    rect.right < rect.left || rect.bottom - rect.top != (int)staged.lineHeight)
			return fail(error, "Invalid glyph rectangle");
		glyph += kGlyphSize;
	}
	result = Common::move(staged);
	return true;
}

bool FontReader::validName(const Common::String &name) {
	return name.size() > 5 && name.size() <= 255 && Internal::isAsciiResourceName(name) &&
	       name.hasSuffixIgnoreCase(".font") && Internal::isFlatResourceName(name.substr(0, name.size() - 5));
}

bool FontReader::load(const ResourceStore &resources, const Common::String &name,
                      FontDefinition &result, Diagnostic &error) {
	error.clear();
	error.resource = name;
	if (!validName(name))
		return fail(error, "Invalid font resource name");
	ByteBuffer bytes;
	Common::String archive;
	if (!resources.read(Common::Path(name), bytes, archive, error, kMaxFontBytes))
		return false;
	if (!parse(bytes, result, error)) {
		error.resource = name;
		return false;
	}
	return true;
}

} // End of namespace Telltale
