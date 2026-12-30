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
#include "telltale/menu_idle.h"

class TelltaleMenuIdleTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using ChoreDefinition = Telltale::ChoreDefinition;
	using Diagnostic = Telltale::Diagnostic;
	using MenuIdle = Telltale::MenuIdle;
	using MenuIdleSample = Telltale::MenuIdleSample;

	enum Kind { kFlame, kGlow, kLight, kSpark1, kSpark2 };

	struct Fixture {
		ChoreDefinition chore;
		uint length, firstResource, span, channel, samples, controls, target, positions, rotations;
		Kind kind;

		void word(uint32 value, uint count = 1) {
			for (uint i = 0; i < count; ++i)
				TelltaleFixtures::word(chore.bytes, value);
		}

		void number(float f) {
			byte p[4];
			WRITE_LE_FLOAT32(p, f);
			chore.bytes.push_back(ByteBuffer(p, 4));
		}

		void type(uint64 id, uint32 count) {
			word((uint32)id);
			word(id >> 32);
			word(count);
		}

		void tags(const char *s) { chore.bytes.push_back(ByteBuffer((const byte *)s, strlen(s))); }

		void name(const char *s) {
			word(strlen(s));
			tags(s);
		}

		void descriptors() {
			tags("ERTM");
			word(kind == kFlame ? 17 : kind >= kSpark1 ? 19 : 13);
			type(0x72b05ee52ab65857ULL, 0xe7dd4b2e);
			type(0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7);
			type(0x84283cb979d71641ULL, 0x1d4adba7);
			type(0x004f023463d89fb0ULL, 0x8472f3d3);
			type(0x3ee075753b1f4572ULL, 0x64e7e218);
			type(0x774cfa08ca715d06ULL, 0x05c681be);
			if (kind == kFlame) {
				type(0xd713bf2f0eef6fe0ULL, 0x34f09fe2);
				type(0x954b47e44a5ffa6eULL, 0x303ea0ee);
				type(0x88e2a4048b7cac53ULL, 0x09fcf001);
			}
			type(0x6b070125830ef084ULL, 0x34f09fe2);
			type(0x6c1b0ba38a23328dULL, 0x303ea0ee);
			if (kind != kFlame)
				type(0x88e2a4048b7cac53ULL, 0x09fcf001);
			type(0xe2eb8a63e2065e7eULL, 0x07e47823);
			if (kind == kFlame) {
				type(0x72d57a55d36d2c57ULL, 0x522ca8df);
				type(0xe0fdb8250ad3923dULL, 0x303ea0ee);
			}
			if (kind >= kSpark1) {
				type(0x1019453eb19c1abdULL, 0x54b491b4);
				type(0x918069bee7bda403ULL, 0x303ea0ee);
				type(0x9c5798c4acdcdefeULL, 0xe249caa5);
				type(0xf6f394af6e4003adULL, 0x6765f631);
				type(0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee);
				type(0x6e9b3398f0b327afULL, 0x57e3ea67);
			}
			type(0xe98036e69062c8f4ULL, 0xb6ddbd8b);
			type(0x0d5642485492311fULL, 0xf87b5377);
			type(0x849bd029b8fb3c04ULL, 0x973dc2c4);
		}

		void key(float time, uint mode) {
			number(time);
			tags("1");
			word(mode);
		}

		void texture() {
			word(7);
			word(3);
			const uint64 image = 0xc6f21f4fefdd1000ULL;
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(image, 0x17000000);
			tags("11");
			word(0);
			type(0x6b070125830ef084ULL, 5);
			channel = chore.bytes.size();
			type(image, 0x11000000);
			number(0);
			number(1);
			word(5);
			samples = chore.bytes.size();
			uint i = 0;
			for (float t : {0.f, .03125f, .09375f, .1875f, .25f}) {
				key(t, i == 4 ? 2 : 1);
				number(i++ * .25f);
			}
			controls = chore.bytes.size();
			for (uint m = 0x12; m <= 0x15; ++m) {
				type(image, m << 24);
				number(m == 0x12 ? -1 : m == 0x15 ? -180 : 0);
				number(m == 0x12 ? 1 : m == 0x15 ? 180 : 2);
				word(0);
			}
			type(0x72d57a55d36d2c57ULL, 1);
			type(image, 0x16000000);
			word(0, 3);
		}

		void alpha() {
			word(1, 2);
			type(0x6b070125830ef084ULL, 1);
			channel = chore.bytes.size();
			type(0xf8407c48dbd6b349ULL, 0x05000020);
			number(0);
			number(1);
			const uint count = kind == kGlow ? 6 : kind == kLight ? 22 : kind == kSpark1 ? 5 : 3;
			word(count);
			samples = chore.bytes.size();
			for (uint i = 0; i < count; ++i) {
				if (kind < kSpark1) {
					key(kind == kLight ? 2.f * i / (count - 1) : i * .125f, 2);
					number(i % 2 ? .75f : .25f);
				} else {
					const uint mode = kind == kSpark1 ? (i == 0 ? 2 : i == 4 ? 4 : 3) : (i == 1 ? 4 : 2);
					key((i + 1) * .125f, mode);
					number(i == 0 || i + 1 == count ? 0.f : .5f);
				}
			}
		}

		void blocking() {
			word(3, 2);
			type(0x6b070125830ef084ULL, 1);
			type(0x9bd341586e7fb5f6ULL, 0x02000000);
			number(0);
			number(1);
			word(1);
			key(-1, 1);
			number(1);
			for (bool vector : {false, true}) {
				type(vector ? 0xf6f394af6e4003adULL : 0x1019453eb19c1abdULL, 1);
				type(0xe469742866da9111ULL, 0x04000100);
				const uint dims = vector ? 3 : 4;
				for (uint j = 0; j < 2 * dims; ++j)
					number(j % dims == 3 ? 1 : 0);
				word(4);
				(vector ? positions : rotations) = chore.bytes.size();
				for (uint i = 0; i < 4; ++i) {
					key(i * .25f, kind == kSpark2 && i == 3 ? 2 : 3);
					number(vector ? .125f * i : 0);
					number(vector ? .25f * i : 0);
					number(0);
					if (!vector)
						number(1);
				}
			}
		}

		explicit Fixture(Kind k) : kind(k) {
			const char *const members[] = {"fx_candleflamenowick_idle.chore", "ui_menu_content_idle_candleglow.chore",
			                               "ui_menu_content_idlecandlelight.chore", "ui_menu_candlespark_idle1.chore",
			                               "ui_menu_candlespark_idle2.chore"};
			const float durations[] = {.25f, 1.f, 2.f, 4.5f, 2.f};
			const char *targetName = kind == kLight ? "ui_menu_content_backgroundHilight" : "default";
			const char *image = "fx_candleflamenowick.d3dtx";
			const uint resources = kind >= kSpark1 ? 2 : 1;
			chore.filename = members[k];
			descriptors();
			name(members[k]);
			tags("0");
			length = chore.bytes.size();
			number(durations[k]);
			word(resources);
			word(1, 2);
			word(0, 2);
			word(8);
			word(0);
			tags("01");
			name(kind == kFlame ? "temp_preview.scene" : "ui_menu_base.scene");
			tags("0");
			word(0);
			word(0x74762518);
			word(0x87148a6c);
			firstResource = chore.bytes.size();
			for (uint i = 0; i < resources; ++i) {
				const bool pose = kind >= kSpark1 && i == (kind == kSpark1 ? 0u : 1u);
				word(1);
				name(kind == kFlame ? image : pose ? "default blocking" : targetName);
				number(kind == kFlame ? -1 : 2);
				word(kind == kFlame ? 1 : 100000);
				word(kind == kFlame ? 0 : pose ? 16 : 8);
				word(0);
				name(kind == kFlame ? image : "");
				word(1);
				word(0);
				type(i + 10, 0);
				span = chore.bytes.size();
				word(0);
				if (kind == kFlame)
					texture();
				else if (pose)
					blocking();
				else
					alpha();
				word(0);
				WRITE_LE_UINT32(chore.bytes.data() + span, chore.bytes.size() - span - 4);
				tags(kind == kFlame ? "00101100" : pose ? "00110100" : "00111100");
				word(1);
				word(4);
				word(0);
				word(8);
				word(0, 3);
			}
			target = chore.bytes.size();
			name(targetName);
			word(0);
			word(resources);
			for (uint i = 0; i < resources; ++i)
				word(i);
			tags("0");
			word(0, 8);
			number(1);
			tags("10");
			word(0, 4);
		}
	};

	void reject(const ChoreDefinition &chore) {
		MenuIdle idle;
		Diagnostic error;
		TS_ASSERT(idle.parse(Fixture(kFlame).chore, error));
		TS_ASSERT(!idle.parse(chore, error));
		TS_ASSERT(!error.code.empty() && !error.detail.empty());
		TS_ASSERT_EQUALS(idle.duration(), .25f);
		MenuIdleSample v;
		TS_ASSERT(idle.sample(.1f, v));
		TS_ASSERT_EQUALS(v.offsetU, .5f);
	}

