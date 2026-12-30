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
#include "telltale/cinematic_sound.h"
#include "telltale/lip_sync.h"
#include "telltale/preferences.h"

class TelltaleLipSyncTestSuite : public CxxTest::TestSuite {
	using Buffer = Telltale::ByteBuffer;
	using Cue = Telltale::CinematicCue;
	using Diagnostic = Telltale::Diagnostic;
	using Poses = Common::Array<Telltale::AnimationPose>;

	struct Writer {
		Buffer data;
		void word(uint32 n) { TelltaleFixtures::word(data, n); }
		void symbol(uint64 s) { word((uint32)s); word(s >> 32); }
		void symbol(const char *s) { symbol(Telltale::Preferences::hash(s, strlen(s))); }
		void number(float n) {
			byte b[4];
			WRITE_LE_FLOAT32(b, n);
			data.push_back(Buffer(b, 4));
		}
		void text(const char *s) {
			word(strlen(s));
			data.push_back(Buffer((const byte *)s, strlen(s)));
		}
		void header(const char *name, bool speech) {
			data = Buffer((const byte *)"ERTM", 4);
			word(speech ? 8 : 3);
			symbol("Animation"); word(0x05c681be);
			symbol("Flags"); word(0x1d4adba7);
			symbol("Symbol"); word(0x8472f3d3);
			if (speech) {
				symbol(0xda3d01bdbecede15ULL); word(0x7ef6455f);
				symbol(0x5ba42d3de8ef60abULL); word(0x303ea0ee);
				symbol(0x88e2a4048b7cac53ULL); word(0x09fcf001);
				symbol(0x7c3b4835ac024c7eULL); word(0xa66d764e);
				symbol(0x345ed4751ac4a74fULL); word(0x87d3508d);
			}
			word(1); word(0); symbol(name);
		}
		void key(float t, const char *phone, float gain) {
			number(t); data.push_back('1'); word(1); symbol(phone);
			number(0.2f); number(0.2f); number(0.2f); number(gain);
		}
	};

	static Buffer speech(bool simultaneous = false, const char *first = "aa", float thirdTime = 0) {
		Writer w;
		w.header("19.anm", true);
		const float secondTime = simultaneous ? 0 : 0.2f;
		w.number(thirdTime ? thirdTime : secondTime);
		const uint start = w.data.size();
		w.word(0); w.word(1); w.word(1);
		w.symbol(0xda3d01bdbecede15ULL); w.word(1);
		w.symbol(0x5838ddbed0b5f83dULL); w.word(0x05000020);
		for (uint i = 0; i < 2; ++i) {
			w.symbol(0x5ca5959f3bc916c7ULL);
			w.word(0); w.word(0); w.word(0); w.number(1);
		}
		w.word(thirdTime ? 3 : 2);
		w.key(0, first, 0.8f);
		w.key(secondTime, "i", 0.8f);
		if (thirdTime)
			w.key(thirdTime, "o", 0.5f);
		WRITE_LE_UINT32(w.data.data() + start, w.data.size() - start);
		return w.data;
	}

	static Buffer table(bool variant = false, bool noU = false) {
		Writer w;
		w.data = Buffer((const byte *)"ERTM", 4);
		w.word(4);
		w.symbol(0x18b7a88b80875cbeULL); w.word(0xc7a95615);
		w.symbol("Symbol"); w.word(0x8472f3d3);
		w.symbol(0x998e73c393f6a122ULL); w.word(0xb893573c);
		w.symbol(0xa5b4e0529a022754ULL); w.word(0xe1bc3af9);
		w.text(variant ? "dummy_bright.ptable" : "dummy.ptable");
		w.word(12);
		for (const char *phone : {"aa", "default", "ee", "fv", "i", "ll", "mm", "nn", "o", "sh", "th", "u"}) {
			w.symbol(phone);
			if (!strcmp(phone, "aa"))
				w.text(variant ? "large.anm" : "small.anm");
			else if (!strcmp(phone, "i"))
				w.text("large.anm");
			else
				w.text(noU && !strcmp(phone, "u") ? "" : "rest.anm");
			w.word(0); w.word(0);
		}
		return w.data;
	}

