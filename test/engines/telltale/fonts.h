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
#include "test/engines/telltale/font_fixture.h"
#include "telltale/fonts.h"

class TelltaleFontTestSuite : public CxxTest::TestSuite {
public:
	void test_font_metrics_and_pixels() {
		Telltale::FontDefinition font;
		Telltale::Diagnostic error;
		TS_ASSERT(Telltale::FontReader::parse(TelltaleFixtures::testFont(), font, error));
		TS_ASSERT_EQUALS(font.lineHeight, 4u);
		TS_ASSERT_EQUALS(font.glyphs['a'].width(), 4);
		TS_ASSERT_EQUALS(font.glyphs[' '].width(), 0);
		TS_ASSERT_EQUALS(font.atlas.width, 8u);
		TS_ASSERT_EQUALS(font.atlas.height, 4u);
		Telltale::ByteBuffer rgba;
		TS_ASSERT(Telltale::TextureReader::decodeRGBA(font.atlas, rgba, error));
		if (rgba.size() == 128) {
			TS_ASSERT_EQUALS(rgba[3], 255);
			TS_ASSERT_EQUALS(rgba[4 * 4 + 3], 0);
		}
	}

	void test_centered_lines_preserve_glyph_bytes_and_padding() {
		Telltale::FontDefinition font;
		Telltale::RGBAImage image;
		Telltale::Diagnostic error;
		TS_ASSERT(Telltale::FontReader::parse(TelltaleFixtures::testFont(), font, error));
		font.glyphs[0xa9] = font.glyphs['a'];
		TS_ASSERT(font.renderCentered("aa\n\xa9", image, error));
		TS_ASSERT_EQUALS(image.width, 8u);
		TS_ASSERT_EQUALS(image.height, 8u);
		TS_ASSERT_EQUALS(image.pixels.size(), 256u);
		if (image.pixels.size() != 256)
			return;
		for (uint y = 0; y < 8; ++y) {
			for (uint x = 0; x < 8; ++x) {
				const bool filled = y < 4 || (x >= 2 && x < 6);
				TS_ASSERT_EQUALS(image.pixels[4 * (8 * y + x) + 3], filled ? 255 : 0);
			}
		}
		TS_ASSERT(font.renderText("aa\na", 1, image, error));
		TS_ASSERT_EQUALS(image.pixels[4 * 32 + 3], 255);
		TS_ASSERT_EQUALS(image.pixels[4 * 39 + 3], 0);
		TS_ASSERT(font.renderText("aa\na", 4, image, error));
		TS_ASSERT_EQUALS(image.pixels[4 * 32 + 3], 0);
		TS_ASSERT_EQUALS(image.pixels[4 * 39 + 3], 255);
		TS_ASSERT(!font.renderText("aa\na", 9, image, error));
		TS_ASSERT(!font.renderCentered("", image, error));
		TS_ASSERT(!font.renderCentered("b", image, error));
		Common::String wide;
		for (int i = 0; i < 9000; ++i)
			wide += 'a';
		TS_ASSERT(!font.renderCentered(wide, image, error));
		font.glyphs['a'].right = 10;
		TS_ASSERT(!font.renderCentered("a", image, error));
		TS_ASSERT_EQUALS(image.pixels.size(), 256u);
		TS_ASSERT_EQUALS(image.pixels[3], 255);
	}

	void test_layout_line_limit_can_be_raised_for_long_hud_text() {
		Telltale::FontDefinition font;
		Telltale::Diagnostic error;
		TS_ASSERT(Telltale::FontReader::parse(TelltaleFixtures::testFont(), font, error));
		Common::String lines;
		for (uint i = 0; i < 375; ++i)
			lines += "a\n";
		Common::Array<Telltale::FontLine> layout;
		TS_ASSERT(!Telltale::layoutText(lines, font.glyphs, 0, 1, layout));
		layout.clear();
		TS_ASSERT(Telltale::layoutText(lines, font.glyphs, 0, 1, layout, 1024));
		TS_ASSERT_EQUALS(layout.size(), 376U);
		TS_ASSERT(!Telltale::layoutText(lines, font.glyphs, 0, 1, layout, 4097));
	}

	void test_font_rejects_bad_tables_and_preserves_result() {
		Telltale::FontDefinition font;
		Telltale::Diagnostic error;
		font.lineHeight = 31;
		const Telltale::ByteBuffer good = TelltaleFixtures::testFont();
		for (uint n : {0u, 4u, 67u, 72u, 80u, 92u, 5211u, 5212u, 5241u, good.size() - 1}) {
			TS_ASSERT(!Telltale::FontReader::parse(Telltale::ByteBuffer(good.data(), n), font, error));
			TS_ASSERT_EQUALS(font.lineHeight, 31u);
		}
		for (uint offset : {0u, 4u, 24u, 68u, 80u, 88u, 92u, 96u, 100u, 108u, 5212u, 5216u, 5229u, 5242u, 5311u}) {
			Telltale::ByteBuffer bytes = good;
			WRITE_LE_UINT32(bytes.data() + offset, 0xffffffff);
			TS_ASSERT(!Telltale::FontReader::parse(bytes, font, error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT_EQUALS(font.lineHeight, 31u);
		}
		for (uint32 value : {0x40000000u, 0xbf800000u, 0x3eb00000u}) {
			Telltale::ByteBuffer bytes = good;
			WRITE_LE_UINT32(bytes.data() + 100, value);
			TS_ASSERT(!Telltale::FontReader::parse(bytes, font, error));
		}
	}
};
