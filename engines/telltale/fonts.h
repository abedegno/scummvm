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


#ifndef TELLTALE_FONTS_H
#define TELLTALE_FONTS_H

#include "common/rect.h"
#include "telltale/textures.h"

namespace Telltale {

struct FontLine {
	uint first, end, width;
};

bool layoutText(const Common::String &text, const Common::Rect *glyphs, float widthUnits,
	                float kerning, Common::Array<FontLine> &lines, uint lineLimit = 128);

struct FontDefinition {
	uint lineHeight = 0;
	Common::Rect glyphs[256];
	TextureDefinition atlas;

	bool renderText(const Common::String &text, uint alignment, RGBAImage &result, Diagnostic &error) const;
	bool renderCentered(const Common::String &text, RGBAImage &result, Diagnostic &error) const;
};

class FontReader {
public:
	static bool validName(const Common::String &name);
	static bool parse(const ByteBuffer &bytes, FontDefinition &result, Diagnostic &error);
	static bool load(const ResourceStore &resources, const Common::String &name,
	                 FontDefinition &result, Diagnostic &error);
};

} // End of namespace Telltale

#endif