	static Buffer pose(const char *name, float x, bool reverse = false, bool different = false) {
		Writer w;
		w.header(name, false);
		w.number(1.0f / 30);
		const uint start = w.data.size();
		w.word(0); w.word(4); w.word(2);
		for (bool rotation : {true, false}) {
			w.symbol(rotation ? "SingleQuaternionValue" : "SingleVector3Value");
			w.word(2);
			for (bool jaw : {!reverse, reverse}) {
				w.symbol(jaw ? "jaw" : different ? "wrong" : "chin");
				if (rotation) {
					w.word(0x03000000); w.word(reverse && jaw ? 2047 << 3 : 0);
				} else {
					w.word(0x03000200); w.word(0xffffffff);
					w.number(jaw ? x : 0.25f); w.number(0); w.number(0);
				}
			}
		}
		WRITE_LE_UINT32(w.data.data() + start, w.data.size() - start);
		return w.data;
	}

	class Store : public Telltale::ResourceStore {
		Buffer _archive;
	public:
		~Store() { close(); }
		bool build(Diagnostic &error, const Buffer &track = speech(), const Buffer &phones = table(),
		           const Buffer &small = pose("small.anm", 2, true)) {
			const struct { const char *name; Buffer bytes; } files[] = {
				{"19.anm", track}, {"dummy.ptable", phones}, {"dummy_bright.ptable", table(true, true)},
				{"rest.anm", pose("rest.anm", 0)}, {"small.anm", small}, {"large.anm", pose("large.anm", 6)}
			};
			Buffer index, data;
			TelltaleFixtures::word(index, 0);
			TelltaleFixtures::word(index, ARRAYSIZE(files));
			for (const auto &entry : files) {
				TelltaleFixtures::record(index, entry.name, data.size(), entry.bytes.size());
				data.push_back(entry.bytes);
			}
			for (uint32 v : {7u, 0u, 2u, 1u, 0u, data.size(), 0u, 0u, 1u, 1u, 1u, index.size()})
				TelltaleFixtures::word(_archive, v);
			_archive.push_back(index);
			_archive.push_back(data);
			return mount("Speech", TelltaleFixtures::open(_archive, error), error);
		}
	};

	static Cue cue() {
		Cue c;
		c.type = Cue::kSpeech;
		c.language = 19;
		c.animation = "19.ANM";
		c.phonemeTable = "Dummy.ptable";
		return c;
	}

public:
	void test_clipped_and_overlapping_embedded_speech_preserves_subframe_offsets() {
		Writer w;
		w.key(-.125f, "aa", .3f);
		w.key(.042f, "ee", .4f);
		w.key(.042f, "o", .4f);
		Telltale::LipTrack track;
		TS_ASSERT(track.read(w.data.data(), w.data.size(), 1));
		TS_ASSERT(track.active(0));
		TS_ASSERT(!track.active(.99f));
		w.key(.041f, "u", 1);
		TS_ASSERT(!track.read(w.data.data(), w.data.size(), 1));
		WRITE_LE_UINT32(w.data.data(), 0xff800000);
		TS_ASSERT(!track.read(w.data.data(), w.data.size() - Telltale::LipTrack::kKeyBytes, 1));
	}

	void testEmbeddedPlaceholderKeysDoNotHoldAMouthPose() {
		Writer w;
		w.key(0, "aa", .5f);
		w.number(1);
		w.data.push_back('1');
		w.word(1);
		w.symbol(0x428b155b4eaf1e00ULL);
		for (float value : {0.f, 0.f, 0.f, 1.f})
			w.number(value);
		w.number(1.75f);
		w.data.push_back('1');
		w.word(1);
		w.symbol(0x5ca5959f3bc916c7ULL);
		for (float value : {0.f, 0.f, 0.f, 1.f})
			w.number(value);
		w.number(2);
		w.data.push_back('1');
		w.word(1);
		w.symbol(0x5ca5959f3bc916c7ULL);
		for (uint i = 0; i < 4; ++i)
			w.number(2.f / 30);
		Telltale::LipTrack track;
		TS_ASSERT(track.read(w.data.data(), w.data.size(), 3));
		TS_ASSERT(track.active(.1f));
		TS_ASSERT(!track.active(1));
		TS_ASSERT(!track.active(2.1f));
		w.key(1.9f, "ee", 1);
		TS_ASSERT(!track.read(w.data.data(), w.data.size(), 3));
		WRITE_LE_FLOAT32(w.data.data() + Telltale::LipTrack::kKeyBytes + 17, .2f);
		TS_ASSERT(!track.read(w.data.data(), w.data.size() - Telltale::LipTrack::kKeyBytes, 3));
	}

