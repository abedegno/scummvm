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
#include "telltale/chores.h"
#include "telltale/legal_fade.h"

class TelltaleLegalFadeTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using LegalFade = Telltale::LegalFade;
	using OverlayFade = Telltale::OverlayFade;

	enum Track { kLegal, kFadeIn, kFadeOut };

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;

	public:
		~Store() { close(); }

		bool add(const ByteBuffer &parent, const ByteBuffer &child, Diagnostic &error,
		         const char *nested = "UI_Overlay_FadeIn.chore") {
			ByteBuffer table;
			TelltaleFixtures::word(table, 0);
			TelltaleFixtures::word(table, 2);
			TelltaleFixtures::record(table, "ui_legal.chore", 0, parent.size());
			TelltaleFixtures::record(table, nested, parent.size(), child.size());
			for (uint32 n : {7u, 0u, 2u, 1u, 0u, parent.size() + child.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				TelltaleFixtures::word(_archive, n);
			_archive.push_back(table);
			_archive.push_back(parent);
			_archive.push_back(child);
			return mount("Authored", TelltaleFixtures::open(_archive, error), error);
		}
	};

	// Build synthetic tracks with independent timing and computed record lengths.
	struct Writer {
		ByteBuffer data;

		void word(uint32 v, uint count = 1) {
			for (uint i = 0; i < count; ++i)
				TelltaleFixtures::word(data, v);
		}

		void hash(uint64 v) {
			word((uint32)v);
			word((uint32)(v >> 32));
		}

		void type(uint64 v, uint32 version) {
			hash(v);
			word(version);
		}

		void scalar(float v) {
			byte buffer[4];
			WRITE_LE_FLOAT32(buffer, v);
			data.push_back(ByteBuffer(buffer, 4));
		}

		void text(const char *s) {
			data.push_back(ByteBuffer((const byte *)s, strlen(s)));
		}

		void name(const char *s) {
			word(strlen(s));
			text(s);
		}

		void header(Track track, float duration) {
			const bool child = track != kLegal;
			text("ERTM");
			word(17);
			type(0x72b05ee52ab65857ULL, 0xe7dd4b2e);
			type(0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7);
			type(0x84283cb979d71641ULL, 0x1d4adba7);
			type(0x004f023463d89fb0ULL, 0x8472f3d3);
			type(0x3ee075753b1f4572ULL, 0x64e7e218);
			type(0x774cfa08ca715d06ULL, 0x05c681be);
			if (!child) {
				type(0x6b070125830ef084ULL, 0x34f09fe2);
				type(0x6c1b0ba38a23328dULL, 0x303ea0ee);
				type(0x88e2a4048b7cac53ULL, 0x09fcf001);
				type(0xe2eb8a63e2065e7eULL, 0x07e47823);
				type(0x2e6fe36f92e0e957ULL, 0xb25d00a7);
			}
			type(0xd713bf2f0eef6fe0ULL, 0x34f09fe2);
			type(0x954b47e44a5ffa6eULL, 0x303ea0ee);
			if (child)
				type(0x88e2a4048b7cac53ULL, 0x09fcf001);
			type(0x5c7125ac81ed2bf7ULL, 0x07e47823);
			if (child) {
				type(0xcd9b448f1003e791ULL, 0x87b9d52b);
				type(0xca874e09192e2598ULL, 0x303ea0ee);
				type(0xc16762f7763d62abULL, 0xbda12e25);
				type(0x0a5030be2c2b62c7ULL, 0xe4710e29);
			}
			type(0xe98036e69062c8f4ULL, 0xb6ddbd8b);
			type(0x0d5642485492311fULL, 0xf87b5377);
			type(0x849bd029b8fb3c04ULL, 0x973dc2c4);
			name(track == kFadeOut ? "ui_overlay_fadeOut.chore" : child ? "ui_overlay_fadeIn.chore" : "ui_legal.chore");
			text("0");
			scalar(duration);
			word(child ? 1 : 2, 2);
			word(1);
			word(0, 2);
			word(8);
			word(0);
			text("01");
			name(child ? "default.scene" : "ui_legal.scene");
			text("0");
			word(0);
			type(0x87148a6c74762518ULL, 1);
		}

		uint record(uint64 id) {
			word(1);
			word(0);
			type(id, 0);
			word(0);
			return data.size();
		}

		void endRecord(uint start) {
			WRITE_LE_UINT32(data.data() + start - 4, data.size() - start);
		}

		void trailer(bool nested) {
			text(nested ? "00101100" : "00111100");
			word(1);
			word(4);
			word(0);
			word(8);
			word(0, 3);
		}

		void target(const char *s, uint index) {
			name(s);
			word(0);
			word(1);
			word(index);
			text("0");
			word(0, 8);
			scalar(1);
			text("10");
			word(0, 4);
		}

		void key(float time, uint kind) {
			scalar(time);
			text("1");
			word(kind);
		}

		uint flags(Track track, float length) {
			const bool child = track != kLegal;
			name(child ? "ui_overlay" : "ui_legal.scene");
			scalar(child ? 2 : 1);
			word(100000);
			word(8);
			word(0, 2);
			const uint start = record(track == kFadeOut ? 0x308ca8b19e654e19ULL :
			                          child ? 0x1fe7cb34cc3db66eULL : 0x6c93dd380e97d4eeULL);
			const uint count = child ? 2 : 1;
			word(count, 2);
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(0x9c3c5c9dcb9e790eULL, 0x05000020);
			text("11");
			word(track == kFadeIn ? 2 : 1);
			key(child ? 0 : 0.25f, 1);
			text("1");
			if (track == kFadeIn) {
				key(length, 1);
				text("0");
			}
			return start;
		}
	};

	enum Variant {
		kNormal, kWrongName, kWrongFrame, kWrongLevel, kWrongTarget, kWrongEnd,
		kUnequalRamps, kWrongCompanion, kRoundedEnd
	};

	static ByteBuffer legal(float duration = 8, float ramp = 2, Variant variant = kNormal) {
		Writer w;
		w.header(kLegal, duration);
		w.name("ui_overlay_fadein.chore");
		w.scalar(1);
		w.word(1);
		w.word(0, 2);
		w.name(variant == kWrongName ? "ui_overlay_badref.chore" : "UI_OVERLAY_FADEIN.CHORE");
		const uint start = w.record(0x7ee81fd774639ebfULL);
		w.word(2);
		w.word(1);
		w.type(0x6b070125830ef084ULL, 2);
		const float end = variant == kRoundedEnd ? duration - 0.000001f :
		                  variant == kWrongEnd ? duration - 0.125f : duration;
		const float times[] = {0, ramp, end - ramp + (variant == kUnequalRamps ? 0.25f : 0), end};
		for (uint j = 0; j < 2; ++j) {
			w.type(j ? 0x9bd341586e7fb5f6ULL : 0x4bd6a30fa6dcd355ULL, (j + 1) << 24);
			w.scalar(0);
			w.scalar(1);
			w.word(4);
			for (uint i = 0; i < 4; ++i) {
				const float inset = variant == kWrongCompanion ? 0 : (i % 2 ? -0.00005f : 0.00005f);
				w.key(times[i] + (j ? inset : 0), 2);
				w.scalar(j || i == 1 || i == 2 || variant == kWrongLevel ? 1 : 0);
			}
		}
		w.word(2);
		w.endRecord(start);
		for (uint i = 0; i < 4; i += 2) {
			w.scalar(times[i]);
			w.scalar(variant == kWrongFrame ? times[i + 1] - 0.25f : times[i + 1]);
			w.text("0");
			w.scalar(1);
		}
		w.trailer(true);
		w.word(1);
		const uint scene = w.flags(kLegal, duration);
		w.word(0);
		w.endRecord(scene);
		w.trailer(false);
		w.target("ui_overlay", 0);
		w.target("ui_legal.scene", variant == kWrongTarget ? 0 : 1);
		return w.data;
	}

	static ByteBuffer overlay(float duration = 2, Variant variant = kNormal, Track track = kFadeIn) {
		Writer w;
		w.header(track, duration);
		const uint start = w.flags(track, duration);
		w.type(0xcd9b448f1003e791ULL, 1);
		w.type(0x7d913146e3037ec4ULL, 0x05000020);
		for (uint i = 0; i < 2; ++i) {
			w.word(0, 3);
			w.scalar(1);
		}
		w.word(2);
		const float startAlpha = track == kFadeOut ? 0 : 1;
		w.key(0, 4);
		w.word(0, 3);
		w.scalar(startAlpha);
		w.key(variant == kWrongEnd ? duration / 2 : duration, 4);
		w.word(0, 3);
		w.scalar(variant == kWrongLevel ? startAlpha : 1 - startAlpha);
		w.word(0);
		w.endRecord(start);
		w.trailer(false);
		w.target(variant == kWrongTarget ? "ui_ovrlayX" : "ui_overlay", 0);
		return w.data;
	}

	void reject(const ByteBuffer &parent, const ByteBuffer &child, bool badChild) {
		Store store;
		Diagnostic error;
		LegalFade fade;
		TS_ASSERT(store.add(parent, child, error));
		TS_ASSERT(!fade.load(store, "ui_legal", error));
		TS_ASSERT(!error.code.empty());
		TS_ASSERT(error.resource.equalsIgnoreCase(badChild ? "ui_overlay_fadein.chore" : "ui_legal.chore"));
		TS_ASSERT_EQUALS(fade.duration(), 0);
		TS_ASSERT_EQUALS(fade.brightness(1), 0);
	}

public:
	void test_overlay_uses_authored_duration_and_holds_the_last_key() {
		OverlayFade fade;
		Diagnostic error;
		Telltale::ChoreDefinition chore;
		TS_ASSERT_EQUALS(fade.duration(), 0);
		TS_ASSERT_EQUALS(fade.brightness(1), 0);
		TS_ASSERT(Telltale::ChoreReader::parse(overlay(2), chore, error));
		TS_ASSERT(fade.parse(chore, error));
		TS_ASSERT_EQUALS(fade.duration(), 2);
		TS_ASSERT_EQUALS(fade.brightness(-1), 0);
		TS_ASSERT_EQUALS(fade.brightness(0), 0);
		TS_ASSERT_EQUALS(fade.brightness(0.5f), 0.15625f);
		TS_ASSERT_EQUALS(fade.brightness(2), 1);
		TS_ASSERT_EQUALS(fade.brightness(20), 1);
		TS_ASSERT(Telltale::ChoreReader::parse(overlay(0.5f, kNormal, kFadeOut), chore, error));
		chore.filename.toUppercase();
		TS_ASSERT(fade.parse(chore, error));
		TS_ASSERT_EQUALS(fade.duration(), 0.5f);
		TS_ASSERT_EQUALS(fade.brightness(-1), 1);
		TS_ASSERT_EQUALS(fade.brightness(0), 1);
		TS_ASSERT_EQUALS(fade.brightness(0.125f), 0.84375f);
		TS_ASSERT_EQUALS(fade.brightness(0.5f), 0);
		TS_ASSERT_EQUALS(fade.brightness(20), 0);
		TS_ASSERT_EQUALS(fade.brightness(0.375f), 0.15625f);
	}

	void test_overlay_rejects_wrong_tracks_and_preserves_previous_fade() {
		OverlayFade fade;
		Diagnostic error;
		Telltale::ChoreDefinition chore = {"ui_overlay_fadeout.chore", overlay(3, kNormal, kFadeOut)};
		TS_ASSERT(fade.parse(chore, error));
		for (Track track : {kFadeIn, kFadeOut}) {
			chore.filename = track == kFadeIn ? "ui_overlay_fadein.chore" : "ui_overlay_fadeout.chore";
			for (Variant variant : {kWrongEnd, kWrongLevel, kWrongTarget}) {
				chore.bytes = overlay(2, variant, track);
				TS_ASSERT(!fade.parse(chore, error));
				TS_ASSERT(!error.code.empty());
				TS_ASSERT_EQUALS(error.resource, chore.filename);
			}
			for (float length : {0.f, -1.f, 86401.f}) {
				chore.bytes = overlay(length, kNormal, track);
				TS_ASSERT(!fade.parse(chore, error));
			}
			chore.bytes = overlay(2, kNormal, track == kFadeIn ? kFadeOut : kFadeIn);
			TS_ASSERT(!fade.parse(chore, error));
			const ByteBuffer bytes = overlay(2, kNormal, track);
			for (uint n = 0; n < bytes.size(); ++n) {
				chore.bytes = ByteBuffer(bytes.data(), n);
				TS_ASSERT(!fade.parse(chore, error));
			}
			chore.bytes = bytes;
			chore.bytes.push_back(0);
			TS_ASSERT(!fade.parse(chore, error));
			for (uint i = 0; i + 4 <= bytes.size(); ++i) {
				chore.bytes = bytes;
				WRITE_LE_UINT32(chore.bytes.data() + i, 0xffffffff);
				TS_ASSERT(!fade.parse(chore, error));
			}
		}
		chore.bytes = overlay();
		chore.filename = Common::String("ui_overlay_fadein.chore\0x", 25);
		TS_ASSERT(!fade.parse(chore, error));
		TS_ASSERT_EQUALS(fade.duration(), 3);
		TS_ASSERT_EQUALS(fade.brightness(0.75f), 0.84375f);
		chore.filename = "ui_overlay_fadein.chore";
		TS_ASSERT(fade.parse(chore, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(error.resource.empty());
		TS_ASSERT_EQUALS(fade.brightness(0.5f), 0.15625f);
	}

	void test_uses_authored_intervals_and_smoothstep_when_rewinding() {
		Store store;
		Diagnostic error;
		LegalFade fade;
		TS_ASSERT(store.add(legal(), overlay(), error));
		TS_ASSERT(fade.load(store, "UI_Legal", error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(error.resource.empty());
		TS_ASSERT_EQUALS(fade.duration(), 8);
		TS_ASSERT_EQUALS(fade.brightness(-1), 0);
		TS_ASSERT_EQUALS(fade.brightness(0), 0);
		TS_ASSERT_EQUALS(fade.brightness(0.5f), 0.15625f);
		TS_ASSERT_EQUALS(fade.brightness(2), 1);
		TS_ASSERT_EQUALS(fade.brightness(4), 1);
		TS_ASSERT_EQUALS(fade.brightness(6), 1);
		TS_ASSERT_EQUALS(fade.brightness(6.5f), 0.84375f);
		TS_ASSERT_EQUALS(fade.brightness(7), 0.5f);
		TS_ASSERT_EQUALS(fade.brightness(8), 0);
		TS_ASSERT_EQUALS(fade.brightness(9), 0);
		TS_ASSERT_EQUALS(fade.brightness(0.5f), 0.15625f);
		for (uint bits : {0x7fc00000u, 0x7f800000u, 0xff800000u}) {
			byte bytes[4];
			WRITE_LE_UINT32(bytes, bits);
			TS_ASSERT_EQUALS(fade.brightness(READ_LE_FLOAT32(bytes)), 0);
		}
	}

	void test_requires_legal_and_its_child_and_preserves_last_success() {
		Store store, missing;
		Diagnostic error;
		LegalFade fade;
		// Permit small serialization differences between the duration and final key.
		TS_ASSERT(store.add(legal(5, 0.5f, kRoundedEnd), overlay(0.5f), error));
		TS_ASSERT(missing.add(legal(), overlay(), error, "different.chore"));
		TS_ASSERT(fade.load(store, "ui_legal", error));
		TS_ASSERT_EQUALS(fade.brightness(0.125f), 0.15625f);
		TS_ASSERT_EQUALS(fade.brightness(4.875f), 0.15625f);
		for (const char *name : {"", "another", "ui_legal.chore", "../ui_legal"})
			TS_ASSERT(!fade.load(store, name, error));
		TS_ASSERT(!fade.load(store, Common::String("ui_legal\0x", 10), error));
		TS_ASSERT(!fade.load(missing, "ui_legal", error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT_EQUALS(fade.duration(), 5);
		TS_ASSERT_EQUALS(fade.brightness(4.875f), 0.15625f);
	}

	void test_rejects_invalid_timing_tracks_references_and_targets() {
		for (auto variant : {kWrongName, kWrongFrame, kWrongLevel, kWrongTarget, kWrongEnd, kUnequalRamps, kWrongCompanion})
			reject(legal(8, 2, variant), overlay(), false);
		for (auto variant : {kWrongEnd, kWrongLevel, kWrongTarget})
			reject(legal(), overlay(2, variant), true);
		reject(legal(3, 2), overlay(), false);
		reject(legal(8, 0), overlay(0), false);
		reject(legal(), overlay(1), true);
	}

	void test_rejects_truncation_extra_data_and_corrupt_fields() {
		const ByteBuffer parent = legal(), child = overlay();
		for (bool nested : {false, true}) {
			const ByteBuffer &good = nested ? child : parent;
			for (uint n = 0; n < good.size(); ++n) {
				ByteBuffer truncated(good.data(), n);
				reject(nested ? parent : truncated, nested ? truncated : child, nested);
			}
			ByteBuffer bad = good;
			bad.push_back(0);
			reject(nested ? parent : bad, nested ? bad : child, nested);
			for (uint i = 0; i + 4 <= good.size(); ++i) {
				bad = good;
				WRITE_LE_UINT32(bad.data() + i, 0xffffffff);
				reject(nested ? parent : bad, nested ? bad : child, nested);
			}
		}
	}
};
