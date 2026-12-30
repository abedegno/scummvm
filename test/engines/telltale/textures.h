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
#include "test/engines/telltale/fixtures.h"
#include "telltale/textures.h"

class TelltaleTextureTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using TextureDefinition = Telltale::TextureDefinition;
	using TextureReader = Telltale::TextureReader;
	using Diagnostic = Telltale::Diagnostic;

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;

	public:
		~Store() { close(); }

		bool add(const char *name, const ByteBuffer &payload, Diagnostic &error) {
			_archive = TelltaleFixtures::fixture(name, "empty", 0, payload.size());
			_archive.resize(_archive.size() - 3);
			_archive.push_back(payload);
			WRITE_LE_UINT32(_archive.data() + 20, payload.size());
			return mount("Authored", TelltaleFixtures::open(_archive, error), error);
		}
	};

	static ByteBuffer texture(const Common::String &name = "Test.d3dtx", uint32 width = 4, uint32 height = 4) {
		const uint32 payload = width * height;
		ByteBuffer bytes(36 + name.size() + 73 + 128 + payload);
		memcpy(bytes.data(), "ERTM", 4);
		WRITE_LE_UINT32(bytes.data() + 4, 2);
		WRITE_LE_UINT64(bytes.data() + 8, 0x3e249e7e6f38cce2ULL);
		WRITE_LE_UINT32(bytes.data() + 16, 0xf2c065b5);
		WRITE_LE_UINT64(bytes.data() + 20, 0x84283cb979d71641ULL);
		WRITE_LE_UINT32(bytes.data() + 28, 0x1d4adba7);
		WRITE_LE_UINT32(bytes.data() + 32, name.size());
		memcpy(bytes.data() + 36, name.c_str(), name.size());

		byte *wrapper = bytes.data() + 36 + name.size();
		memcpy(wrapper + 4, "111110", 6);
		WRITE_LE_UINT32(wrapper + 10, width == height ? 10 : 11);
		memcpy(wrapper + 14, "DXT5", 4);
		WRITE_LE_UINT32(wrapper + 18, width);
		WRITE_LE_UINT32(wrapper + 22, height);
		wrapper[34] = '0';
		wrapper[39] = 1;
		wrapper[51] = width == height ? 1 : 2;
		wrapper[55] = 1;
		wrapper[59] = wrapper[60] = '0';
		wrapper[65] = 1;
		WRITE_LE_UINT32(wrapper + 69, 128 + payload);

		byte *dds = wrapper + 73;
		memcpy(dds, "DDS ", 4);
		WRITE_LE_UINT32(dds + 4, 124);
		WRITE_LE_UINT32(dds + 8, 0x1007);
		WRITE_LE_UINT32(dds + 12, height);
		WRITE_LE_UINT32(dds + 16, width);
		WRITE_LE_UINT32(dds + 76, 32);
		WRITE_LE_UINT32(dds + 80, 4);
		memcpy(dds + 84, "DXT5", 4);
		WRITE_LE_UINT32(dds + 108, 0x1000);
		memset(dds + 128, 0xa5, payload);
		return bytes;
	}

	static ByteBuffer bc1(uint32 size, uint32 tag) {
		ByteBuffer bytes = texture("Test.d3dtx", size, size);
		bytes.resize(bytes.size() - size * size / 2);
		byte *p = bytes.data() + 40 + 10;
		WRITE_LE_UINT32(p + 6, tag);
		memcpy(p + 10, "DXT1", 4);
		WRITE_LE_UINT32(p + 47, 0);
		WRITE_LE_UINT32(p + 51, 0);
		WRITE_LE_UINT32(p + 65, 128 + size * size / 2);
		memcpy(p + 69 + 84, "DXT1", 4);
		return bytes;
	}

	static ByteBuffer rgbTexture(uint32 format) {
		const bool nested = format == 21;
		const bool rgb16 = format == 24;
		const uint32 size = nested ? 32 : (rgb16 ? 256 : 4);
		const uint32 payload = size * size * (rgb16 ? 2 : 4);
		ByteBuffer bytes = texture("Test.d3dtx", size, size);
		bytes.resize(50 + (nested ? 77 : 0) + 69 + 128 + payload);
		byte *p = bytes.data() + 50;
		if (nested) {
			memmove(p + 77, p, 69 + 128);
			memset(p, 0, 77);
			memcpy(p, "101110", 6);
			WRITE_LE_UINT32(p + 6, 1);
			WRITE_LE_UINT32(p + 10, 51);
			WRITE_LE_UINT32(p + 14, size);
			WRITE_LE_UINT32(p + 18, size);
			p[30] = p[55] = p[56] = '0';
			WRITE_LE_UINT32(p + 35, 32);
			WRITE_LE_UINT32(p + 61, 2);
			p += 77;
		}
		memcpy(p, format == 22 ? "101110" : "111110", 6);
		WRITE_LE_UINT32(p + 6, nested ? 6 : (rgb16 ? 9 : 1));
		WRITE_LE_UINT32(p + 10, format);
		WRITE_LE_UINT32(p + 31, nested ? 3 : 0);
		WRITE_LE_UINT32(p + 47, nested ? 0xffffffff : 0);
		WRITE_LE_UINT32(p + 51, 0);
		WRITE_LE_UINT32(p + 65, 128 + payload);
		byte *dds = p + 69;
		WRITE_LE_UINT32(dds + 80, nested ? 0x41 : 0x40);
		WRITE_LE_UINT32(dds + 84, 0);
		WRITE_LE_UINT32(dds + 88, rgb16 ? 16 : 32);
		WRITE_LE_UINT32(dds + 92, rgb16 ? 0x7c00 : 0xff0000);
		WRITE_LE_UINT32(dds + 96, rgb16 ? 0x3e0 : 0xff00);
		WRITE_LE_UINT32(dds + 100, rgb16 ? 0x1f : 0xff);
		WRITE_LE_UINT32(dds + 104, nested ? 0xff000000 : 0);
		WRITE_LE_UINT32(dds + 108, nested ? 0x1002 : 0x1000);
		memset(dds + 128, 0, payload);
		WRITE_LE_UINT32(dds + 128, rgb16 ? 0xfe017e01 : 0x0d2a1711);
		return bytes;
	}

	void reject(const ByteBuffer &bytes, const char *code = nullptr) {
		TextureDefinition result;
		result.filename = "previous";
		result.width = 8;
		result.format = TextureDefinition::kBC1;
		result.bc3Blocks.push_back(42);
		Diagnostic error;
		TS_ASSERT(!TextureReader::parse(bytes, result, error));
		TS_ASSERT(!error.code.empty() && !error.detail.empty());
		if (code)
			TS_ASSERT_EQUALS(error.code, code);
		TS_ASSERT_EQUALS(result.filename, "previous");
		TS_ASSERT_EQUALS(result.width, 8u);
		TS_ASSERT_EQUALS(result.format, TextureDefinition::kBC1);
		TS_ASSERT_EQUALS(result.bc3Blocks.size(), 1u);
	}