	void testEmbeddedSpeechCanFadeOverHalfFrames() {
		Writer w;
		w.key(0, "ee", .75f);
		Telltale::LipTrack track;
		WRITE_LE_FLOAT32(w.data.data() + 17, .15f);
		TS_ASSERT(track.read(w.data.data(), w.data.size(), 1));
		TS_ASSERT(track.active(.54f));
		TS_ASSERT(!track.active(.56f));
		WRITE_LE_FLOAT32(w.data.data() + 17, .151f);
		TS_ASSERT(!track.read(w.data.data(), w.data.size(), 1));
	}

	void testSpeechAnimationCanBePlayedWithoutAVoiceChannel() {
		Telltale::AnimationClip animation;
		Diagnostic error;
		Poses poses;
		const Buffer data = speech();
		TS_ASSERT(animation.parse(data, "19.anm", error));
		TS_ASSERT(animation.channels().empty());
		TS_ASSERT(animation.sampleAll(data, .1f, poses));
		TS_ASSERT(poses.empty());
		TS_ASSERT_DELTA(animation.duration(), .2f, .00001f);
		Store store;
		Telltale::LipSync sync;
		TS_ASSERT(store.build(error));
		TS_ASSERT(sync.loadTable(store, "dummy.ptable", error));
		TS_ASSERT(animation.lips().active(.1f));
		TS_ASSERT(sync.sample(animation.lips(), .1f, poses, error));
		TS_ASSERT_EQUALS(poses.size(), 2u);
		if (!poses.empty())
			TS_ASSERT_DELTA(poses[0].position.x, .8f, .00001f);
		TS_ASSERT(!animation.parse(speech(false, "invalid"), "19.anm", error));
		TS_ASSERT(!animation.parse(data, "20.anm", error));
		TS_ASSERT(animation.sampleAll(data, .1f, poses));
	}

	void testEmbeddedPhonemesUseTheSceneClockAndActorTable() {
		Writer w;
		w.key(5, "aa", 0.8f);
		w.key(5, "i", 0.8f);
		Telltale::LipTrack track;
		TS_ASSERT(track.read(w.data.data(), w.data.size(), 6));
		TS_ASSERT(!track.active(4.9f));
		TS_ASSERT(track.active(5.2f));
		TS_ASSERT(!track.active(6));
		Store store;
		Diagnostic error;
		Telltale::LipSync sync;
		TS_ASSERT(store.build(error));
		TS_ASSERT(sync.loadTable(store, "dummy.ptable", error));
		Poses out;
		TS_ASSERT(sync.sample(track, 5.2f, out, error));
		TS_ASSERT_EQUALS(out.size(), 2u);
		if (!out.empty())
			TS_ASSERT_DELTA(out[0].position.x, 4, 0.00001f);
		TS_ASSERT(!track.read(w.data.data(), w.data.size(), 4));
		TS_ASSERT(!track.read(w.data.data(), w.data.size() - 1, 6));
		w.data[9] ^= 1;
		TS_ASSERT(!track.read(w.data.data(), w.data.size(), 6));
		TS_ASSERT(sync.sample(track, 5.2f, out, error));
		TS_ASSERT_EQUALS(out.size(), 2u);
	}

