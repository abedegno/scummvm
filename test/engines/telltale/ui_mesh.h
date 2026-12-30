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
#include "telltale/ui_mesh.h"

class TelltaleUIMeshTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using UIMesh = Telltale::UIMesh;
	using UIMeshReader = Telltale::UIMeshReader;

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

	struct Bits {
		ByteBuffer data;
		uint pos = 0;

		void put(uint value, uint width) {
			for (uint i = 0; i < width; ++i) {
				if (!(pos % 8))
					data.push_back(0);
				data.back() |= ((value >> i) & 1) << (pos++ % 8);
			}
		}

		void write(ByteBuffer &out) const {
			TelltaleFixtures::word(out, data.size());
			out.push_back(data);
		}
	};

	struct Fixture {
		ByteBuffer bytes;
		Common::Array<uint> floatOffsets;
		uint bounds, lastVertex, texture, material, palette, indices, positions, weights, joints, uv;

		void word(uint32 n) { TelltaleFixtures::word(bytes, n); }
		void number(float value) {
			floatOffsets.push_back(bytes.size());
			bytes.resize(bytes.size() + 4);
			WRITE_LE_FLOAT32(bytes.data() + bytes.size() - 4, value);
		}
		void id(uint64 value) {
			word((uint32)value);
			word((uint32)(value >> 32));
		}
		void descriptor(uint64 type, uint32 version) {
			id(type);
			word(version);
		}
		void text(const char *s) {
			word(strlen(s));
			bytes.push_back(ByteBuffer((const byte *)s, strlen(s)));
		}
		void box() {
			for (float v : {-3.f, -4.f, .25f, 3.f, 4.f, .25f})
				number(v);
		}
		void stream(uint kind, uint stride, bool compressed = true) {
			word(4);
			word(stride);
			word(kind);
			word(compressed);
		}
		void constant(uint kind, float x, float y) {
			stream(kind, 12);
			for (byte width : {2, 0, 0, 2})
				bytes.push_back(width);
			number(0);
			number(0);
			number(x);
			number(y);
			Bits bits;
			bits.put(1, 1);
			bits.put(0, 2);
			bits.put(3, 2);
			bits.put(kind == 4 ? 7 : 0, 3);
			bits.write(bytes);
		}

		// Trace three edges of a rectangle, each with its own quantized scale.
		void rectangle(bool xyz) {
			stream(xyz ? 1 : 3, xyz ? 12 : 8);
			bytes.push_back(2);
			bytes.push_back(1);
			bytes.push_back(1);
			if (xyz)
				bytes.push_back(0);
			bytes.push_back(1);
			number(xyz ? 6 : .5f);
			number(xyz ? 8 : .75f);
			number(xyz ? -3 : .25f);
			number(xyz ? -4 : .75f);
			if (xyz)
				number(.25f);
			Bits bits;
			for (uint i = 0; i < 3; ++i) {
				bits.put(1, 1);
				bits.put(i == 1 ? 3 : 0, 2);
				bits.put(i != 1, 1);
				bits.put(i == 1, 1);
				bits.put(1, 1);
				if (xyz)
					bits.put(0, 1);
				bits.put(i == 0 || (xyz && i == 1), 1);
			}
			bits.write(bytes);
		}

		explicit Fixture(bool skin = false, bool rawPosition = false) {
			bytes = ByteBuffer((const byte *)"ERTM", 4);
			word(skin ? 11 : 10);
			descriptor(0x98a19836cf4ccb7dULL, 0x97f682b5);
			descriptor(0x75d9082d642e1791ULL, 0xc81466fd);
			descriptor(0xef63f3fbae7b5be9ULL, 0x7c65441e);
			descriptor(0x004f023463d89fb0ULL, 0x8472f3d3);
			descriptor(0x852a87571e57ccf8ULL, 0x3fb74dcb);
			descriptor(0xc16762f7763d62abULL, 0xbda12e25);
			descriptor(0x7bbca244e61f1a07ULL, 0x6dfc6c4c);
			if (skin)
				descriptor(0x920de72bc933501cULL, 0xf05f0ae2);
			descriptor(0x84283cb979d71641ULL, 0x1d4adba7);
			descriptor(0x5d530fd1e2eaebf0ULL, 0x1408609d);
			descriptor(0x3223b5b39079800dULL, 0x8724fb14);
			text("Tile.d3dmesh");
			word(1);
			bytes.push_back(skin ? '1' : '0');
			bounds = bytes.size();
			box();
			word(1);
			id(0);
			id(0x617129efbe97b7a7ULL);
			for (uint i = 0; i < 3; ++i)
				word(0);
			lastVertex = bytes.size();
			word(3);
			word(0);
			word(2);
			text("paper");
			box();
			for (float v : {0.f, 0.f, .25f, 5.f})
				number(v);
			texture = bytes.size();
			text("Fold.d3dtx");
			material = bytes.size();
			for (uint i = 0; i < 6; ++i)
				word(0);
			bytes.push_back('1');
			word(0);
			word(6);
			bytes.push_back('0');
			bytes.push_back('0');
			word(0);
			bytes.push_back('0');
			word(0);
			number(0);
			for (uint i = 0; i < 2; ++i) {
				for (uint j = 0; j < 8; ++j)
					number(j % 4 == 3 ? 1 : 0);
				if (!i)
					bytes.push_back('0');
			}
			for (uint i = 0; i < 3; ++i)
				number(0);
			for (uint i = 0; i < 5; ++i)
				bytes.push_back('0');
			word(0);
			word(0);
			number(0);
			word(3);
			number(.5f);
			word(4);
			bytes.push_back('0');
			word(0);
			text("Simple");
			palette = bytes.size();
			word(skin);
			if (skin) {
				word(2);
				id(101);
				id(202);
			}
			bytes.push_back(ByteBuffer((const byte *)"0010", 4));
			word(1);
			bytes.push_back('0');
			word(skin ? 0x477 : 0x447);
			bytes.push_back('0');
			indices = bytes.size();
			word(101);
			word(6);
			word(1);
			bytes.push_back(0);
			bytes.push_back(0);
			Bits bits;
			bits.put(1, 4);
			bits.put(2, 7);
			bits.put(2, 2);
			bits.put(2, 2);
			bits.put(2, 4);
			bits.put(3, 7);
			bits.put(0, 3);
			bits.put(2, 3);
			bits.put(7, 3);
			bits.write(bytes);
			positions = bytes.size();
			if (rawPosition) {
				stream(1, 12, false);
				for (uint i = 0; i < 4; ++i) {
					number(i == 1 || i == 2 ? 3 : -3);
					number(i < 2 ? -4 : 4);
					number(.25f);
				}
			} else {
				rectangle(true);
			}
			constant(2, 0, 0);
			if (skin) {
				weights = bytes.size();
				constant(4, 1, 0);
				joints = bytes.size();
				stream(5, 4, false);
				for (uint i = 0; i < 4; ++i)
					word(i % 2 ? 4 : 0);
			}
			uv = bytes.size();
			rectangle(false);
			constant(2, 0, 1.5f);
		}
	};

	// A 4 by 4 grid stored in alternating directions with two UV sets.
	struct Grid : Fixture {
		uint secondUV;

		void attribute(uint kind, float step, float x, float y, uint xBits = 3) {
			word(16);
			word(kind == 3 ? 8 : 12);
			word(kind);
			word(1);
			const byte xWidth = xBits > 3 ? 3 : 2;
			bytes.push_back(2);
			bytes.push_back(xWidth);
			bytes.push_back(2);
			if (kind == 1)
				bytes.push_back(0);
			bytes.push_back(4);
			number(step);
			number(step);
			number(x);
			number(y);
			if (kind == 1)
				number(0);
			Bits bits;
			for (uint i = 1; i < 16; ++i) {
				const bool row = i % 4 == 0;
				bits.put(1, 1);
				bits.put(0, 2);
				bits.put(row || !step ? 0 : xBits, xWidth);
				bits.put(row && step ? 3 : 0, 2);
				bits.put(1, 4);
				if (kind != 3)
					bits.put(0, 1);
				if (step) {
					const uint width = row ? 3 : xBits;
					bits.put(row || !(i / 4 % 2) ? (1u << width) - 1 : 0, width);
				}
			}
			bits.write(bytes);
		}

		uint index(uint x, uint y) const { return 4 * y + (y % 2 ? 3 - x : x); }

		explicit Grid(uint xBits = 3) {
			bytes.resize(indices);
			for (uint at : {bounds, texture - 40}) {
				WRITE_LE_FLOAT32(bytes.data() + at, -3.1f);
				WRITE_LE_FLOAT32(bytes.data() + at + 4, -3.f);
				WRITE_LE_FLOAT32(bytes.data() + at + 8, 0.f);
				WRITE_LE_FLOAT32(bytes.data() + at + 12, 3.1f);
				WRITE_LE_FLOAT32(bytes.data() + at + 16, 3.f);
				WRITE_LE_FLOAT32(bytes.data() + at + 20, 0.f);
			}
			WRITE_LE_FLOAT32(bytes.data() + texture - 8, 0.f);
			WRITE_LE_FLOAT32(bytes.data() + texture - 4, 4.25f);
			WRITE_LE_UINT32(bytes.data() + lastVertex, 15);
			WRITE_LE_UINT32(bytes.data() + lastVertex + 8, 18);
			WRITE_LE_UINT32(bytes.data() + material + 29, 54);
			bytes[material + 33] = '1';
			WRITE_LE_UINT32(bytes.data() + material + 142, 1);
			WRITE_LE_UINT32(bytes.data() + indices - 5, 0x4c7);
			word(101);
			word(54);
			word(1);
			bytes.push_back(0);
			bytes.push_back(0);
			Bits bits;
			bits.put(4, 4);
			bits.put(53, 7);
			int prev = 0;
			for (uint y = 0; y < 3; ++y) {
				for (uint x = 0; x < 3; ++x) {
					for (uint i : {index(x, y), index(x + 1, y), index(x, y + 1),
					               index(x, y + 1), index(x + 1, y), index(x + 1, y + 1)}) {
						if (i || prev) {
							bits.put((int)i < prev, 1);
							bits.put(ABS((int)i - prev), 4);
						}
						prev = i;
					}
				}
			}
			bits.write(bytes);
			positions = bytes.size();
			attribute(1, 2, -3, -3, xBits);
			attribute(2, 0, 0, 0);
			uv = bytes.size();
			attribute(3, .0625f, .015625f, 0);
			secondUV = bytes.size();
			attribute(3, .25f, .125f, .125f);
			attribute(2, 0, 0, 1);
		}
	};

	void reject(const ByteBuffer &bytes) {
		Diagnostic error;
		UIMesh mesh;
		mesh.filename = "previous";
		mesh.indices.push_back(17);
		TS_ASSERT(!UIMeshReader::parse(bytes, mesh, error));
		TS_ASSERT(!error.code.empty() && !error.detail.empty());
		TS_ASSERT_EQUALS(mesh.filename, "previous");
		TS_ASSERT_EQUALS(mesh.indices.size(), 1u);
		TS_ASSERT_EQUALS(mesh.indices[0], 17);
	}