public:
	void test_texture_offsets_step_at_serialized_keys_and_wrap_before_the_terminal_offset() {
		MenuIdle idle;
		Diagnostic error;
		MenuIdleSample v;
		v.alpha = .7f;
		TS_ASSERT(!idle.sample(0, v));
		TS_ASSERT_EQUALS(v.alpha, .7f);
		ChoreDefinition chore = Fixture(kFlame).chore;
		chore.filename.toUppercase();
		error.code = "stale";
		TS_ASSERT(idle.parse(chore, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(idle.duration(), .25f);
		for (float t : {2.f, .25f, 0.f}) {
			TS_ASSERT(idle.sample(t, v));
			TS_ASSERT_EQUALS(v.offsetU, 0.f);
			TS_ASSERT_EQUALS(v.alpha, 1.f);
			TS_ASSERT(!v.transform);
			TS_ASSERT(idle.sample(t + .03f, v));
			TS_ASSERT_EQUALS(v.offsetU, 0.f);
			TS_ASSERT(idle.sample(t + .03125f, v));
			TS_ASSERT_EQUALS(v.offsetU, .25f);
			TS_ASSERT(idle.sample(t + .09375f, v));
			TS_ASSERT_EQUALS(v.offsetU, .5f);
			TS_ASSERT(idle.sample(t + .249f, v));
			TS_ASSERT_EQUALS(v.offsetU, .75f);
		}
	}

	void test_glow_and_named_light_use_independent_linear_alpha_tracks() {
		MenuIdle idle;
		Diagnostic error;
		MenuIdleSample v;
		TS_ASSERT(idle.parse(Fixture(kGlow).chore, error));
		TS_ASSERT_EQUALS(idle.duration(), 1.f);
		TS_ASSERT(idle.sample(1.0625f, v));
		TS_ASSERT_EQUALS(v.alpha, .5f);
		TS_ASSERT(idle.sample(.99f, v));
		TS_ASSERT_EQUALS(v.alpha, .75f);
		TS_ASSERT(idle.parse(Fixture(kLight).chore, error));
		TS_ASSERT_EQUALS(idle.duration(), 2.f);
		TS_ASSERT(idle.sample(1.f, v));
		TS_ASSERT_DELTA(v.alpha, .5f, .00001f);
		TS_ASSERT(idle.sample(2.f, v));
		TS_ASSERT_EQUALS(v.alpha, .25f);
		TS_ASSERT_EQUALS(v.offsetU, 0.f);
		TS_ASSERT(!v.transform);
	}

	void test_spark_resource_order_and_smooth_endpoint_keys() {
		MenuIdle idle;
		Diagnostic error;
		MenuIdleSample v;
		for (Kind kind : {kSpark1, kSpark2}) {
			TS_ASSERT(idle.parse(Fixture(kind).chore, error));
			TS_ASSERT_EQUALS(idle.duration(), kind == kSpark1 ? 4.5f : 2.f);
			for (float t : {.125f, .375f, .625f}) {
				TS_ASSERT(idle.sample(t, v));
				TS_ASSERT(v.transform);
				TS_ASSERT_EQUALS(v.position.x, .5f * t);
				TS_ASSERT_EQUALS(v.position.y, t);
				TS_ASSERT_EQUALS(v.position.z, 0.f);
				TS_ASSERT_EQUALS(v.rotation.w, 1.f);
			}
			TS_ASSERT(idle.sample(.25f, v));
			TS_ASSERT_EQUALS(v.alpha, .5f);
			TS_ASSERT(idle.sample(.1875f, v));
			TS_ASSERT_DELTA(v.alpha, kind == kSpark1 ? .28125f : .3125f, .00001f);
			TS_ASSERT(idle.sample(1.5f, v));
			TS_ASSERT_EQUALS(v.alpha, 0.f);
			TS_ASSERT_EQUALS(v.position.y, .75f);
		}
		TS_ASSERT(idle.parse(Fixture(kFlame).chore, error));
		TS_ASSERT(idle.sample(0, v));
		TS_ASSERT(!v.transform);
	}

	void test_interpolates_normal_key_times_separated_by_a_subnormal_interval() {
		// All three times are normal floats, even on flush-to-zero builds.
		auto setTimes = [](byte *first, uint stride) {
			WRITE_LE_UINT32(first, 0x00800000u);
			WRITE_LE_UINT32(first + stride, 0x00800004u);
		};
		byte bytes[4];
		WRITE_LE_UINT32(bytes, 0x00800002u);
		const float midpoint = READ_LE_FLOAT32(bytes);
		MenuIdle idle;
		Diagnostic error;
		MenuIdleSample v;
		Fixture glow(kGlow);
		setTimes(glow.chore.bytes.data() + glow.samples + 13, 13);
		TS_ASSERT(idle.parse(glow.chore, error));
		TS_ASSERT(idle.sample(midpoint, v));
		TS_ASSERT_EQUALS(v.alpha, .5f);

		Fixture spark(kSpark1);
		setTimes(spark.chore.bytes.data() + spark.rotations, 25);
		setTimes(spark.chore.bytes.data() + spark.positions, 21);
		TS_ASSERT(idle.parse(spark.chore, error));
		TS_ASSERT(idle.sample(midpoint, v));
		TS_ASSERT(v.transform);
		TS_ASSERT_EQUALS(v.position.x, .0625f);
		TS_ASSERT_EQUALS(v.position.y, .125f);
	}

	void test_corrupt_sections_never_replace_a_valid_idle() {
		for (Kind kind : {kFlame, kGlow, kLight, kSpark1, kSpark2}) {
			const Fixture f(kind);
			for (uint at : {0u, 4u, 16u, f.length, f.firstResource, f.span, f.channel, f.channel + 8, f.channel + 20,
			                f.samples, f.samples + 5, f.samples + 9, f.target, f.target + 4, f.chore.bytes.size() - 4}) {
				ChoreDefinition invalid = f.chore;
				WRITE_LE_UINT32(invalid.bytes.data() + at, 0xffffffff);
				reject(invalid);
			}
			ChoreDefinition invalid = f.chore;
			invalid.filename = "different.chore";
			reject(invalid);
			invalid = f.chore;
			invalid.bytes.push_back(0);
			reject(invalid);
			invalid = f.chore;
			invalid.bytes.resize(invalid.bytes.size() - 1);
			reject(invalid);
			invalid = f.chore;
			WRITE_LE_FLOAT32(invalid.bytes.data() + f.samples + 13, 0);
			reject(invalid);
			invalid = f.chore;
			WRITE_LE_FLOAT32(invalid.bytes.data() + f.samples + 9, 1.25f);
			reject(invalid);
		}
		Fixture fire(kFlame);
		WRITE_LE_FLOAT32(fire.chore.bytes.data() + fire.controls + 12, 0);
		reject(fire.chore);
		Fixture spark(kSpark2);
		WRITE_LE_FLOAT32(spark.chore.bytes.data() + spark.positions + 21, .125f);
		reject(spark.chore);
		Fixture rotation(kSpark1);
		WRITE_LE_FLOAT32(rotation.chore.bytes.data() + rotation.rotations + 21, .75f);
		reject(rotation.chore);
	}

	void test_rejects_nonfinite_key_values_and_wrong_chore_metadata() {
		for (Kind kind : {kFlame, kGlow, kLight, kSpark1, kSpark2}) {
			const Fixture f(kind);
			for (uint offset : {f.length, f.samples, f.samples + 9}) {
				for (uint32 bits : {0x7f800000u, 0xff800000u, 0x7fc00000u, 0xff800001u}) {
					ChoreDefinition bad = f.chore;
					WRITE_LE_UINT32(bad.bytes.data() + offset, bits);
					reject(bad);
				}
			}
			ChoreDefinition bad = f.chore;
			WRITE_LE_FLOAT32(bad.bytes.data() + f.length, 7.f);
			reject(bad);
			bad = f.chore;
			bad.bytes[f.target + 4] = 0;
			reject(bad);
			bad = f.chore;
			WRITE_LE_UINT32(bad.bytes.data() + f.span, READ_LE_UINT32(bad.bytes.data() + f.span) + 1);
			reject(bad);
		}
		Fixture f(kFlame);
		WRITE_LE_FLOAT32(f.chore.bytes.data() + f.samples + 13 + 9, .125f);
		reject(f.chore);
	}

	void test_relocating_an_idle_preserves_the_destination_and_allows_reloading() {
		MenuIdle idle;
		Diagnostic error;
		MenuIdleSample v;
		TS_ASSERT(idle.parse(Fixture(kGlow).chore, error));
		MenuIdle moved = Common::move(idle);
		TS_ASSERT(moved.sample(.125f, v));
		TS_ASSERT_EQUALS(v.alpha, .75f);
		TS_ASSERT_EQUALS(idle.duration(), 0.f);
		TS_ASSERT(!idle.sample(0, v));
		TS_ASSERT_EQUALS(v.alpha, .75f);
		TS_ASSERT(idle.parse(Fixture(kLight).chore, error));
		TS_ASSERT_EQUALS(idle.duration(), 2.f);
	}

	void test_invalid_elapsed_time_preserves_sample() {
		MenuIdle idle;
		Diagnostic error;
		TS_ASSERT(idle.parse(Fixture(kGlow).chore, error));
		MenuIdleSample v;
		v.alpha = .6875f;
		for (uint32 bits : {0xbf800000u, 0x80000001u, 0x7fc00000u, 0x7f800000u, 0xff800000u}) {
			byte bytes[4];
			WRITE_LE_UINT32(bytes, bits);
			TS_ASSERT(!idle.sample(READ_LE_FLOAT32(bytes), v));
			TS_ASSERT_EQUALS(v.alpha, .6875f);
		}
	}
};