	void testUnenvelopedSpeechHoldsEachPhonemeUntilTheNextKey() {
		Buffer data = speech(false, "default", .4f);
		for (uint i = 0; i < 3; ++i)
			memset(data.data() + 229 + 33 * i, 0, 12);
		WRITE_LE_UINT64(data.data() + 221 + 66, Telltale::Preferences::hash("default", 7));
		Store store;
		Diagnostic error;
		Telltale::LipSync sync;
		TS_ASSERT(store.build(error, data));
		TS_ASSERT(sync.load(store, cue(), error));
		Poses poses;
		for (float time : {0.f, .19f, .2f, .39f, .4f}) {
			TS_ASSERT(sync.sample(time, poses, error));
			TS_ASSERT_EQUALS(poses.empty(), time == .4f);
			if (!poses.empty())
				TS_ASSERT_DELTA(poses[0].position.x, time < .2f ? 0 : .8f * 6, .00001f);
		}
		for (uint offset : {229u, 229u + 33u, 237u + 66u}) {
			Buffer bad = data;
			WRITE_LE_FLOAT32(bad.data() + offset, .2f);
			Telltale::AnimationClip clip;
			TS_ASSERT(!clip.parse(bad, "19.anm", error));
		}
	}

	void testOverlappingWeightsAndReleaseAfterFinalKey() {
		Diagnostic error;
		Telltale::LipSync sync;
		{
			Store store;
			TS_ASSERT(store.build(error));
			TS_ASSERT(sync.load(store, cue(), error));
		}
		Poses out;
		for (const auto &point : {Common::Pair<float, float>(0.1f, 0.8f), {0.2f, 1.6f},
		                          {0.4f, 4.0f}, {0.7f, 2.4f}, {0.3f, 10.0f / 3}}) {
			TS_ASSERT(sync.sample(point.first, out, error));
			TS_ASSERT_EQUALS(out.size(), 2u);
			if (out.size() != 2)
				return;
			TS_ASSERT_EQUALS(out[0].joint, Telltale::Preferences::hash("jaw", 3));
			TS_ASSERT_DELTA(out[0].position.x, point.second, 0.00001f);
			TS_ASSERT_DELTA(out[1].position.x, 0.25f, 0.00001f);
			if (point.first == 0.4f) {
				TS_ASSERT_DELTA(out[0].rotation.y, 0.70710678f, 0.00001f);
				TS_ASSERT_DELTA(out[0].rotation.w, 0.70710678f, 0.00001f);
			}
		}
		for (float time : {-1.0f, 0.0f, 0.8f, 10.0f}) {
			TS_ASSERT(sync.sample(time, out, error));
			TS_ASSERT(out.empty());
		}
	}

	void testReleaseEndsAtTheRoundedSourceTimestamp() {
		Buffer data = speech();
		const uint last = data.size() - 33;
		WRITE_LE_FLOAT32(data.data() + 120, 245.0f / 30);
		WRITE_LE_FLOAT32(data.data() + last, 245.0f / 30);
		WRITE_LE_FLOAT32(data.data() + last + 17, 3.0f / 30);
		WRITE_LE_FLOAT32(data.data() + last + 21, 5.0f / 30);
		WRITE_LE_FLOAT32(data.data() + last + 25, 7.0f / 30);
		Store store;
		Diagnostic error;
		Telltale::LipSync sync;
		Poses out;
		TS_ASSERT(store.build(error, data));
		TS_ASSERT(sync.load(store, cue(), error));
		const float end = 260.0f / 30;
		TS_ASSERT(sync.sample(nextafterf(end, 0), out, error) && !out.empty());
		TS_ASSERT(sync.sample(end, out, error) && out.empty());
		TS_ASSERT(sync.sample(nextafterf(end, 9), out, error) && out.empty());
	}

	void testExpressionTableAndCoincidentKeys() {
		Store store;
		Diagnostic error;
		Telltale::LipSync sync;
		Poses out;
		TS_ASSERT(store.build(error, speech(true)));
		TS_ASSERT(sync.load(store, cue(), error));
		TS_ASSERT(sync.sample(0.2f, out, error));
		TS_ASSERT(!out.empty() && fabsf(out[0].position.x - 4) < 0.00001f);
		auto bright = cue();
		bright.phonemeTable = "dummy_bright.ptable";
		TS_ASSERT(sync.load(store, bright, error));
		TS_ASSERT(sync.sample(0.2f, out, error));
		TS_ASSERT(!out.empty() && fabsf(out[0].position.x - 6) < 0.00001f);
		Store missing;
		TS_ASSERT(missing.build(error, speech(false, "u")));
		TS_ASSERT(sync.load(missing, bright, error));
		TS_ASSERT(sync.sample(0.1f, out, error) && out.empty());
		TS_ASSERT(sync.sample(0.4f, out, error));
		TS_ASSERT(!out.empty() && fabsf(out[0].position.x - 4.8f) < 0.00001f);
	}