public:
	void test_preserves_the_first_of_two_packed_uv_sets() {
		const Grid g;
		UIMesh mesh;
		Diagnostic error;
		TS_ASSERT(UIMeshReader::parse(g.bytes, mesh, error));
		TS_ASSERT_EQUALS(mesh.indices.size(), 54u);
		TS_ASSERT_EQUALS(mesh.vertices.size(), 16u);
		if (mesh.vertices.size() != 16)
			return;
		for (uint y = 0; y < 4; ++y) {
			for (uint x = 0; x < 4; ++x) {
				const auto &v = mesh.vertices[g.index(x, y)];
				TS_ASSERT_EQUALS(v.x, 2.f * x - 3.f);
				TS_ASSERT_EQUALS(v.y, 2.f * y - 3.f);
				TS_ASSERT_EQUALS(v.u, x / 16.f + 1.f / 64.f);
				TS_ASSERT_EQUALS(v.v, y / 16.f);
			}
		}
	}

	void test_grid_bounds_allow_at_most_half_a_packed_x_step() {
		// A 0.1 error fits the four-bit half-step (2/15), but exceeds the five-bit one (2/31).
		UIMesh mesh;
		Diagnostic error;
		TS_ASSERT(UIMeshReader::parse(Grid(4).bytes, mesh, error));
		Grid fine(5);
		reject(fine.bytes);
		for (uint at : {fine.bounds, fine.texture - 40}) {
			WRITE_LE_FLOAT32(fine.bytes.data() + at, -3.0625f);
			WRITE_LE_FLOAT32(fine.bytes.data() + at + 12, 3.0625f);
		}
		TS_ASSERT(UIMeshReader::parse(fine.bytes, mesh, error));
	}

	void test_extra_uv_and_coordinate_tolerances_are_layout_specific() {
		const Grid g;
		for (uint at : {g.indices - 5, g.secondUV, g.secondUV + 4, g.secondUV + 8,
		                g.secondUV + 12, g.secondUV + 28, g.secondUV + 36}) {
			ByteBuffer bytes = g.bytes;
			WRITE_LE_UINT32(bytes.data() + at, 0xffffffff);
			reject(bytes);
		}
		for (uint axis : {0u, 1u, 2u}) {
			ByteBuffer bytes = g.bytes;
			for (uint at : {g.bounds, g.texture - 40})
				WRITE_LE_FLOAT32(bytes.data() + at + axis * 4, axis == 0 ? -3.5f : axis == 1 ? -3.1f : -.1f);
			reject(bytes);
		}
		ByteBuffer bytes = g.bytes;
		WRITE_LE_FLOAT32(bytes.data() + g.texture - 4, 4.4f);
		reject(bytes);
		bytes = g.bytes;
		WRITE_LE_UINT32(bytes.data() + g.indices - 5, 0x447);
		reject(bytes);
		bytes = g.bytes;
		WRITE_LE_FLOAT32(bytes.data() + g.uv + 28, .1f);
		reject(bytes);
		Fixture one;
		WRITE_LE_UINT32(one.bytes.data() + one.indices - 5, 0x4c7);
		reject(one.bytes);
		for (uint at : {one.bounds, one.texture - 40})
			WRITE_LE_FLOAT32(one.bytes.data() + at, -3.1f);
		WRITE_LE_UINT32(one.bytes.data() + one.indices - 5, 0x447);
		reject(one.bytes);
	}

	void test_decodes_signed_triangle_runs_positions_and_uvs_in_the_bind_pose() {
		for (bool skin : {false, true}) {
			UIMesh mesh;
			Diagnostic error;
			error.code = "stale";
			TS_ASSERT(UIMeshReader::parse(Fixture(skin).bytes, mesh, error));
			TS_ASSERT(error.code.empty());
			TS_ASSERT_EQUALS(mesh.filename, "Tile.d3dmesh");
			TS_ASSERT_EQUALS(mesh.texture, "Fold.d3dtx");
			TS_ASSERT_EQUALS(mesh.materialMode, 3u);
			TS_ASSERT_EQUALS(mesh.vertices.size(), 4u);
			const uint16 expected[] = {0, 1, 2, 2, 3, 0};
			TS_ASSERT_EQUALS(mesh.indices, Common::Array<uint16>(expected, ARRAYSIZE(expected)));
			if (mesh.vertices.size() != 4)
				return;
			for (uint i = 0; i < 4; ++i) {
				const Telltale::UIVertex &v = mesh.vertices[i];
				TS_ASSERT_EQUALS(v.x, i == 1 || i == 2 ? 3.f : -3.f);
				TS_ASSERT_EQUALS(v.y, i < 2 ? -4.f : 4.f);
				TS_ASSERT_EQUALS(v.z, .25f);
				TS_ASSERT_EQUALS(v.u, i == 1 || i == 2 ? .75f : .25f);
				TS_ASSERT_EQUALS(v.v, i < 2 ? .75f : 0.f);
			}
		}
	}

	void test_raw_positions_and_bounded_numeric_fields() {
		Fixture f(false, true);
		UIMesh mesh;
		Diagnostic error;
		TS_ASSERT(UIMeshReader::parse(f.bytes, mesh, error));
		if (mesh.vertices.size() == 4)
			TS_ASSERT_EQUALS(mesh.vertices[2].y, 4.f);
		WRITE_LE_FLOAT32(f.bytes.data() + f.positions + 16, -6.f);
		reject(f.bytes);
	}

	void test_rejects_nonfinite_and_oversized_inputs_in_every_float_field() {
		for (bool skin : {false, true}) {
			const Fixture f(skin, !skin);
			for (uint offset : f.floatOffsets) {
				for (uint32 value : {0x7f800000u, 0xff800000u, 0x7fc00000u, 0xff800001u, 0x7f7fffffu}) {
					ByteBuffer bytes = f.bytes;
					WRITE_LE_UINT32(bytes.data() + offset, value);
					// Keep the two boxes equal so validation reaches their coordinates.
					if (offset >= f.bounds && offset < f.bounds + 24)
						WRITE_LE_UINT32(bytes.data() + f.texture - 40 + (offset - f.bounds), value);
					reject(bytes);
				}
			}
		}
	}

	void test_checks_every_length_and_rejects_trailing_data() {
		Fixture f(true);
		for (uint i = 0; i < f.bytes.size(); ++i)
			reject(ByteBuffer(f.bytes.data(), i));
		f.bytes.push_back(0);
		reject(f.bytes);
	}

	void test_rejects_corrupt_headers_values_ranges_and_streams() {
		const Fixture f(true);
		for (uint pos : {0u, 4u, 28u, 140u, f.bounds, f.lastVertex, f.lastVertex + 8, f.texture,
		                 f.material + 29, f.material + 44, f.material + 142, f.palette + 4, f.indices,
		                 f.indices + 4, f.indices + 12, f.indices + 14, f.positions, f.positions + 4,
		                 f.positions + 8, f.positions + 12, f.positions + 16, f.positions + 21,
		                 f.positions + 29, f.positions + 41, f.weights + 28, f.joints + 16,
		                 f.uv + 20, f.uv + 28, f.uv + 36}) {
			ByteBuffer bytes = f.bytes;
			WRITE_LE_UINT32(bytes.data() + pos, 0xffffffff);
			reject(bytes);
		}
		for (uint pos : {144u, f.texture + 4, f.palette + 16, f.indices + 18, f.positions + 45, f.uv + 40}) {
			ByteBuffer bytes = f.bytes;
			bytes[pos] = 0;
			reject(bytes);
		}
	}

	void test_checks_each_delta_and_rejects_nonzero_padding() {
		const Fixture f;
		for (uint bit : {11, 32, 39}) {
			ByteBuffer bytes = f.bytes;
			bytes[f.indices + 18 + bit / 8] ^= 1 << (bit % 8);
			reject(bytes);
		}
	}

	void test_rejects_duplicate_bones_bad_indices_and_overweight_vertices() {
		const Fixture f(true);
		for (uint joint : {1, 8}) {
			ByteBuffer bytes = f.bytes;
			bytes[f.joints + 16] = joint;
			reject(bytes);
		}
		ByteBuffer bytes = f.bytes;
		WRITE_LE_UINT64(bytes.data() + f.palette + 16, 101);
		reject(bytes);
		bytes = f.bytes;
		WRITE_LE_FLOAT32(bytes.data() + f.weights + 32, .5f);
		reject(bytes);
	}

	void test_rejects_oversized_members_before_parsing() {
		Store store;
		Diagnostic error;
		UIMesh mesh;
		ByteBuffer bytes(65537, 0);
		reject(bytes);
		TS_ASSERT(store.add("huge.d3dmesh", bytes, error));
		TS_ASSERT(!UIMeshReader::load(store, "huge.d3dmesh", mesh, error));
		TS_ASSERT_EQUALS(error.code, "member_size");
	}

	void test_load_validates_names_and_preserves_previous_mesh() {
		Store store;
		Diagnostic error;
		UIMesh mesh;
		TS_ASSERT(store.add("tile.d3dmesh", Fixture().bytes, error));
		TS_ASSERT(UIMeshReader::load(store, "TILE.D3DMESH", mesh, error));
		for (const char *name : {"../tile.d3dmesh", "tile.d3dtx", ".d3dmesh", "f\x80.d3dmesh", "missing.d3dmesh"}) {
			TS_ASSERT(!UIMeshReader::load(store, name, mesh, error));
			TS_ASSERT_EQUALS(error.resource, name);
			TS_ASSERT_EQUALS(mesh.filename, "Tile.d3dmesh");
		}
		Store wrong;
		TS_ASSERT(wrong.add("other.d3dmesh", Fixture().bytes, error));
		TS_ASSERT(!UIMeshReader::load(wrong, "other.d3dmesh", mesh, error));
		TS_ASSERT_EQUALS(error.resource, "other.d3dmesh");
		TS_ASSERT_EQUALS(mesh.filename, "Tile.d3dmesh");
	}
};
