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

#ifndef TEST_TELLTALE_WORLD_MESH_H
#define TEST_TELLTALE_WORLD_MESH_H

#include <cxxtest/TestSuite.h>
#include "test/engines/telltale/fixtures.h"
#include "telltale/world_mesh.h"
#include "telltale/script_scheduler.h"

class TelltaleWorldMeshTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using WorldMesh = Telltale::WorldMesh;

	struct Bits {
		ByteBuffer data;
		uint pos = 0;

		void put(uint32 value, uint width) {
			for (uint i = 0; i < width; ++i) {
				if (!(pos % 8))
					data.push_back(0);
				data.back() |= ((value >> i) & 1) << (pos++ % 8);
			}
		}

		void append(ByteBuffer &bytes) const {
			TelltaleFixtures::word(bytes, data.size());
			bytes.push_back(data);
		}
	};

	// Two triangles using overlapping vertex ranges and separate materials.
	struct Fixture {
		ByteBuffer bytes;
		Common::Array<uint> floats;
		uint box, batchBox[2], count, ranges[2], texture, materialParam, mode, palettes, mask, indices, positions, normals, weights, joints, uv, tangents, alpha;

		void word(uint32 value) { TelltaleFixtures::word(bytes, value); }

		void number(float value) {
			floats.push_back(bytes.size());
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

		void tag(const char *text) {
			bytes.push_back(ByteBuffer((const byte *)text, strlen(text)));
		}

		void name(const char *text) {
			word(strlen(text));
			tag(text);
		}

		void bounds() {
			for (float v : {0, 0, 0, 2, 2, 0})
				number(v);
		}

		void batch(uint i, bool skin, bool dual, bool single = false) {
			id(i ? 0x617129efbe97b7a7ULL : 0);
			id(0x617129efbe97b7a7ULL);
			ranges[i] = bytes.size();
			word(skin ? i : 0);
			word(0);
			word(i);
			word(single ? 3 : i + 2);
			word(3 * i);
			word(single ? 2 : 1);
			name(i ? "Upper" : "Lower");
			batchBox[i] = bytes.size();
			bounds();
			for (float v : {1.f, 1.f, 0.f, 1.41421356f})
				number(v);
			texture = bytes.size();
			name(i ? "Leaf.d3dtx" : "Bark.d3dtx");
			for (uint j = 1; j < 7; ++j)
				name(dual && j == 4 ? "Shade.d3dtx" : "");
			tag("1");
			word(0);
			word(single ? 6 : 3);
			tag("01");
			materialParam = bytes.size();
			number(0);
			tag("0");
			name(dual && i ? "Ripple.d3dtx" : "");
			number(0);
			for (uint j = 0; j < 4; ++j) {
				if (j == 2)
					tag("0");
				for (float v : {0, 0, 0, 1})
					number(v);
			}
			for (uint j = 0; j < 3; ++j)
				number(0);
			tag("00000");
			for (uint j = 0; j < 3; ++j)
				number(0);
			mode = bytes.size();
			word(single ? 9 : i ? 3 : 0);
			number(.5f);
			word(4);
			tag("0");
			name(i ? "Simple" : "");
			name("Simple");
		}

		void stream(uint kind, uint stride, bool packed) {
			word(4);
			word(stride);
			word(kind);
			word(packed);
		}

		void constant(uint kind, float a, float b) {
			stream(kind, 12, true);
			for (byte w : {2, 0, 0, 2})
				bytes.push_back(w);
			for (float v : {0.f, 0.f, a, b})
				number(v);
			Bits bits;
			bits.put(1, 1);
			bits.put(0, 2);
			bits.put(3, 2);
			bits.put(kind == 4 ? 7 : 0, 3);
			bits.append(bytes);
		}

		// Move right, diagonally up and left, then right again.
		void square(uint kind, float scale, bool rawScale = false) {
			const bool xyz = kind == 1;
			stream(kind, xyz ? 12 : 8, true);
			for (byte w : {2, 1, 1})
				bytes.push_back(w);
			if (xyz)
				bytes.push_back(0);
			bytes.push_back(1);
			number(scale);
			number(scale);
			number(0);
			number(0);
			if (xyz)
				number(0);
			Bits bits;
			for (uint i = 0; i < 3; ++i) {
				bits.put(!rawScale, 1);
				if (rawScale)
					bits.put(0x3f800000, 32);
				else
					bits.put(0, 2);
				bits.put(1, 1);
				bits.put(i == 1, 1);
				bits.put(1, 1);
				if (xyz)
					bits.put(0, 1);
				bits.put(i != 1, 1);
				if (i == 1)
					bits.put(1, 1);
			}
			bits.append(bytes);
		}

		explicit Fixture(bool skin = false, bool dual = false, bool opacity = false, bool raw = false, bool single = false) {
			tag("ERTM");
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
			name("Square.d3dmesh");
			word(1);
			tag(skin ? "1" : "0");
			box = bytes.size();
			bounds();
			count = bytes.size();
			word(single ? 1 : 2);
			batch(0, skin, dual, single);
			if (!single)
				batch(1, skin, dual);
			palettes = bytes.size();
			word(skin ? 2 : 0);
			if (skin) {
				word(3);
				id(101);
				id(102);
				id(103);
				word(2);
				id(101);
				id(102);
			}
			tag(opacity ? "0011" : "0010");
			word(1);
			tag("0");
			mask = bytes.size();
			word(0x447 | (skin ? 0x30 : 0) | (dual ? 0x80 : 0) | (opacity ? 0x800 : 0));
			tag("0");
			indices = bytes.size();
			word(101);
			word(6);
			word(1);
			bytes.push_back(0);
			bytes.push_back(0);
			Bits bits;
			bits.put(2, 4);
			bits.put(5, 7);
			for (int delta : {1, 1, -1, 2, -1}) {
				bits.put(delta < 0, 1);
				bits.put(ABS(delta), 2);
			}
			bits.append(bytes);
			positions = bytes.size();
			if (raw) {
				stream(1, 12, false);
				for (float v : {0, 0, 0, 2, 0, 0, 0, 2, 0, 2, 2, 0})
					number(v);
			} else {
				square(1, 2);
			}
			normals = bytes.size();
			if (raw) {
				stream(2, 12, false);
				for (uint i = 0; i < 4; ++i) {
					number(0);
					number(.6f);
					number(.8f);
				}
			} else {
				constant(2, 0, 0);
			}
			if (skin) {
				weights = bytes.size();
				if (raw) {
					stream(4, 12, false);
					for (uint i = 0; i < 4; ++i) {
						number(.625f);
						number(.25f);
						number(.125f);
					}
				} else {
					constant(4, .625f, .25f);
				}
				joints = bytes.size();
				stream(5, 4, false);
				for (uint i = 0; i < 4; ++i)
					word(i ? 0x00000400 : 0x00080400);
			}
			uv = bytes.size();
			square(3, 1, true);
			if (dual)
				square(3, .5f);
			tangents = bytes.size();
			constant(2, 0, 1.57079633f);
			if (opacity) {
				alpha = bytes.size();
				stream(6, 4, false);
				for (float a : {0.f, .25f, .5f, 1.f})
					number(a);
			}
		}
	};

public:
	static ByteBuffer displayQuad() {
		Fixture f(false, false, false, false, true);
		WRITE_LE_UINT32(f.bytes.data() + f.mode, 1);
		f.bytes[f.materialParam - 2] = '1';
		return f.bytes;
	}

	static ByteBuffer vignette() {
		return Fixture(false, false, false, false, true).bytes;
	}

	void test_two_sided_material_flag_is_independent_of_the_second_flag() {
		Fixture f;
		WorldMesh mesh;
		Diagnostic error;
		f.bytes[f.materialParam - 2] = '1';
		f.bytes[f.materialParam - 1] = '0';
		TS_ASSERT(mesh.parse(f.bytes, error));
		if (mesh.batches.size() != 2)
			return;
		TS_ASSERT(!mesh.batches[0].twoSided);
		TS_ASSERT(mesh.batches[1].twoSided);
		f.bytes[f.materialParam - 2] = '2';
		reject(f.bytes);
	}

	void test_glow_is_per_batch_and_independent_of_blend_mode() {
		Fixture f;
		WorldMesh mesh;
		Diagnostic error;
		WRITE_LE_FLOAT32(f.bytes.data() + f.mode - 4, 1.f);
		TS_ASSERT(mesh.parse(f.bytes, error));
		if (mesh.batches.size() != 2)
			return;
		TS_ASSERT(!mesh.batches[0].glow);
		TS_ASSERT(mesh.batches[1].glow);
		TS_ASSERT_EQUALS(mesh.batches[1].materialMode, 3u);
		WRITE_LE_FLOAT32(f.bytes.data() + f.mode - 4, .5f);
		reject(f.bytes);
	}

	void test_subtractive_material_is_reserved_for_overlays() {
		reject(vignette());
		Fixture f;
		WRITE_LE_UINT32(f.bytes.data() + f.mode, 9);
		reject(f.bytes);
	}

	void test_decodes_two_intersecting_ranges_and_preserves_winding_and_materials() {
		WorldMesh mesh;
		Diagnostic error;
		error.code = "previous";
		TS_ASSERT(mesh.parse(Fixture().bytes, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(mesh.filename, "Square.d3dmesh");
		TS_ASSERT_EQUALS(mesh.batches.size(), 2u);
		TS_ASSERT_EQUALS(mesh.vertices.size(), 4u);
		const uint16 indices[] = {0, 1, 2, 1, 3, 2};
		TS_ASSERT_EQUALS(mesh.indices, Common::Array<uint16>(indices, 6));
		if (mesh.batches.size() != 2 || mesh.vertices.size() != 4)
			return;
		TS_ASSERT_EQUALS(mesh.batches[0].material, "Lower");
		TS_ASSERT_EQUALS(mesh.batches[0].textures[0], "Bark.d3dtx");
		TS_ASSERT_EQUALS(mesh.batches[0].materialMode, 0u);
		const Telltale::WorldBatch &b = mesh.batches[1];
		TS_ASSERT_EQUALS(b.minVertex, 1u);
		TS_ASSERT_EQUALS(b.maxVertex, 3u);
		TS_ASSERT_EQUALS(b.startIndex, 3u);
		TS_ASSERT_EQUALS(b.triangleCount, 1u);
		TS_ASSERT_EQUALS(b.materialMode, 3u);
		TS_ASSERT_EQUALS(b.textures[0], "Leaf.d3dtx");
		for (uint i = 0; i < 4; ++i) {
			const Telltale::WorldVertex &v = mesh.vertices[i];
			TS_ASSERT_EQUALS(v.x, (i % 2) * 2.f);
			TS_ASSERT_EQUALS(v.y, (i / 2) * 2.f);
			TS_ASSERT_EQUALS(v.z, 0.f);
			TS_ASSERT_EQUALS(v.u, (float)(i % 2));
			TS_ASSERT_EQUALS(v.v, (float)(i / 2));
			TS_ASSERT_EQUALS(v.nz, 1.f);
			TS_ASSERT_EQUALS(v.alpha, 1.f);
		}
	}

	void test_packed_tangents_accept_four_bit_widths() {
		Fixture f;
		f.bytes[f.tangents + 17] = 4;
		f.bytes[f.tangents + 18] = 3;
		f.bytes.resize(f.tangents + 36);
		Bits bits;
		bits.put(1, 1);
		bits.put(0, 2);
		bits.put(9, 4);
		bits.put(0, 3);
		bits.put(3, 2);
		for (uint i = 0; i < 3; ++i) {
			bits.put(1, 1);
			bits.put(255, 9);
		}
		bits.append(f.bytes);
		WorldMesh mesh;
		Diagnostic error;
		TS_ASSERT(mesh.parse(f.bytes, error));
		f.bytes.pop_back();
		reject(f.bytes);
	}

	void test_packed_normals_choose_between_previous_direction_and_incident_faces() {
		Fixture f;
		// The first vector points along X. Both triangles face Z.
		WRITE_LE_FLOAT32(f.bytes.data() + f.normals + 32, 1.57079633f);
		f.bytes[f.normals + 40] |= 5 << 5;
		WorldMesh mesh;
		Diagnostic error;
		TS_ASSERT(mesh.parse(f.bytes, error));
		if (mesh.vertices.size() != 4)
			return;
		for (uint i = 0; i < 4; ++i) {
			TS_ASSERT_DELTA(mesh.vertices[i].nx, i < 2 ? 1.f : 0.f, .000001f);
			TS_ASSERT_DELTA(mesh.vertices[i].nz, i < 2 ? 0.f : 1.f, .000001f);
		}
	}

	void test_signed_material_parameter_and_dual_uv_flag_combinations() {
		Fixture f(false, true, true);
		WorldMesh mesh;
		Diagnostic error;
		TS_ASSERT(mesh.parse(f.bytes, error));
		TS_ASSERT(mesh.hasUV1 && mesh.hasAlpha);
		WRITE_LE_FLOAT32(f.bytes.data() + f.materialParam, -12);
		TS_ASSERT(mesh.parse(f.bytes, error));
		WRITE_LE_FLOAT32(f.bytes.data() + f.materialParam, -1000);
		reject(f.bytes);
	}

	void test_raw_coordinates_and_tangents_preserve_the_normal_stream() {
		Fixture f;
		f.bytes.resize(f.uv);
		f.stream(3, 8, false);
		for (uint i = 0; i < 4; ++i) {
			f.number(i % 2);
			f.number(i / 2);
		}
		f.stream(2, 12, false);
		for (uint i = 0; i < 4; ++i) {
			f.number(1);
			f.number(0);
			f.number(0);
		}
		WorldMesh mesh;
		Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), mesh.parse(f.bytes, error));
		if (mesh.vertices.size() == 4) {
			TS_ASSERT_EQUALS(mesh.vertices[3].u, 1);
			TS_ASSERT_EQUALS(mesh.vertices[2].v, 1);
			TS_ASSERT_DELTA(mesh.vertices[0].nz, 1, .00001f);
		}
		WRITE_LE_FLOAT32(f.bytes.data() + f.bytes.size() - 4, 1);
		reject(f.bytes);
	}

	void test_dual_uv_with_vertex_alpha_and_a_shared_corner_between_triangles() {
		Fixture f(false, true, true);
		f.bytes[f.mask - 9] = '1';
		WRITE_LE_UINT32(f.bytes.data() + f.mode, 6);
		// The last vertex of one triangle is the first of the next.
		// The shared corner needs only a sign bit in the packed stream.
		ByteBuffer data(f.bytes.data(), f.indices + 14);
		Bits bits;
		bits.put(1, 4);
		bits.put(2, 7);
		bits.put(10, 4); // +1, +1
		bits.put(0, 4);
		bits.put(1, 7);
		bits.put(0, 1);
		bits.put(2, 4);
		bits.put(2, 7);
		bits.put(3, 3); // -1
		bits.put(4, 3); // +2
		bits.append(data);
		data.push_back(ByteBuffer(f.bytes.data() + f.positions, f.bytes.size() - f.positions));
		WorldMesh mesh;
		Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), mesh.parse(data, error));
		if (mesh.indices.size() == 6 && mesh.vertices.size() == 4) {
			TS_ASSERT_EQUALS(mesh.indices[2], mesh.indices[3]);
			TS_ASSERT_EQUALS(mesh.vertices[2].alpha, .5f);
			TS_ASSERT_EQUALS(mesh.vertices[3].u1, .5f);
		}
	}

	void test_resolves_each_source_slot_once_without_mutating_the_shared_material() {
		WorldMesh mesh;
		Diagnostic error;
		TS_ASSERT(mesh.parse(Fixture(false, true).bytes, error));
		if (mesh.batches.size() != 2 || mesh.vertices.size() != 4)
			return;
		TS_ASSERT(mesh.hasUV1);
		TS_ASSERT(!mesh.hasAlpha);
		TS_ASSERT_EQUALS(mesh.vertices[3].u, 1.f);
		TS_ASSERT_EQUALS(mesh.vertices[3].u1, .5f);
		TS_ASSERT_EQUALS(mesh.vertices[3].v1, .5f);
		const Telltale::WorldBatch &b = mesh.batches[1];
		Common::Array<Telltale::PropertyValue::TextureOverride> overrides;
		overrides.push_back({"shade.d3dtx", "Sun.d3dtx"});
		overrides.push_back({"SUN.D3DTX", "Other.d3dtx"});
		overrides.push_back({"ripple.d3dtx", "Foam.d3dtx"});
		TS_ASSERT_EQUALS(b.texture(0, overrides), "Leaf.d3dtx");
		TS_ASSERT(b.texture(2, overrides).empty());
		TS_ASSERT_EQUALS(b.texture(4, overrides), "Sun.d3dtx");
		TS_ASSERT_EQUALS(b.texture(7, overrides), "Foam.d3dtx");
		TS_ASSERT_EQUALS(b.textures[4], "Shade.d3dtx");
		TS_ASSERT(b.texture(8, overrides).empty());
	}

	void test_decodes_alpha_and_per_batch_skinning_with_raw_and_packed_attributes() {
		for (bool raw : {false, true}) {
			WorldMesh mesh;
			Diagnostic error;
			TS_ASSERT(mesh.parse(Fixture(true, false, true, raw).bytes, error));
			TS_ASSERT(mesh.hasAlpha);
			TS_ASSERT(!mesh.hasUV1);
			TS_ASSERT_EQUALS(mesh.palettes.size(), 2u);
			if (mesh.batches.size() != 2 || mesh.vertices.size() != 4 || mesh.palettes.size() != 2)
				return;
			TS_ASSERT_EQUALS(mesh.batches[1].palette, 1u);
			TS_ASSERT_EQUALS(mesh.palettes[0].size(), 3u);
			TS_ASSERT_EQUALS(mesh.palettes[1].size(), 2u);
			if (mesh.palettes[0].size() == 3)
				TS_ASSERT_EQUALS(mesh.palettes[0][2], 103u);
			TS_ASSERT_EQUALS(mesh.vertices[0].joints[2], 2u);
			TS_ASSERT_EQUALS(mesh.vertices[1].joints[1], 1u);
			TS_ASSERT_EQUALS(mesh.vertices[2].alpha, .5f);
			TS_ASSERT_EQUALS(mesh.vertices[3].ny, raw ? .6f : 0.f);
			TS_ASSERT_EQUALS(mesh.vertices[3].nz, raw ? .8f : 1.f);
			for (const auto &v : mesh.vertices) {
				TS_ASSERT_EQUALS(v.weights[0], .625f);
				TS_ASSERT_EQUALS(v.weights[1], .25f);
				TS_ASSERT_EQUALS(v.weights[2], .125f);
			}
		}
	}

	void test_rejects_wrong_range_even_if_all_indices_fit_the_whole_mesh() {
		const Fixture f;
		for (uint offset : {f.ranges[0] + 12, f.ranges[1] + 8, f.ranges[1] + 16, f.ranges[1] + 20}) {
			ByteBuffer bad = f.bytes;
			WRITE_LE_UINT32(bad.data() + offset, offset == f.ranges[0] + 12 ? 3 : 0);
			reject(bad);
		}
	}

	void test_rejects_mismatched_palettes_bad_weights_and_invalid_joint_offsets() {
		const Fixture f(true);
		for (uint offset : {f.palettes, f.ranges[1], f.palettes + 4, f.joints + 16}) {
			ByteBuffer bad = f.bytes;
			WRITE_LE_UINT32(bad.data() + offset, 0xffffffff);
			reject(bad);
		}
		ByteBuffer bad = f.bytes;
		WRITE_LE_UINT64(bad.data() + f.palettes + 16, 101);
		reject(bad);
		bad = f.bytes;
		WRITE_LE_FLOAT32(bad.data() + f.weights + 28, .875f);
		reject(bad);
		for (byte index : {1, 8}) {
			bad = f.bytes;
			bad[f.joints + 20] = index;
			reject(bad);
		}
	}

	void test_merged_scenery_may_retain_a_component_sphere_but_must_match_the_batch_box() {
		Fixture f(false, true);
		const uint sphere = f.batchBox[0] + 24;
		WRITE_LE_FLOAT32(f.bytes.data() + sphere + 12, 1.15f);
		WorldMesh mesh;
		Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), mesh.parse(f.bytes, error));
		auto bad = f.bytes;
		WRITE_LE_FLOAT32(bad.data() + sphere, 4);
		reject(bad);
		WRITE_LE_FLOAT32(f.bytes.data() + f.batchBox[0] + 12, 1.5f);
		reject(f.bytes);
	}

	void test_checks_raw_extrema_packed_polar_angles_and_unaligned_run_scales() {
		Fixture raw(true, false, false, true);
		WRITE_LE_FLOAT32(raw.bytes.data() + raw.positions + 28, 1.99f);
		reject(raw.bytes);
		const Fixture f;
		ByteBuffer bad = f.bytes;
		WRITE_LE_FLOAT32(bad.data() + f.normals + 32, -.5f);
		reject(bad);
		bad = f.bytes;
		// The literal scale starts one bit into the run.
		WRITE_LE_UINT32(bad.data() + f.uv + 40, 0x7fc00000u << 1);
		reject(bad);
	}

	void test_rejects_subnormal_components_and_accepts_signed_zero() {
		const Fixture f(false, false, true, true);
		for (uint offset : {f.alpha + 16, f.normals + 16}) {
			for (uint32 bits : {1u, 0x007fffffu, 0x80000001u, 0x807fffffu}) {
				ByteBuffer bad = f.bytes;
				WRITE_LE_UINT32(bad.data() + offset, bits);
				reject(bad);
			}
			for (uint32 bits : {0u, 0x80000000u, 0x00800000u}) {
				ByteBuffer valid = f.bytes;
				WRITE_LE_UINT32(valid.data() + offset, bits);
				WorldMesh mesh;
				Diagnostic error;
				TS_ASSERT(mesh.parse(valid, error));
			}
		}
	}

	void test_raw_extrema_must_match_even_when_the_difference_is_subnormal() {
		Fixture f(false, false, false, true);
		// Give the flat square a normal Z coordinate one step above the minimum normal.
		for (uint offset : {f.box, f.batchBox[0], f.batchBox[1]}) {
			WRITE_LE_UINT32(f.bytes.data() + offset + 8, 0x00800001u);
			WRITE_LE_UINT32(f.bytes.data() + offset + 20, 0x00800001u);
		}
		for (uint i = 0; i < 4; ++i)
			WRITE_LE_UINT32(f.bytes.data() + f.positions + 24 + 12 * i, 0x00800001u);
		WorldMesh mesh;
		Diagnostic error;
		TS_ASSERT(mesh.parse(f.bytes, error));
		for (uint32 bits : {0x00800000u, 0x00800002u}) {
			WRITE_LE_UINT32(f.bytes.data() + f.positions + 24, bits);
			reject(f.bytes);
		}
	}

	void test_checks_every_length_numeric_field_and_exact_end_of_stream() {
		for (bool raw : {false, true}) {
			Fixture f(true, false, true, raw);
			for (uint offset : f.floats) {
				for (uint32 bits : {0x7fc00000u, 0xff800000u, 0x7f7fffffu}) {
					ByteBuffer bad = f.bytes;
					WRITE_LE_UINT32(bad.data() + offset, bits);
					reject(bad);
				}
			}
			for (uint i = 0; i < f.bytes.size(); ++i)
				reject(ByteBuffer(f.bytes.data(), i));
			f.bytes.push_back(0);
			reject(f.bytes);
		}
	}

	void test_rejects_corrupt_descriptors_materials_streams_and_padding() {
		const Fixture f(true, false, true);
		for (uint offset : {0u, 4u, 16u, f.count, f.mode, f.texture, f.mask, f.indices, f.indices + 4,
		                    f.indices + 12, f.indices + 14, f.positions, f.positions + 8, f.positions + 12,
		                    f.positions + 16, f.positions + 41, f.normals + 4, f.uv + 36, f.alpha + 8}) {
			ByteBuffer bad = f.bytes;
			WRITE_LE_UINT32(bad.data() + offset, 0xffffffff);
			reject(bad);
		}
		for (uint offset : {f.texture + 4, f.mask - 1, f.alpha - 1}) {
			ByteBuffer bad = f.bytes;
			bad[offset] = '/';
			reject(bad);
		}
		ByteBuffer bad = f.bytes;
		bad[f.positions - 1] |= 0x80;
		reject(bad);
		bad = f.bytes;
		WRITE_LE_FLOAT32(bad.data() + f.alpha + 16, 1.1f);
		reject(bad);
		bad = f.bytes;
		WRITE_LE_FLOAT32(bad.data() + f.box, -1);
		reject(bad);
	}

	void testDiffuseTextureUsesTheInternedMeshAndFirstMaterial() {
		using namespace TelltaleFixtures;
		class Store : public Telltale::ResourceStore {
		public:
			using Telltale::ResourceStore::mount;
		};
		const auto mesh = Fixture().bytes;
		const auto props = meshProperty("SQUARE.d3dmesh");
		ByteBuffer table, archive;
		word(table, 0); word(table, 2);
		record(table, "sign.prop", 0, props.size());
		record(table, "square.d3dmesh", props.size(), mesh.size());
		for (uint32 n : {7u, 0u, 2u, 1u, 0u, props.size() + mesh.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
			word(archive, n);
		archive.push_back(table);
		archive.push_back(props);
		archive.push_back(mesh);
		Diagnostic error;
		Store store;
		TS_ASSERT(store.mount("test", open(archive, error), error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		uint32 id;
		const auto result = scheduler.startAuthored(R"lua(
			local handle = Load("sign.prop")["D3D Mesh"]
			assert(MeshGetDiffuseTexture(handle) == "Bark.d3dtx")
			assert(not pcall(MeshGetDiffuseTexture, {__ScriptObject=handle.__ScriptObject}))
			handle.__ScriptObject = "other.d3dmesh"
			assert(MeshGetDiffuseTexture(handle) == "Bark.d3dtx")
			assert(not pcall(MeshGetDiffuseTexture, "square.d3dmesh"))
			assert(not pcall(MeshGetDiffuseTexture, handle, 2))
		)lua", "diffuse", 400, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
	}

	void test_load_checks_filename_and_keeps_last_successful_mesh() {
		class Store : public Telltale::ResourceStore {
			ByteBuffer _archive;
		public:
			~Store() { close(); }
			bool add(const char *name, const ByteBuffer &payload, Diagnostic &error) {
				_archive = TelltaleFixtures::fixture(name, "empty", 0, payload.size());
				_archive.resize(_archive.size() - 3);
				_archive.push_back(payload);
				WRITE_LE_UINT32(_archive.data() + 20, payload.size());
				return mount("Test", TelltaleFixtures::open(_archive, error), error);
			}
		};
		Store store, other, mask, extra;
		WorldMesh mesh;
		Diagnostic error;
		TS_ASSERT(store.add("square.d3dmesh", Fixture().bytes, error));
		TS_ASSERT(mask.add("square.d3dmesh", vignette(), error));
		TS_ASSERT(extra.add("square.d3dmesh", Fixture(false, true, false, false, true).bytes, error));
		TS_ASSERT(!mesh.load(mask, "square.d3dmesh", error));
		TS_ASSERT(!mesh.load(extra, "square.d3dmesh", error, WorldMesh::kVignette));
		TS_ASSERT(!mesh.load(store, "square.d3dmesh", error, WorldMesh::kVignette));
		TS_ASSERT(mesh.load(store, "square.d3dmesh", error, WorldMesh::kDisplay));
		TS_ASSERT(mesh.load(mask, "square.d3dmesh", error, WorldMesh::kDisplay));
		TS_ASSERT_EQUALS(mesh.batches.front().materialMode, 9u);
		TS_ASSERT(mesh.load(mask, "square.d3dmesh", error, WorldMesh::kVignette));
		TS_ASSERT_EQUALS(mesh.batches.size(), 1u);
		if (!mesh.batches.empty())
			TS_ASSERT_EQUALS(mesh.batches.front().materialMode, 9u);
		TS_ASSERT(other.add("other.d3dmesh", Fixture().bytes, error));
		TS_ASSERT(mesh.load(store, "SQUARE.D3DMESH", error));
		for (const char *name : {"../square.d3dmesh", "square.d3dtx", "missing.d3dmesh", ".d3dmesh"}) {
			TS_ASSERT(!mesh.load(store, name, error));
			TS_ASSERT_EQUALS(error.resource, name);
		}
		TS_ASSERT(!mesh.load(other, "other.d3dmesh", error));
		TS_ASSERT_EQUALS(error.resource, "other.d3dmesh");
		TS_ASSERT_EQUALS(mesh.filename, "Square.d3dmesh");
		TS_ASSERT_EQUALS(mesh.vertices.size(), 4u);
	}

private:
	void reject(const ByteBuffer &bytes) {
		WorldMesh mesh;
		mesh.filename = "previous";
		mesh.indices.push_back(11);
		Diagnostic error;
		TS_ASSERT(!mesh.parse(bytes, error));
		TS_ASSERT(!error.code.empty() && !error.detail.empty());
		TS_ASSERT_EQUALS(mesh.filename, "previous");
		TS_ASSERT_EQUALS(mesh.indices.size(), 1u);
	}
};

#endif