	void testDistinctTimesCannotRepeatTheSameNonzeroFrame() {
		Diagnostic error;
		Telltale::LipSync sync;
		Store valid;
		TS_ASSERT(valid.build(error, speech(false, "aa", 7.0f / 30)));
		TS_ASSERT(sync.load(valid, cue(), error));
		for (float time : {0.2f, nextafterf(0.2f, 1.0f), 5.0f / 30}) {
			Store store;
			TS_ASSERT(store.build(error, speech(false, "aa", time)));
			TS_ASSERT(!sync.load(store, cue(), error));
			TS_ASSERT(!error.code.empty());
		}
	}

	void testInvalidCueAndTimePreserveOutputAndPreviousLoad() {
		Store store;
		Diagnostic error;
		Telltale::LipSync sync;
		Poses out(1);
		out[0].joint = 42;
		TS_ASSERT(!sync.sample(0, out, error));
		TS_ASSERT(store.build(error));
		TS_ASSERT(sync.load(store, cue(), error));
		Cue wrong = cue();
		wrong.type = Cue::kSFX;
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong = cue();
		wrong.animation = "small.anm";
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong = cue();
		wrong.phonemeTable.clear();
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong = cue();
		wrong.animation = Common::String("19.anm\0x", 8);
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong = cue();
		wrong.phonemeTable = Common::String("dummy\0x.ptable", 14);
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong.phonemeTable = "A\x81.ptable";
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong.phonemeTable = "../bad.ptable";
		TS_ASSERT(!sync.load(store, wrong, error));
		wrong.phonemeTable = "Unknown.ptable";
		TS_ASSERT(!sync.load(store, wrong, error));
		for (uint32 bits : {0x7f800000u, 0xff800000u, 0x7fc00000u}) {
			float time;
			memcpy(&time, &bits, 4);
			TS_ASSERT(!sync.sample(time, out, error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT(out.size() == 1 && out[0].joint == 42);
		}
		TS_ASSERT(sync.sample(0.4f, out, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(!out.empty() && fabsf(out[0].position.x - 4) < 0.00001f);
	}

	void testMalformedSpeechAndTables() {
		Diagnostic error;
		Telltale::LipSync sync;
		for (uint offset : {0u, 4u, 8u, 99u, 104u, 108u, 112u, 121u, 124u, 128u, 132u,
		                    136u, 144u, 148u, 156u, 160u, 184u, 208u, 212u, 216u, 217u, 221u, 245u}) {
			Buffer bytes = speech();
			bytes[offset] ^= 1;
			Store store;
			TS_ASSERT(store.build(error, bytes));
			TS_ASSERT(!sync.load(store, cue(), error));
			TS_ASSERT(!error.code.empty());
		}
		for (uint offset : {229u, 233u, 237u, 241u}) {
			for (uint32 bits : {1u, 0x7fc00000u, 0x80000001u, 0x40800000u, 0xbf800000u}) {
				Buffer bytes = speech();
				WRITE_LE_UINT32(bytes.data() + offset, bits);
				Store store;
				TS_ASSERT(store.build(error, bytes));
				TS_ASSERT(!sync.load(store, cue(), error));
			}
		}
		for (uint offset : {0u, 4u, 27u, 56u, 60u, 72u, 76u, 84u, 88u, 97u}) {
			Buffer bytes = table();
			bytes[offset] ^= 1;
			Store store;
			TS_ASSERT(store.build(error, speech(), bytes));
			TS_ASSERT(!sync.load(store, cue(), error));
		}
		for (bool changeTrack : {true, false}) {
			Buffer track = speech(), phones = table();
			(changeTrack ? track : phones).push_back(0);
			Store store;
			TS_ASSERT(store.build(error, track, phones));
			TS_ASSERT(!sync.load(store, cue(), error));
		}
		Store unpaired;
		TS_ASSERT(unpaired.build(error, speech(), table(), pose("small.anm", 2, true, true)));
		TS_ASSERT(!sync.load(unpaired, cue(), error));
	}
};