public:
	void test_measured_layouts() {
		const struct { uint length, width, height; } layouts[] = {
			{32, 512, 512}, {36, 512, 512}, {36, 1024, 128}, {40, 1024, 128}
		};
		for (const auto &layout : layouts) {
			Common::String name = ".d3dtx";
			while (name.size() < layout.length)
				name = "x" + name;
			const ByteBuffer bytes = texture(name, layout.width, layout.height);
			TextureDefinition result;
			Diagnostic error;
			TS_ASSERT(TextureReader::parse(bytes, result, error));
			TS_ASSERT_EQUALS(result.filename, name);
			TS_ASSERT(result.mipmapped);
			TS_ASSERT_EQUALS(result.width, layout.width);
			TS_ASSERT_EQUALS(result.height, layout.height);
			TS_ASSERT_EQUALS(result.bc3Blocks, ByteBuffer(layout.width * layout.height, 0xa5));
		}
	}

	void test_mipmapped_inventory_icon() {
		ByteBuffer bytes = texture("Test.d3dtx", 256, 256);
		byte *p = bytes.data() + 40 + 10;
		memcpy(p, "110010", 6);
		WRITE_LE_UINT32(p + 6, 9);
		WRITE_LE_UINT32(p + 51, 0);
		Diagnostic error;
		TextureDefinition result;
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		TS_ASSERT(result.mipmapped);
		WRITE_LE_UINT32(p + 6, 8);
		reject(bytes, "texture_wrapper");
	}
	void test_mipmapped_title_banner() {
		ByteBuffer bytes = bc1(1024, 11);
		bytes.resize(bytes.size() - 1024 * (1024 - 128) / 2);
		byte *p = bytes.data() + 40 + 10;
		memcpy(p, "110110", 6);
		WRITE_LE_UINT32(p + 18, 128);
		WRITE_LE_UINT32(p + 65, 128 + 1024 * 128 / 2);
		WRITE_LE_UINT32(p + 69 + 12, 128);
		Diagnostic error;
		TextureDefinition result;
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		TS_ASSERT(result.mipmapped);
		WRITE_LE_UINT32(p + 47, 1);
		reject(bytes, "texture_wrapper");
	}
	void test_ui_material_wrappers() {
		for (int variant = 1; variant <= 2; ++variant) {
			ByteBuffer bytes = texture();
			byte *p = bytes.data() + 40 + 10;
			memcpy(p, "101110", 6);
			WRITE_LE_UINT32(p + 6, 1);
			WRITE_LE_UINT32(p + 47, variant);
			WRITE_LE_UINT32(p + 51, 0);
			Diagnostic error;
			TextureDefinition result;
			TS_ASSERT(TextureReader::parse(bytes, result, error));
			TS_ASSERT(!result.mipmapped);
			WRITE_LE_UINT32(p + 6, 0);
			reject(bytes, "texture_wrapper");
			memcpy(p, "111110", 6);
			WRITE_LE_UINT32(p + 6, 8);
			TS_ASSERT(TextureReader::parse(bytes, result, error));
			TS_ASSERT(result.mipmapped);
			WRITE_LE_UINT32(p + 51, 2);
			reject(bytes, "texture_wrapper");
		}
	}
	void test_downscaled_dds_level_uses_stored_dimensions() {
		for (uint tag : {12u, 13u}) {
			ByteBuffer bytes = texture("Test.d3dtx", 1024, 1024);
			byte *p = bytes.data() + 40 + 10;
			WRITE_LE_UINT32(p + 6, tag);
			WRITE_LE_UINT32(p + 14, tag == 12 ? 2048 : 4096);
			WRITE_LE_UINT32(p + 18, 2048);
			WRITE_LE_UINT32(p + 47, 2);
			WRITE_LE_UINT32(p + 51, 0);
			Diagnostic error;
			TextureDefinition result;
			TS_ASSERT(TextureReader::parse(bytes, result, error));
			TS_ASSERT_EQUALS(result.width, 1024u);
			TS_ASSERT_EQUALS(result.height, 1024u);
			TS_ASSERT_EQUALS(result.bc3Blocks.size(), 1048576u);
			ByteBuffer rgba;
			TS_ASSERT(TextureReader::decodeRGBA(result, rgba, error));
			TS_ASSERT_EQUALS(rgba.size(), 4194304u);

			for (uint offset : {14u, 18u, 69u + 12, 69u + 16}) {
				p[offset + 1] ^= 4;
				reject(bytes);
				p[offset + 1] ^= 4;
			}
			WRITE_LE_UINT32(p + 51, 1);
			reject(bytes, "texture_wrapper");
			WRITE_LE_UINT32(p + 51, 0);
			WRITE_LE_UINT32(p + 6, 14);
			reject(bytes, "texture_wrapper");
			WRITE_LE_UINT32(p + 6, 11);
			reject(bytes, "texture_dimensions");
		}
	}

	void test_bc1_color_selectors_and_transparency() {
		ByteBuffer bytes = bc1(128, 8);
		byte *p = bytes.data() + 40 + 10;
		byte *first = p + 69 + 128;
		const byte blocks[] = {
			0, 0xf8, 0x1f, 0, 0xe4, 0xe4, 0xe4, 0xe4,
			0x1f, 0, 0, 0xf8, 0xe4, 0xe4, 0xe4, 0xe4,
			0xff, 0xff, 0xff, 0xff, 0xe4, 0xe4, 0xe4, 0xe4
		};
		memcpy(first, blocks, sizeof(blocks));
		Diagnostic error;
		TextureDefinition result;
		ByteBuffer rgba;
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		TS_ASSERT(TextureReader::decodeRGBA(result, rgba, error));
		TS_ASSERT_EQUALS(rgba.size(), 65536u);
		const byte row[] = {
			255, 0, 0, 255, 0, 0, 255, 255, 170, 0, 85, 255, 85, 0, 170, 255,
			0, 0, 255, 255, 255, 0, 0, 255, 127, 0, 127, 255, 0, 0, 0, 0,
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 0
		};
		if (rgba.size() == 65536)
			for (uint y = 0; y < 4; ++y)
				TS_ASSERT_SAME_DATA(rgba.data() + y * 512, row, sizeof(row));

		p[69 + 87] = '5';
		reject(bytes, "texture_dds");
		p[69 + 87] = '1';
		WRITE_LE_UINT32(p + 65, 128 + 8191);
		bytes.resize(bytes.size() - 1);
		reject(bytes, "texture_payload");
	}

	void test_scenery_light_maps_keep_source_size_when_reduced() {
		Diagnostic error;
		TextureDefinition result;
		ByteBuffer bytes = texture("Test.d3dtx", 1024, 1024);
		byte *p = bytes.data() + 50;
		memcpy(p, "101110", 6);
		WRITE_LE_UINT32(p + 6, 1);
		WRITE_LE_UINT32(p + 14, 2048);
		WRITE_LE_UINT32(p + 18, 2048);
		WRITE_LE_UINT32(p + 31, 1);
		WRITE_LE_UINT32(p + 47, 2);
		WRITE_LE_UINT32(p + 51, 0);
		p[55] = '1';
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		TS_ASSERT_EQUALS(result.width, 1024u);
		// Each source dimension is capped independently during import.
		WRITE_LE_UINT32(p + 14, 1024);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 47, 1);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 14, 512);
		reject(bytes, "texture_dimensions");
		WRITE_LE_UINT32(p + 14, 1025);
		reject(bytes, "texture_wrapper");
		bytes = bc1(32, 6);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
	}

	void test_wide_compressed_imports_and_small_light_maps() {
		TextureDefinition result;
		Diagnostic error;
		ByteBuffer bytes = bc1(1024, 12);
		byte *p = bytes.data() + 50;
		WRITE_LE_UINT32(p + 14, 2048);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 18, 512);
		reject(bytes);
		bytes = texture("Test.d3dtx", 32, 512);
		p = bytes.data() + 50;
		memcpy(p, "101110", 6);
		WRITE_LE_UINT32(p + 6, 1);
		WRITE_LE_UINT32(p + 31, 1);
		WRITE_LE_UINT32(p + 51, 0);
		p[55] = '1';
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		TS_ASSERT_EQUALS(result.width, 32u);
		TS_ASSERT_EQUALS(result.height, 512u);
		WRITE_LE_UINT32(p + 47, 3);
		reject(bytes, "texture_wrapper");
	}

	void test_bc1_import_metadata() {
		Diagnostic error;
		TextureDefinition result;
		ByteBuffer bytes = bc1(512, 10);
		byte *p = bytes.data() + 40 + 10;
		for (uint size : {128u, 256u, 512u}) {
			WRITE_LE_UINT32(p + 22, size);
			WRITE_LE_UINT32(p + 26, size);
			TS_ASSERT(TextureReader::parse(bytes, result, error));
			WRITE_LE_UINT32(p + 39, size == 512 ? 174912 : 43840);
			if (size == 128)
				reject(bytes, "texture_wrapper");
			else
				TS_ASSERT(TextureReader::parse(bytes, result, error));
			WRITE_LE_UINT32(p + 39, 1);
			reject(bytes, "texture_wrapper");
			WRITE_LE_UINT32(p + 39, 0);
			WRITE_LE_UINT32(p + 26, 0);
			reject(bytes, "texture_wrapper");
		}
		WRITE_LE_UINT32(p + 22, 0);
		WRITE_LE_UINT32(p + 6, 1);
		memcpy(p, "101110", 6);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 51, 1);
		reject(bytes, "texture_wrapper");

		bytes = bc1(1024, 11);
		p = bytes.data() + 50;
		WRITE_LE_UINT32(p + 22, 512);
		WRITE_LE_UINT32(p + 26, 512);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 39, 174912);
		reject(bytes, "texture_wrapper");
	}

	void test_other_bc3_import_profiles() {
		Diagnostic error;
		TextureDefinition result;
		ByteBuffer bytes = texture("Test.d3dtx", 512, 512);
		byte *p = bytes.data() + 40 + 10;
		WRITE_LE_UINT32(p + 47, 0);
		WRITE_LE_UINT32(p + 51, 0);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 51, 1);
		reject(bytes, "texture_wrapper");

		bytes = texture("Test.d3dtx", 1024, 128);
		p = bytes.data() + 40 + 10;
		memcpy(p, "100010", 6);
		WRITE_LE_UINT32(p + 6, 1);
		WRITE_LE_UINT32(p + 47, 1);
		WRITE_LE_UINT32(p + 51, 0);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 6, 10);
		reject(bytes, "texture_wrapper");

		bytes = texture("Test.d3dtx", 512, 1024);
		p = bytes.data() + 40 + 10;
		memcpy(p, "101110", 6);
		WRITE_LE_UINT32(p + 6, 1);
		WRITE_LE_UINT32(p + 31, 1);
		WRITE_LE_UINT32(p + 51, 0);
		reject(bytes, "texture_wrapper");
		p[55] = '1';
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 31, 0);
		reject(bytes, "texture_wrapper");

		bytes = texture("Test.d3dtx", 128, 128);
		p = bytes.data() + 40 + 10;
		WRITE_LE_UINT32(p + 6, 8);
		WRITE_LE_UINT32(p + 22, 128);
		WRITE_LE_UINT32(p + 26, 128);
		WRITE_LE_UINT32(p + 47, 2);
		WRITE_LE_UINT32(p + 51, 0);
		TS_ASSERT(TextureReader::parse(bytes, result, error));
		WRITE_LE_UINT32(p + 22, 256);
		reject(bytes, "texture_wrapper");
	}

	void test_single_level_rgb_and_nested_argb() {
		const struct { uint32 format, size; byte first[4]; } profiles[] = {
			{22, 4, {42, 23, 17, 255}},
			{24, 256, {255, 132, 8, 255}},
			{21, 32, {42, 23, 17, 13}}
		};
		for (const auto &profile : profiles) {
			ByteBuffer bytes = rgbTexture(profile.format);
			Diagnostic error;
			TextureDefinition result;
			ByteBuffer rgba;
			TS_ASSERT(TextureReader::parse(bytes, result, error));
			TS_ASSERT(TextureReader::decodeRGBA(result, rgba, error));
			TS_ASSERT_EQUALS(rgba.size(), profile.size * profile.size * 4);
			if (rgba.size() >= 8) {
				TS_ASSERT_SAME_DATA(rgba.data(), profile.first, 4);
				if (profile.format == 24)
					TS_ASSERT_SAME_DATA(rgba.data() + 4, profile.first, 4);
				TS_ASSERT_EQUALS(rgba.back(), profile.format == 21 ? 0 : 255);
			}
			const uint dds = 50 + (profile.format == 21 ? 77 : 0) + 69;
			for (uint i = 50; i < dds + 128; ++i) {
				bytes[i] ^= 0x80;
				reject(bytes);
				bytes[i] ^= 0x80;
			}
			bytes.resize(bytes.size() - 1);
			WRITE_LE_UINT32(bytes.data() + dds - 4, bytes.size() - dds);
			reject(bytes, "texture_payload");
		}
	}

	void test_nested_payload_requires_both_wrappers() {
		const ByteBuffer bytes = rgbTexture(21);
		for (uint n = 50 + 69 + 128; n < 50 + 77 + 69 + 128; ++n)
			reject(ByteBuffer(bytes.data(), n), "truncated_texture");
		ByteBuffer direct(bytes.data(), 50);
		direct.push_back(ByteBuffer(bytes.data() + 50 + 77, bytes.size() - 50 - 77));
		reject(direct, "texture_wrapper");
	}

	void test_header_and_payload_integrity() {
		ByteBuffer bytes = texture();
		for (uint i = 0; i < bytes.size(); ++i)
			reject(ByteBuffer(bytes.data(), i));
		const uint wrapper = 36 + 10;
		const uint dds = wrapper + 73;
		for (uint i = 0; i < dds + 128; ++i) {
			if (i >= 36 && i < wrapper)
				continue;
			bytes[i] ^= 0x80;
			reject(bytes);
			bytes[i] ^= 0x80;
		}
		bytes.push_back(0);
		WRITE_LE_UINT32(bytes.data() + dds - 4, 145);
		reject(bytes, "texture_payload");
		bytes.resize(dds + 128 + 15);
		WRITE_LE_UINT32(bytes.data() + dds - 4, 143);
		reject(bytes, "texture_payload");
		bytes.resize(16 * 1024 * 1024 + 1);
		reject(bytes, "texture_size");
	}

	void test_invalid_names_dimensions_and_duplicate_header() {
		reject(texture("../test.d3dtx"), "invalid_texture_name");
		reject(texture(".d3dtx"), "invalid_texture_name");
		reject(texture("test.dds"), "invalid_texture_name");
		ByteBuffer bytes = texture();
		bytes[37] = 0;
		reject(bytes, "invalid_texture_name");
		const uint wrapper = 36 + 10;
		const uint dds = wrapper + 73;
		for (uint32 size : {0u, 3u, 6u, 4096u, 4100u, 0xfffffffcu}) {
			bytes = texture();
			WRITE_LE_UINT32(bytes.data() + wrapper + 18, size);
			WRITE_LE_UINT32(bytes.data() + wrapper + 22, size);
			WRITE_LE_UINT32(bytes.data() + dds + 12, size);
			WRITE_LE_UINT32(bytes.data() + dds + 16, size);
			reject(bytes, "texture_dimensions");
		}
		bytes = texture("Test.d3dtx", 16, 16);
		memcpy(bytes.data() + dds + 128, bytes.data() + dds, 128);
		reject(bytes, "texture_payload");
	}

	void test_default_cursor_member_keeps_the_use_cursor_import_name() {
		Diagnostic error;
		TextureDefinition result;
		Store store;
		TS_ASSERT(store.add("cursor_default.d3dtx", texture("cursor_use.d3dtx", 64, 64), error));
		TS_ASSERT(TextureReader::load(store, "cursor_default.d3dtx", result, error));
		TS_ASSERT_EQUALS(result.filename, "cursor_default.d3dtx");
	}

	void test_load_checks_internal_filename() {
		Diagnostic error;
		TextureDefinition result;
		Store good, bad;
		TS_ASSERT(good.add("test.d3dtx", texture(), error));
		TS_ASSERT(TextureReader::load(good, "TEST.D3DTX", result, error));
		TS_ASSERT_EQUALS(result.filename, "Test.d3dtx");
		TS_ASSERT(bad.add("other.d3dtx", texture(), error));
		TS_ASSERT(!TextureReader::load(bad, "other.d3dtx", result, error));
		TS_ASSERT_EQUALS(error.code, "texture_name_mismatch");
		TS_ASSERT_EQUALS(error.resource, "other.d3dtx");
		TS_ASSERT(!TextureReader::load(good, "../test.d3dtx", result, error));
		TS_ASSERT_EQUALS(error.code, "invalid_texture_name");
	}
};
