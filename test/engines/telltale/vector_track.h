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
#include "telltale/vector_track.h"

class TelltaleVectorTrackTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using ChoreDefinition = Telltale::ChoreDefinition;
	using Diagnostic = Telltale::Diagnostic;
	using Vector = Telltale::SceneInlineVector;
	using VectorTrack = Telltale::VectorTrack;

	struct Writer {
		ByteBuffer data;
		uint offset = 0;

		void put(uint value, uint bits) {
			for (uint i = 0; i < bits; ++i, ++offset) {
				if (!(offset % 8))
					data.push_back(0);
				data.back() |= ((value >> i) & 1) << (offset % 8);
			}
		}
	};

	enum Fault {
		kNone, kNoKeys, kExcessKeys, kBadRange, kBadWidth, kInvalidTangent, kZeroRun,
		kLongRun, kTimeCount, kTimeRange, kTimeOrder, kPlanar
	};

	static ByteBuffer packed(Fault fault = kNone, uint mode = 3, bool second = true, uint scaleBits = 0) {
		Writer v, t;
		v.put(fault == kNoKeys ? 0 : fault == kExcessKeys ? 1023 : 2, 10);
		v.put(fault == kBadWidth ? 7 : 3, 3);
		v.put(3, 3);
		v.put(fault == kPlanar ? 0 : 1, 3);
		v.put(scaleBits, 4);
		v.put(fault == kBadRange ? 15 : 5, 4);
		v.put(1, 3);
		v.put(fault == kInvalidTangent ? 0 : mode - 1, 2);
		v.put(0, 1);
		// Two differences with five bits for X and Y, one for Z.
		v.put(second, 1);
		v.put(5, 3);
		v.put(5, 3);
		if (fault != kPlanar)
			v.put(1, 1);
		v.put(fault == kZeroRun ? 0 : fault == kLongRun ? 3 : 2, 2);
		if (scaleBits)
			v.put((1u << scaleBits) - 1, scaleBits);
		v.put(31, 5);
		v.put(31, 5);
		if (fault != kPlanar)
			v.put(1, 1);
		v.put(2, 5);
		v.put(3, 5);
		if (fault != kPlanar)
			v.put(0, 1);
		t.put(3, 3);
		t.put(1, 3);
		t.put(0, 4);
		t.put(fault == kTimeRange ? 7 : 0, 3);
		t.put(1, 1);
		t.put(4, 3);
		t.put(fault == kTimeCount ? 3 : 2, 2);
		t.put(8, 4);
		t.put(fault == kTimeOrder ? 0 : 11, 4);
		return streams(v, t);
	}

	static ByteBuffer streams(const Writer &v, const Writer &t) {
		ByteBuffer result;
		result.push_back(v.data.size());
		result.push_back(v.data);
		result.push_back(t.data.size());
		result.push_back(t.data);
		return result;
	}

	static ByteBuffer cinematic(bool split, uint32 range = 0x40000000, uint repeat = 1,
	                            uint32 stepRange = 0x3f800000, uint stepValue = 63, uint32 thirdRange = 0,
	                            int thirdDelta = -1, bool perRun = true) {
		Writer v, t;
		const uint count = thirdRange ? 3 : 2;
		v.put(count, 10);
		for (uint axis = 0; axis < 3; ++axis)
			v.put(3, 3);
		v.put(0, 4);
		v.put(5, 4);
		v.put(0, 3);
		v.put(perRun ? 0 : 1, 2);
		v.put(perRun, 1);
		for (uint i = 0; i < count; ++i) {
			v.put(0, 1);
			for (uint axis = 0; axis < 3; ++axis)
				v.put(1, 3);
			v.put(1, 1);
			if (perRun)
				v.put(i ? 1 : 0, 2);
			v.put(7, 3);
		}
		// A second difference sets the initial timestamp to the explicit range.
		t.put(split ? 3 : 4, 3);
		t.put(1, 3);
		t.put(0, 4);
		t.put(7, 3);
		t.put(1, 1);
		t.put(split ? 1 : 9, split ? 3 : 4);
		t.put(split ? 1 : 2, 2);
		t.put(range, 32);
		if (split) {
			t.put(1, 1);
			for (uint i = 1; i < count; ++i) {
				const bool secondDifference = i == 2 && thirdDelta >= 0;
				t.put(secondDifference, 1);
				t.put(6, 3);
				t.put(repeat, 2);
				t.put(i == 1 ? stepRange : thirdRange, 32);
				t.put(secondDifference ? (uint)thirdDelta : stepValue, 6);
			}
		} else {
			t.put(511, 9);
			t.put(0, 9);
		}
		return streams(v, t);
	}

	struct ChoreWriter {
		ByteBuffer bytes;

		void word(uint32 n, uint count = 1) {
			for (uint i = 0; i < count; ++i)
				TelltaleFixtures::word(bytes, n);
		}

		void hash(uint64 id) {
			word((uint32)id);
			word(id >> 32);
		}

		void text(const char *value, bool labeled = false) {
			if (labeled)
				word(strlen(value));
			bytes.push_back(ByteBuffer((const byte *)value, strlen(value)));
		}
	};

	static ChoreDefinition button(const char *name, uint32 lengthBits = 0x3dcccccd) {
		ChoreWriter w;
		static const struct { uint64 type; uint32 version; } descriptors[] = {
			{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
			{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
			{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
			{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
			{0x849bd029b8fb3c04ULL, 0x973dc2c4}
		};
		w.text("ERTM");
		w.word(ARRAYSIZE(descriptors));
		for (const auto &item : descriptors) {
			w.hash(item.type);
			w.word(item.version);
		}
		w.text(name, true);
		w.text("0");
		w.word(lengthBits);
		w.word(1, 3);
		w.word(0, 2);
		w.word(8);
		w.word(0);
		w.text("01");
		w.text("adv_flotsamTownDock.scene", true);
		w.text("0");
		w.word(0);
		w.hash(0x87148a6c74762518ULL);
		w.word(1);
		w.text("default", true);
		w.word(0x40000000);
		w.word(100000);
		w.word(8);
		w.word(0, 2);
		w.word(1);
		w.word(0);
		w.hash(1234);
		w.word(0);
		const ByteBuffer payload = packed();
		w.word(36 + payload.size());
		w.word(1, 2);
		w.hash(0xf8e76ec13e469046ULL);
		w.word(1);
		w.hash(0x9808c3612c17497cULL);
		w.word(0x05000020);
		w.bytes.push_back(payload);
		w.word(0);
		w.text("00111100");
		w.word(1);
		w.word(4);
		w.word(0);
		w.word(8);
		w.word(0, 3);
		w.text("default", true);
		w.word(0);
		w.word(1);
		w.word(0);
		w.text("0");
		w.word(0, 8);
		w.word(0x3f800000);
		w.text("10");
		w.word(0, 4);
		return ChoreDefinition{name, w.bytes};
	}

public:
	void testSecondDifferencesAndRepeatedEndTangents() {
		VectorTrack track;
		Diagnostic error;
		Vector v;
		const ByteBuffer bytes = packed();
		TS_ASSERT(!track.sample(0, v));
		TS_ASSERT(track.parse(bytes.data(), bytes.size(), false, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_DELTA(track.duration(), 0.09333333f, 0.000001f);
		TS_ASSERT(track.sample(0, v));
		TS_ASSERT_EQUALS(v.x, 1);
		TS_ASSERT_EQUALS(v.y, 1);
		TS_ASSERT_EQUALS(v.z, 1);
		TS_ASSERT(track.sample(0.028333333f, v));
		TS_ASSERT_DELTA(v.x, 1.02620968f, 0.000001f);
		TS_ASSERT_DELTA(v.y, 1.03931452f, 0.000001f);
		TS_ASSERT_EQUALS(v.z, 1);
		TS_ASSERT(track.sample(1, v));
		TS_ASSERT_DELTA(v.x, 1.12903226f, 0.000001f);
		TS_ASSERT_DELTA(v.y, 1.19354838f, 0.000001f);
		TS_ASSERT_EQUALS(v.z, 1);
	}

	void testPerRunTangentsAndOmittedAxes() {
		Writer v, t;
		v.put(3, 10);
		for (uint axis = 0; axis < 3; ++axis)
			v.put(1, 3);
		v.put(2, 4);
		v.put(8, 4);
		v.put(1, 3);
		v.put(3, 2);
		v.put(1, 1);
		// The middle run holds the previous value with all three widths zero.
		v.put(0, 1);
		v.put(7, 3);
		v.put(1, 2);
		v.put(3, 2);
		v.put(3, 2);
		v.put(5, 3);
		v.put(0, 1);
		v.put(0, 3);
		v.put(1, 2);
		v.put(2, 2);
		v.put(1, 1);
		v.put(1, 3);
		v.put(1, 2);
		v.put(1, 2);
		v.put(3, 2);
		v.put(0, 1);
		t.put(3, 3);
		t.put(1, 3);
		t.put(2, 4);
		t.put(0, 3);
		t.put(1, 1);
		t.put(4, 3);
		t.put(3, 2);
		t.put(1, 2);
		t.put(6, 4);
		t.put(9, 4);
		t.put(9, 4);

		const ByteBuffer bytes = streams(v, t);
		VectorTrack track;
		Diagnostic error;
		Vector result;
		TS_ASSERT(track.parse(bytes.data(), bytes.size(), false, error));
		TS_ASSERT_DELTA(track.duration(), 0.06666667f, 0.000001f);
		TS_ASSERT(track.sample(0.01f, result));
		TS_ASSERT_DELTA(result.x, 2.55208333f, 0.000001f);
		TS_ASSERT(track.sample(0.04666667f, result));
		TS_ASSERT_DELTA(result.x, 2.03125f, 0.000001f);
		TS_ASSERT_EQUALS(result.y, -2.5f);
		TS_ASSERT_EQUALS(result.z, 2.5f);
		TS_ASSERT(track.sample(-2, result));
		TS_ASSERT_EQUALS(result.x, 2.5f);
	}

	void testLinearAndFlatTangentsWithFirstDifferences() {
		VectorTrack track;
		Diagnostic error;
		Vector v;
		for (uint mode : {2U, 4U}) {
			const ByteBuffer bytes = packed(kNone, mode, false);
			TS_ASSERT(track.parse(bytes.data(), bytes.size(), false, error));
			TS_ASSERT(track.sample(0.028333333f, v));
			TS_ASSERT_DELTA(v.z, mode == 2 ? 0.75f : 0.84375f, 0.000001f);
			TS_ASSERT(track.sample(1, v));
			TS_ASSERT_DELTA(v.x, 0.12903226f, 0.000001f);
			TS_ASSERT_DELTA(v.y, 0.19354838f, 0.000001f);
			TS_ASSERT_EQUALS(v.z, 0);
		}
	}

	void testSingleValueAndNonfiniteSample() {
		Diagnostic error;
		VectorTrack track;
		Vector v;
		byte data[4];
		for (uint range = 0; range < 3; ++range) {
			WRITE_LE_UINT32(data, (range << 30) | (1023 << 20) | (341 << 10));
			TS_ASSERT(track.parse(data, 4, true, error));
			TS_ASSERT_EQUALS(track.duration(), 0);
			TS_ASSERT(track.sample(-1, v));
			const float maximum = 1 + range * 0.5f;
			TS_ASSERT_EQUALS(v.x, -maximum);
			TS_ASSERT_DELTA(v.y, -maximum / 3, 0.000001f);
			TS_ASSERT_EQUALS(v.z, maximum);
		}
		WRITE_LE_UINT32(data, 0xc0000000);
		TS_ASSERT(!track.parse(data, 4, true, error));
		TS_ASSERT(!track.parse(data, 3, true, error));
		TS_ASSERT(!track.parse(data, 5, true, error));
		WRITE_LE_UINT32(data, 0x7f800000);
		v.x = 16;
		TS_ASSERT(!track.sample(READ_LE_FLOAT32(data), v));
		TS_ASSERT_EQUALS(v.x, 16);
		WRITE_LE_UINT32(data, 0x7fc00000);
		TS_ASSERT(!track.sample(READ_LE_FLOAT32(data), v));
		TS_ASSERT_EQUALS(v.x, 16);
		TS_ASSERT(track.sample(100, v));
		TS_ASSERT_EQUALS(v.x, -2);
	}

	void testRejectsMalformedRunsPaddingAndLengthsWithoutChangingTrack() {
		Diagnostic error;
		VectorTrack track;
		Vector v;
		const ByteBuffer valid = packed();
		TS_ASSERT(track.parse(valid.data(), valid.size(), false, error));
		TS_ASSERT(!track.parse(nullptr, valid.size(), false, error));
		for (uint i = 0; i < valid.size(); ++i)
			TS_ASSERT(!track.parse(valid.data(), i, false, error));
		for (Fault f : {kNoKeys, kExcessKeys, kBadRange, kBadWidth, kInvalidTangent, kZeroRun,
		                kLongRun, kTimeCount, kTimeRange, kTimeOrder}) {
			const ByteBuffer bad = packed(f);
			TS_ASSERT(!track.parse(bad.data(), bad.size(), false, error));
			TS_ASSERT(!error.code.empty());
		}
		for (uint i : {0U, (uint)valid[0], 1U + valid[0], valid.size() - 1U}) {
			ByteBuffer bad = valid;
			bad[i] |= 0x80;
			TS_ASSERT(!track.parse(bad.data(), bad.size(), false, error));
		}
		ByteBuffer bad = valid;
		bad.push_back(0);
		TS_ASSERT(!track.parse(bad.data(), bad.size(), false, error));
		++bad[1 + valid[0]];
		TS_ASSERT(!track.parse(bad.data(), bad.size(), false, error));
		TS_ASSERT(track.sample(1, v));
		TS_ASSERT_DELTA(v.y, 1.19354838f, 0.000001f);
	}

	void test_cinematic_vector_scale_can_use_a_quantized_time_range() {
		ByteBuffer bytes = packed(kNone, 3, true, 5);
		bytes.resize(bytes[0] + 1);
		Writer times;
		times.put(4, 3);
		times.put(1, 3);
		times.put(3, 4);
		times.put(6, 3);
		times.put(1, 1);
		times.put(8, 4);
		times.put(2, 2);
		times.put(4, 3);
		times.put(127, 8);
		times.put(255, 8);
		bytes.push_back(times.data.size());
		bytes.push_back(times.data);
		Diagnostic error;
		VectorTrack track;
		TS_ASSERT(track.parseCinematic(bytes.data(), bytes.size(), error));
		TS_ASSERT_DELTA(track.duration(), 1.16723, .0001);
		bytes.pop_back();
		TS_ASSERT(!track.parseCinematic(bytes.data(), bytes.size(), error));
	}

	void testCinematicExplicitRangesAndStepKeysAreOptIn() {
		VectorTrack track;
		Diagnostic error;
		Vector v;
		for (bool split : {false, true}) {
			const ByteBuffer bytes = cinematic(split);
			TS_ASSERT(!track.parse(bytes.data(), bytes.size(), false, error));
			TS_ASSERT(track.parseCinematic(bytes.data(), bytes.size(), error));
			TS_ASSERT_EQUALS(track.keyCount(), 2U);
			TS_ASSERT_DELTA(track.duration(), split ? 3 : 2 + 1.0f / 30, 0.000001f);
			TS_ASSERT(track.sample(2.01f, v));
			TS_ASSERT_EQUALS(v.y, 1);
			TS_ASSERT(track.sample(track.duration(), v));
			TS_ASSERT_EQUALS(v.y, 2);
		}
	}

	void testCinematicPlanarTrackOmitsTheZRunWidthAndValues() {
		VectorTrack track;
		Diagnostic error;
		Vector v;
		const ByteBuffer keys = packed(kPlanar);
		TS_ASSERT(!track.parse(keys.data(), keys.size(), false, error));
		TS_ASSERT(track.parseCinematic(keys.data(), keys.size(), error));
		TS_ASSERT_EQUALS(track.keyCount(), 2U);
		TS_ASSERT(track.sample(track.duration(), v));
		TS_ASSERT(v.x > 0 && v.y > v.x);
		TS_ASSERT_EQUALS(v.z, 0);
	}

	void testCinematicSingleTangentAcrossRuns() {
		VectorTrack track;
		Diagnostic error;
		Vector v;
		const ByteBuffer keys = cinematic(true, 0x40000000, 1, 0x3f800000, 63, 0, -1, false);
		TS_ASSERT(track.parseCinematic(keys.data(), keys.size(), error));
		TS_ASSERT(track.sample(2.5f, v));
		TS_ASSERT_DELTA(v.y, 1.5f, .00001f);
	}

	void testCinematicRejectsInvalidRangesRunsAndTruncation() {
		VectorTrack track;
		Diagnostic error;
		const ByteBuffer valid = cinematic(true);
		TS_ASSERT(track.parseCinematic(valid.data(), valid.size(), error));
		for (uint i = 0; i < valid.size(); ++i)
			TS_ASSERT(!track.parseCinematic(valid.data(), i, error));
		for (uint32 range : {0U, 0xbf800000U, 0x7f800000U, 0x7fc00000U, 0x7f7fffffU}) {
			const ByteBuffer bad = cinematic(true, range);
			TS_ASSERT(!track.parseCinematic(bad.data(), bad.size(), error));
		}
		for (uint count : {0U, 2U}) {
			const ByteBuffer bad = cinematic(true, 0x40000000, count);
			TS_ASSERT(!track.parseCinematic(bad.data(), bad.size(), error));
		}
		TS_ASSERT(!track.parseCinematic(nullptr, valid.size(), error));
		TS_ASSERT_DELTA(track.duration(), 3, 0.000001f);
	}

	void testCinematicSubnormalTimeScalesAndSteps() {
		VectorTrack track;
		Diagnostic error;
		// Start at zero, then advance by exactly the smallest normal float (range / 63).
		const ByteBuffer valid = cinematic(true, 0x00800000, 1, 0x037c0000, 1);
		TS_ASSERT(track.parseCinematic(valid.data(), valid.size(), error));
		for (uint32 range : {1U, 0x007fffffU}) {
			const ByteBuffer bad = cinematic(true, range);
			TS_ASSERT(!track.parseCinematic(bad.data(), bad.size(), error));
		}
		// Both serialized scales are normal here, but the decoded step is subnormal.
		const ByteBuffer tiny = cinematic(true, 0x00800000, 1, 0x00800000, 1);
		TS_ASSERT(!track.parseCinematic(tiny.data(), tiny.size(), error));
		byte bits[4];
		WRITE_LE_FLOAT32(bits, track.duration());
		TS_ASSERT_EQUALS(READ_LE_UINT32(bits), 0x00800000U);
	}

	void testCinematicSubnormalSecondDifference() {
		VectorTrack track;
		Diagnostic error;
		// Starting at twice the smallest normal step, add 5/63 of that minimum.
		// Rounding the difference before adding it moves the last key by one ulp.
		const ByteBuffer valid = cinematic(true, 0x00800000, 1, 0x01000000, 63, 0x00800000, 34);
		TS_ASSERT(track.parseCinematic(valid.data(), valid.size(), error));
		byte bits[4];
		WRITE_LE_FLOAT32(bits, track.duration());
		TS_ASSERT_EQUALS(READ_LE_UINT32(bits), 0x01828a28U);

		// Subtracting 1/63 of the minimum step leaves a subnormal step.
		const ByteBuffer bad = cinematic(true, 0x00800000, 1, 0x00800000, 63, 0x00800000, 31);
		TS_ASSERT(!track.parseCinematic(bad.data(), bad.size(), error));
	}

	void testCinematicStepsJustBelowNormalRange() {
		VectorTrack track;
		Diagnostic error;
		// These steps round up to the smallest normal float on some platforms.
		const ByteBuffer first = cinematic(true, 0x00800000, 1, 0x00b33333, 45);
		TS_ASSERT(!track.parseCinematic(first.data(), first.size(), error));
		// Subtract exactly 0x20821 units from the previous step, then increase
		// that difference by 1/63 of a unit. Only the exact boundary is valid.
		const ByteBuffer exact = cinematic(true, 0x00800000, 1, 0x00820821, 63, 0x0080001f, 31);
		TS_ASSERT(track.parseCinematic(exact.data(), exact.size(), error));
		const ByteBuffer below = cinematic(true, 0x00800000, 1, 0x00820821, 63, 0x00800020, 31);
		TS_ASSERT(!track.parseCinematic(below.data(), below.size(), error));
	}

	void testCinematicNormalStepsWithRoundedTimestampGap() {
		// Adding two normal steps can round the next timestamp down by one unit.
		const ByteBuffer keys = cinematic(true, 0x00800000, 1, 0x00800001, 63, 0x00800000);
		VectorTrack track;
		Diagnostic error;
		TS_ASSERT(track.parseCinematic(keys.data(), keys.size(), error));
		byte bits[4];
		WRITE_LE_UINT32(bits, 0x00c00000);
		Vector v;
		TS_ASSERT(track.sample(READ_LE_FLOAT32(bits), v));
		WRITE_LE_FLOAT32(bits, v.x);
		TS_ASSERT_EQUALS(READ_LE_UINT32(bits), 0x40200000U); // 2.5
	}

	void testButtonEnvelopeAndTargetMapping() {
		VectorTrack track;
		Diagnostic error;
		Vector v;
		ChoreDefinition chore = button("ui_menu_text_select.chore");
		TS_ASSERT(track.parseButton(chore, error));
		TS_ASSERT(track.sample(1, v));
		TS_ASSERT_DELTA(v.x, 1.12903226f, 0.000001f);
		chore = button("UI_MENU_TEXT_DESELECT.CHORE");
		TS_ASSERT(track.parseButton(chore, error));
		TS_ASSERT(!track.parseButton(button("other.chore"), error));
		TS_ASSERT(!track.parseButton(button("ui_menu_text_select.chore", 0x3d000000), error));
		const uint body = 8 + 9 * 12 + 4 + chore.filename.size();
		for (uint offset : {5U, 21U, 39U, 85U, 96U, 100U, 132U, 144U, 156U, 164U, 168U,
		                    183U, 187U, 195U, 227U, 242U, 246U, 300U}) {
			ChoreDefinition bad = chore;
			bad.bytes[body + offset] ^= 1;
			TS_ASSERT(!track.parseButton(bad, error));
			TS_ASSERT(!error.code.empty());
		}
		chore.bytes.push_back(0);
		TS_ASSERT(!track.parseButton(chore, error));
		chore.bytes.resize(chore.bytes.size() - 2);
		TS_ASSERT(!track.parseButton(chore, error));
		TS_ASSERT(track.sample(1, v));
		TS_ASSERT_DELTA(v.y, 1.19354838f, 0.000001f);
	}
};
