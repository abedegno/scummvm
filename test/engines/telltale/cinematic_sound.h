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
#include "telltale/script_scheduler.h"

namespace Telltale {

struct IdleAudioTestAccess {
	static bool setupControllerSounds(ScriptScheduler &scheduler, const CinematicSound &audio, Diagnostic &error) {
		scheduler._scenes.emplace_back();
		auto &scene = scheduler._scenes.back();
		scene.name = "music";
		scene.active = true;
		for (uint i = 0; i < 2; ++i) {
			scheduler._controllers.emplace_back();
			auto &controller = scheduler._controllers.back();
			controller.targetScene = 0;
			controller.playback = i + 1;
			controller.time = 1.5f;
			controller.length = 6;
			controller.contribution = i ? 1 : .75f;
			controller.paused = !i;
			controller.timeline.sounds = audio;
			controller.timeline.hasSound = true;
		}
		return scheduler.updateCues(error);
	}

	static bool setControllerContribution(ScriptScheduler &scheduler, uint index, float contribution, Diagnostic &error) {
		if (index >= scheduler._controllers.size())
			return false;
		auto it = scheduler._controllers.begin();
		while (index--)
			++it;
		it->contribution = contribution;
		return scheduler.updateCues(error);
	}

	static void setup(ScriptScheduler &scheduler) {
		scheduler._scenes.emplace_back();
		scheduler._scenes.back().world = true;
		for (uint i = 0; i < 2; ++i) {
			scheduler._agentObjects.emplace_back();
			auto &actor = scheduler._agentObjects.back();
			actor.agent = i;
			actor.loaded = true;
			actor.idleClock.restart(i * .25f);
			auto &idle = actor.properties.entries[0x1a23907d9f49150bULL];
			idle.type = PropertyValue::kAnimOrChore;
			idle.secondary = "show.chore";
		}
	}

	static void scaleFirst(ScriptScheduler &scheduler) {
		PropertyValue scale, start;
		scale.type = PropertyValue::kRange;
		scale.components[0] = scale.components[1] = .5f;
		start.type = PropertyValue::kFloat;
		start.components[0] = -1;
		scheduler._agentObjects.front().idleClock.configure(&scale, &start, 0x2000);
	}

	static bool sample(ScriptScheduler &scheduler, float time, float speed, Diagnostic &error, bool active = true) {
		auto &scene = scheduler._scenes.back();
		scene.elapsed = time;
		scene.timeScale = speed;
		scene.active = active;
		return scheduler.updateCues(error);
	}
};

} // End of namespace Telltale

class TelltaleCinematicSoundTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Cinematic = Telltale::Cinematic;
	using Cue = Telltale::CinematicCue;
	using Sound = Telltale::CinematicSound;
	using Diagnostic = Telltale::Diagnostic;

	struct Writer {
		ByteBuffer bytes;
		uint sizeAt = 0;
		float speechStart = 1, effectStart = 1;
		const char *trackTags = "00100100";

		void word(uint32 value, uint repeat = 1) {
			for (uint i = 0; i < repeat; ++i)
				TelltaleFixtures::word(bytes, value);
		}

		void number(float value) {
			byte encoded[4];
			WRITE_LE_FLOAT32(encoded, value);
			bytes.push_back(ByteBuffer(encoded, 4));
		}

		void type(uint64 value, uint32 flags) {
			word((uint32)value);
			word(value >> 32);
			word(flags);
		}

		void text(const char *value, bool sized = true) {
			if (sized)
				word(strlen(value));
			bytes.push_back(ByteBuffer((const byte *)value, strlen(value)));
		}

		void header(uint count, bool shared) {
			static const struct { uint64 type; uint32 version; } descriptors[] = {
				{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
				{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
				{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
				{0x6b070125830ef084ULL, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
				{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
				{0x2e6fe36f92e0e957ULL, 0xb25d00a7}, {0xda3d01bdbecede15ULL, 0x7ef6455f},
				{0x5ba42d3de8ef60abULL, 0x303ea0ee}, {0x7c3b4835ac024c7eULL, 0xa66d764e},
				{0x72d57a55d36d2c57ULL, 0x522ca8df}, {0xe0fdb8250ad3923dULL, 0x303ea0ee},
				{0x64bcead0f0233316ULL, 0x9d3958b5}, {0xe2acf7cebea09992ULL, 0xb12b72e5},
				{0xcf8a73b34bc665ccULL, 0x303ea0ee}, {0xa5b4e0529a022754ULL, 0xe1bc3af9},
				{0x23f45a685c64f85fULL, 0x0e6d7267}, {0xd713bf2f0eef6fe0ULL, 0x34f09fe2},
				{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
				{0xee65a936c01e9c9aULL, 0x522ca8df}, {0xc604c9307f8a6eb1ULL, 0x303ea0ee},
				{0x50244e8c35100e64ULL, 0x9d3958b5}, {0x1019453eb19c1abdULL, 0x54b491b4},
				{0x918069bee7bda403ULL, 0x303ea0ee}, {0x9c5798c4acdcdefeULL, 0xe249caa5},
				{0xf6f394af6e4003adULL, 0x6765f631}, {0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee},
				{0x6e9b3398f0b327afULL, 0x57e3ea67}, {0xcd9b448f1003e791ULL, 0x87b9d52b},
				{0xca874e09192e2598ULL, 0x303ea0ee}, {0xc16762f7763d62abULL, 0xbda12e25},
				{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
				{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4}
			};
			text("ERTM", false);
			word(ARRAYSIZE(descriptors));
			for (const auto &d : descriptors)
				type(d.type, d.version);
			text("show.chore");
			text("0", false);
			number(6);
			word(count);
			word(shared ? 2 : 1);
			word(1);
			word(0, 2);
			word(8);
			word(0);
			text("01", false);
			text("room.scene");
			text("0", false);
			word(0);
			word(0x74762518);
			word(0x87148a6c);
		}

		void begin(const char *name, uint flags, uint channels) {
			word(1);
			text(name);
			number(2);
			word(flags == 8 ? 100000 : 1);
			word(flags);
			word(0);
			text(flags == 8 ? "" : name);
			word(1);
			word(0, 4);
			sizeAt = bytes.size();
			word(0);
			word(channels);
			word(1);
			type(flags == 8 ? 0xee65a936c01e9c9aULL : 0x6b070125830ef084ULL, channels);
		}

		void key(float t, uint tangent = 2) {
			number(t);
			text("1", false);
			word(tangent);
		}

		void point(float t, float value, uint tangent = 2) {
			key(t, tangent);
			number(value);
		}

		void interval(float start, float end) {
			number(start);
			number(end);
			text("0", false);
			number(1);
		}

		void finish(uint count, bool property = false) {
			word(count);
			WRITE_LE_UINT32(bytes.data() + sizeAt, bytes.size() - sizeAt - 4);
			if (count == 1) {
				interval(speechStart, speechStart + 2);
			} else if (count == 2) {
				interval(1, 4);
				interval(5, 6);
			}
			text(property ? "00110100" : trackTags, false);
			word(1);
			word(4);
			word(0);
			word(8);
			word(0, 3);
		}

		void track(const char *name, bool speech, uint flags = 0, bool placed = true) {
			begin(name, flags, speech ? 2 : 4);
			type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			number(0);
			number(1);
			word(!placed ? 0 : speech ? 2 : 6);
			if (placed) {
				if (speech) {
					point(speechStart, 0);
					point(speechStart + 2, 1);
				} else {
					point(effectStart, 0);
					point(2, 1, 1);
					point(2.5f, 0);
					point(4, 1);
					point(5, 0.25f);
					point(6, 0.75f);
				}
			}
			type(0x9bd341586e7fb5f6ULL, 0x02000000);
			number(0);
			number(1);
			word(placed ? 2 : 0);
			if (placed) {
				point(1, 0.25f);
				point(2, 0.75f);
			}
			if (!speech) {
				type(0xd4ea83fdb828a5beULL, 0x21000000);
				number(-1);
				number(1);
				word(1);
				point(0, -0.5f);
				type(0xa3795043d4771e81ULL, 0x22000000);
				number(0);
				number(2);
				word(1);
				point(0, 0.75f);
			}
			finish(!placed ? 0 : speech ? 1 : 2);
		}

		void phonemes(float start = 0) {
			begin("Actor", 8, 1);
			type(0x1641e320e6ab658dULL, 0x05000020);
			word(0, 2);
			word(2);
			key(start, 1);
			text("face.ptable");
			key(2, 1);
			text("");
			finish(0, true);
		}

		void target(const char *name, uint count) {
			text(name);
			word(0);
			word(count);
			for (uint i = 0; i < count; ++i)
				word(i);
			text("0", false);
			word(0, 8);
			number(1);
			text("10", false);
			word(0, 4);
		}

		void language(uint id, const char *line, bool alternate) {
			word(id);
			word(99);
			text("Reader");
			text(line);
			text(alternate ? "Other.anm" : "");
			text(alternate ? "Other.wav" : "");
			text("010", false);
			word(10);
		}
	};

	static ByteBuffer database(const char *line = "[quiet] {aside}A\xa9{end} B [out]") {
		Writer w;
		w.text("ERTM", false);
		w.word(3);
		w.type(0x2d0ec64e3f776c29ULL, 0xe773ecff);
		w.type(0xbe89eb598ebb294dULL, 0xa262115c);
		w.type(0x84283cb979d71641ULL, 0x1d4adba7);
		w.word(2);
		w.language(12, line, false);
		w.language(18, "One", true);
		return w.bytes;
	}

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;

	public:
		~Store() { close(); }

		bool add(const Common::Array<Common::String> &names, Diagnostic &error, const ByteBuffer &db = ByteBuffer(),
		         const char *member = "english.langdb") {
			ByteBuffer table;
			TelltaleFixtures::word(table, 0);
			TelltaleFixtures::word(table, names.size() + !db.empty());
			if (!db.empty())
				TelltaleFixtures::record(table, member, 0, db.size());
			for (uint i = 0; i < names.size(); ++i)
				TelltaleFixtures::record(table, names[i].c_str(), db.size() + i, 1);
			for (uint32 n : {7u, 0u, 2u, 1u, 0u, db.size() + names.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				TelltaleFixtures::word(_archive, n);
			_archive.push_back(table);
			_archive.push_back(db);
			_archive.resize(_archive.size() + names.size());
			return mount("Example", TelltaleFixtures::open(_archive, error), error);
		}
	};

	static bool parse(Cinematic &movie, Diagnostic &error, const char *name, bool speech = false,
	                  bool ensemble = false, bool shared = false) {
		Writer w;
		const uint count = ensemble ? 5 : 1;
		w.header(count, shared);
		w.track(name, speech);
		if (ensemble) {
			w.track("18.langres", true, 256);
			w.track("tune.wav", false, 4);
			w.track("12.langres", true, 0, false);
			w.phonemes();
		}
		w.target("Actor", count);
		if (shared)
			w.target("Other", count);
		Telltale::ChoreDefinition chore;
		chore.filename = "show.chore";
		chore.bytes = Common::move(w.bytes);
		return movie.parse(chore, error);
	}

public:
	void test_signed_zero_starts_a_cue_but_negative_times_are_silent() {
		Writer w;
		w.speechStart = 0;
		w.header(1, false);
		w.track("12.langres", true);
		w.target("Actor", 1);
		Telltale::ChoreDefinition chore;
		chore.filename = "show.chore";
		chore.bytes = Common::move(w.bytes);
		Cinematic movie;
		Store store;
		Diagnostic error;
		Sound sound;
		Common::Array<Cue> cues;
		TS_ASSERT(store.add({"12.aud"}, error, database()));
		TS_ASSERT(movie.parse(chore, error));
		TS_ASSERT(sound.load(store, movie, error));
		for (uint32 bits : {0U, 0x80000000U, 0x80000001U, 0x807fffffU, 0x80800000U}) {
			float seconds;
			memcpy(&seconds, &bits, sizeof(seconds));
			TS_ASSERT(sound.sample(seconds, cues));
			TS_ASSERT_EQUALS(cues.size(), bits == 0 || bits == 0x80000000U ? 1U : 0U);
			if (!cues.empty())
				TS_ASSERT(cues[0].animation.empty());
		}
	}

	void testTimeControllerHoldsItsFirstSampleAfterTheCueStarts() {
		Writer w;
		w.effectStart = 1.5f;
		w.header(1, false);
		w.track("tap.wav", false);
		w.target("Actor", 1);
		Cinematic movie;
		Diagnostic error;
		Store store;
		Sound sound;
		Common::Array<Cue> cues;
		TS_ASSERT(store.add({"tap.aud"}, error));
		TS_ASSERT(movie.parse({"show.chore", w.bytes}, error));
		TS_ASSERT(sound.load(store, movie, error));
		for (float seconds : {0.5f, 1.25f, 1.75f, 4.0f}) {
			TS_ASSERT(sound.sample(seconds, cues));
			TS_ASSERT_EQUALS(cues.size(), seconds >= 1 && seconds < 4 ? 1U : 0U);
			if (!cues.empty()) {
				TS_ASSERT_EQUALS(cues[0].start, 1);
				TS_ASSERT_EQUALS(cues[0].elapsed > 0, seconds > 1.5f);
			}
		}
	}

	void testLoopingSceneAudioIsIndependentPerOwnerAndCycle() {
		using Access = Telltale::IdleAudioTestAccess;
		Diagnostic error;
		Writer w;
		w.header(1, false);
		w.track("Tap.wav", false);
		w.target("Actor", 1);
		Store store;
		TS_ASSERT(store.add({"Tap.aud"}, error, w.bytes, "show.chore"));

		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		Access::setup(scheduler);
		TS_ASSERT(Access::sample(scheduler, 1.5f, 1, error));
		const auto &cues = scheduler.activeCues();
		TS_ASSERT_EQUALS(cues.size(), 2U);
		if (cues.size() != 2)
			return;
		const uint32 first = cues[0].playback;
		const uint32 second = cues[1].playback;
		TS_ASSERT_DIFFERS(first, second);
		TS_ASSERT_EQUALS(cues[0].member, "Tap.aud");
		TS_ASSERT_EQUALS(cues[0].age, .5f);
		TS_ASSERT_EQUALS(cues[1].age, .25f);

		TS_ASSERT(Access::sample(scheduler, 1.5f, 0, error));
		TS_ASSERT(cues.size() == 2 && cues[0].speed == 0 && cues[0].playback == first);
		TS_ASSERT(Access::sample(scheduler, 7.5f, 1, error));
		TS_ASSERT(cues.size() == 2 && cues[0].playback != first && cues[1].playback != second);
		// The first owner starts one eighth of a six-second loop in.
		Access::scaleFirst(scheduler);
		TS_ASSERT(Access::sample(scheduler, 1.5f, .5f, error));
		TS_ASSERT_EQUALS(cues.size(), 2U);
		if (cues.size() == 2) {
			TS_ASSERT_EQUALS(cues[0].age, .5f);
			TS_ASSERT_EQUALS(cues[0].speed, .25f);
			TS_ASSERT_EQUALS(cues[1].age, .25f);
			TS_ASSERT_EQUALS(cues[1].speed, .5f);
		}
		TS_ASSERT(Access::sample(scheduler, 7.5f, 1, error, false));
		TS_ASSERT(cues.empty());
		scheduler.reset();
		TS_ASSERT(scheduler.activeCues().empty());
	}

	void testControllerFadeContributionReachesOnlyItsActiveAudioCues() {
		Diagnostic error;
		Writer w;
		w.header(1, false);
		w.track("tap.wav", false, 4);
		w.target("Actor", 1);
		Store store;
		Sound sound;
		Cinematic movie;
		TS_ASSERT(store.add({"Tap.aud"}, error));
		TS_ASSERT(movie.parse({"show.chore", w.bytes}, error));
		TS_ASSERT(sound.load(store, movie, error));
		Common::Array<Cue> source;
		TS_ASSERT(sound.sample(1.5f, source));
		TS_ASSERT_EQUALS(source.size(), 1U);
		if (source.size() != 1)
			return;
		TS_ASSERT_EQUALS(source[0].type, Cue::kMusic);

		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(Telltale::IdleAudioTestAccess::setupControllerSounds(scheduler, sound, error));
		const auto &cues = scheduler.activeCues();
		TS_ASSERT_EQUALS(cues.size(), 2U);
		if (cues.size() != 2)
			return;
		TS_ASSERT_EQUALS(cues[0].playback, 1U);
		TS_ASSERT_EQUALS(cues[0].speed, 0.0f); // Paused playback holds its source position while its fade is sampled.
		TS_ASSERT_DELTA(cues[0].gain, source[0].gain * .75f, .0001f);
		TS_ASSERT_DELTA(cues[1].gain, source[0].gain, .0001f); // The other controller keeps its authored gain.

		TS_ASSERT(Telltale::IdleAudioTestAccess::setControllerContribution(scheduler, 0, .25f, error));
		TS_ASSERT_DELTA(cues[0].gain, source[0].gain * .25f, .0001f);
		TS_ASSERT_DELTA(cues[1].gain, source[0].gain, .0001f);
		TS_ASSERT(Telltale::IdleAudioTestAccess::setControllerContribution(scheduler, 0, 0, error));
		TS_ASSERT_DELTA(cues[0].gain, 0.0f, .0001f);
		TS_ASSERT_DELTA(cues[1].gain, source[0].gain, .0001f);
		scheduler.reset();
	}

	void test_sound_occurrences_follow_time_resets_gaps_and_backward_seeks_without_a_catalog() {
		Sound sound;
		Diagnostic error;
		Common::Array<Cue> cues;
		TS_ASSERT(!sound.sample(0, cues));
		{
			Cinematic movie;
			Store store;
			TS_ASSERT(store.add({"Tap.aud"}, error));
			TS_ASSERT(parse(movie, error, "tAP.WAV"));
			TS_ASSERT(sound.load(store, movie, error));
			TS_ASSERT(error.code.empty());
		}
		TS_ASSERT(sound.sample(1.5f, cues));
		TS_ASSERT_EQUALS(cues.size(), 1U);
		if (cues.size() != 1)
			return;
		const Cue first = cues[0];
		TS_ASSERT_EQUALS(first.type, Cue::kSFX);
		TS_ASSERT_EQUALS(first.resource, 0U);
		TS_ASSERT_EQUALS(first.member, "Tap.aud");
		TS_ASSERT_EQUALS(first.target, "Actor");
		TS_ASSERT_EQUALS(first.elapsed, 1);
		TS_ASSERT_EQUALS(first.start, 1);
		TS_ASSERT_EQUALS(first.end, 2.5f);
		TS_ASSERT_EQUALS(first.gain, 0.5f);
		TS_ASSERT_EQUALS(first.pan, -0.5f);
		TS_ASSERT_EQUALS(first.pitch, 0.75f);
		TS_ASSERT(first.text.empty() && first.subtitle.empty() && first.speaker.empty());
		TS_ASSERT(sound.sample(2.5f, cues) && cues.size() == 1 && cues[0].elapsed == 0);
		if (cues.size() != 1)
			return;
		const uint32 second = cues[0].id;
		TS_ASSERT_DIFFERS(first.id, second);
		TS_ASSERT_EQUALS(cues[0].start, 2.5f);
		TS_ASSERT_EQUALS(cues[0].end, 4);
		TS_ASSERT(sound.sample(5, cues) && cues.size() == 1 && cues[0].elapsed == 0.5f);
		TS_ASSERT(cues.size() == 1 && cues[0].id != first.id && cues[0].id != second);
		for (float t : {-1.0f, 0.0f, 4.0f, 4.75f, 6.0f, 7.0f}) {
			TS_ASSERT(sound.sample(t, cues));
			TS_ASSERT(cues.empty());
		}
		TS_ASSERT(sound.sample(1, cues) && cues.size() == 1 && cues[0].id == first.id && cues[0].elapsed == 0);
		for (uint32 bits : {0x7fc00000U, 0x7f800000U, 0xff800000U}) {
			float invalid;
			memcpy(&invalid, &bits, sizeof(invalid));
			TS_ASSERT(!sound.sample(invalid, cues));
			TS_ASSERT(cues.size() == 1 && cues[0].id == first.id);
		}
	}

	void testSpeechDoesNotUseADialogOverrideBeforeItsFirstKey() {
		Writer w;
		w.header(2, false);
		w.track("12.langres", true);
		w.phonemes(1.5f);
		w.target("Actor", 2);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse({"show.chore", w.bytes}, error));
		Store store;
		TS_ASSERT(store.add({"12.vox", "12.anm", "face.ptable"}, error, database()));
		Sound sound;
		TS_ASSERT(sound.load(store, movie, error));
		Common::Array<Cue> cues;
		TS_ASSERT(sound.sample(1.25f, cues) && cues.size() == 1 && cues[0].phonemeTable.empty());
		TS_ASSERT(sound.sample(1.5f, cues) && cues.size() == 1 && cues[0].phonemeTable == "face.ptable");
		TS_ASSERT(sound.sample(2, cues) && cues.size() == 1 && cues[0].phonemeTable.empty());
	}

	void testDisabledTrackWithValidKeysAndIntervalsDoesNotPlay() {
		Writer w;
		w.header(2, false);
		w.trackTags = "00001100";
		w.track("skipped.wav", false);
		w.trackTags = "00100100";
		w.track("chime.wav", false);
		w.target("Actor", 2);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse({"show.chore", w.bytes}, error));
		TS_ASSERT(!movie.activeInterval(0, 1.5f));
		TS_ASSERT(movie.activeInterval(1, 1.5f));
		Store store;
		TS_ASSERT(store.add({"skipped.aud", "chime.aud"}, error));
		Sound sound;
		TS_ASSERT(sound.load(store, movie, error));
		Common::Array<Cue> cues;
		TS_ASSERT(sound.sample(1.5f, cues));
		TS_ASSERT_EQUALS(cues.size(), 1U);
		if (cues.size() == 1)
			TS_ASSERT_EQUALS(cues.front().member, "chime.aud");
	}

	void testResourceFlagsSelectSoundBusIndependentlyOfSourceExtension() {
		Writer w;
		w.header(2, false);
		w.track("signal.mid", false);
		w.track("cue.mid", false, 4);
		w.target("Actor", 2);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse({"show.chore", w.bytes}, error));
		Store store;
		TS_ASSERT(store.add({"signal.aud", "cue.aud"}, error));
		Sound sound;
		TS_ASSERT(sound.load(store, movie, error));
		Common::Array<Cue> cues;
		TS_ASSERT(sound.sample(1.5f, cues));
		TS_ASSERT_EQUALS(cues.size(), 2U);
		if (cues.size() == 2) {
			TS_ASSERT_EQUALS(cues[0].type, Cue::kSFX);
			TS_ASSERT_EQUALS(cues[0].member, "signal.aud");
			TS_ASSERT_EQUALS(cues[1].type, Cue::kMusic);
		}
	}

	void testExtendedSpeechFlagsKeepVoiceAndLanguageIdentity() {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add({"12.vox", "12.anm"}, error, database()));
		for (uint flags : {0x400U, 0x500U, 0x600U, 0x401U, 0x800U}) {
			Writer w;
			w.header(1, false);
			w.track("12.langres", true, flags);
			w.target("Actor", 1);
			Cinematic movie;
			const bool ok = flags != 0x401 && flags != 0x800;
			TS_ASSERT_EQUALS(movie.parse({"show.chore", w.bytes}, error), ok);
			if (!ok)
				continue;
			Sound sound;
			TS_ASSERT(sound.load(store, movie, error));
			Common::Array<Cue> cues;
			TS_ASSERT(sound.sample(1.5f, cues));
			TS_ASSERT_EQUALS(cues.size(), 1U);
			if (cues.size() == 1) {
				TS_ASSERT_EQUALS(cues.front().type, Cue::kSpeech);
				TS_ASSERT_EQUALS(cues.front().language, 12U);
				TS_ASSERT_EQUALS(cues.front().flags, flags);
			}
		}
	}

	void testTextOnlySpeechKeepsItsTimingWithoutOpeningAnAudioStream() {
		Cinematic movie;
		Sound sound;
		Diagnostic error;
		Common::Array<Cue> cues;
		Store text, missing, annotation;
		TS_ASSERT(text.add({}, error, database("Here [quietly]we go")));
		TS_ASSERT(missing.add({}, error, database()));
		TS_ASSERT(annotation.add({}, error, database("[aside]")));
		TS_ASSERT(parse(movie, error, "12.langres", true));
		TS_ASSERT(sound.load(text, movie, error));
		TS_ASSERT(!sound.load(annotation, movie, error));
		TS_ASSERT(parse(movie, error, "18.langres", true));
		TS_ASSERT(!sound.load(missing, movie, error));
		for (float at : {0.5f, 1.5f, 3.f}) {
			TS_ASSERT(sound.sample(at, cues));
			TS_ASSERT_EQUALS(cues.size(), at == 1.5f ? 1U : 0U);
			if (!cues.empty()) {
				TS_ASSERT_EQUALS(cues[0].type, Cue::kSpeech);
				TS_ASSERT_EQUALS(cues[0].subtitle, "Here we go");
				TS_ASSERT_EQUALS(cues[0].speaker, "Reader");
				TS_ASSERT_EQUALS(cues[0].language, 12U);
				TS_ASSERT(cues[0].member.empty() && cues[0].animation.empty());
			}
		}
	}

	void test_unavailable_effect_is_silent_and_does_not_abort_the_timeline() {
		Sound sound;
		Store store;
		Diagnostic error;
		Common::Array<Cue> cues;
		Cinematic movie;
		TS_ASSERT(store.add({"unrelated.aud"}, error));
		TS_ASSERT(parse(movie, error, "rustle.wav"));
		TS_ASSERT(sound.load(store, movie, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(sound.sample(1, cues));
		TS_ASSERT(cues.empty());
	}

	void test_overlapping_language_and_music_select_map_keys_overrides_and_phonemes() {
		Sound sound;
		Store store;
		Diagnostic error;
		Common::Array<Cue> cues;
		Cinematic movie;
		TS_ASSERT(store.add({"12.vox", "12.anm", "other.aud", "other.anm", "Tune.aud", "face.ptable"}, error, database()));
		TS_ASSERT(parse(movie, error, "12.LANGRES", true, true));
		TS_ASSERT(sound.load(store, movie, error));
		TS_ASSERT(sound.sample(1.5f, cues));
		TS_ASSERT_EQUALS(cues.size(), 3U);
		if (cues.size() != 3)
			return;
		const Cue &voice = cues[0];
		TS_ASSERT_EQUALS(voice.type, Cue::kSpeech);
		TS_ASSERT_EQUALS(voice.language, 12U);
		TS_ASSERT_EQUALS(voice.member, "12.vox");
		TS_ASSERT_EQUALS(voice.animation, "12.anm");
		TS_ASSERT_EQUALS(voice.speaker, "Reader");
		TS_ASSERT_EQUALS(voice.target, "Actor");
		TS_ASSERT_EQUALS(voice.text, "[quiet] {aside}A\xa9{end} B [out]");
		TS_ASSERT_EQUALS(voice.subtitle, "A\xa9 B");
		TS_ASSERT_EQUALS(voice.phonemeTable, "face.ptable");
		TS_ASSERT_EQUALS(voice.elapsed, 0.5f);
		TS_ASSERT_EQUALS(voice.gain, 0.5f);
		TS_ASSERT_EQUALS(voice.pitch, 1);
		TS_ASSERT_EQUALS(voice.pan, 0);
		TS_ASSERT_EQUALS(cues[1].member, "other.aud");
		TS_ASSERT_EQUALS(cues[1].animation, "other.anm");
		TS_ASSERT_EQUALS(cues[1].language, 18U);
		TS_ASSERT_EQUALS(cues[1].subtitle, "One");
		TS_ASSERT_EQUALS(cues[2].type, Cue::kMusic);
		TS_ASSERT_EQUALS(cues[2].member, "Tune.aud");
		TS_ASSERT(cues[2].phonemeTable.empty());
		TS_ASSERT(voice.id != cues[1].id && voice.id != cues[2].id && cues[1].id != cues[2].id);
		TS_ASSERT(sound.sample(2, cues) && cues.size() == 3 && cues[0].phonemeTable.empty());
		TS_ASSERT(sound.sample(3, cues) && cues.size() == 1 && cues[0].type == Cue::kMusic);
	}

	void test_rejects_unresolved_or_ambiguous_members_and_preserves_previous_cues() {
		Sound sound;
		Store store, missing, both, noDatabase;
		Diagnostic error;
		Common::Array<Cue> cues;
		Cinematic movie;
		TS_ASSERT(store.add({"12.vox"}, error, database()));
		TS_ASSERT(missing.add({"12.anm"}, error, database()));
		TS_ASSERT(both.add({"12.vox", "12.aud"}, error, database()));
		TS_ASSERT(noDatabase.add({"12.aud"}, error));
		TS_ASSERT(parse(movie, error, "12.wav"));
		TS_ASSERT(sound.load(store, movie, error));
		TS_ASSERT(sound.sample(1, cues) && cues.size() == 1 && cues[0].type == Cue::kSFX);
		TS_ASSERT(cues.size() == 1 && cues[0].member == "12.vox" && cues[0].text.empty());
		TS_ASSERT(parse(movie, error, "12.langres", true));
		for (Store *other : {&missing, &both, &noDatabase}) {
			TS_ASSERT(!sound.load(*other, movie, error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT(!error.resource.empty());
		}
		TS_ASSERT(parse(movie, error, "12.wav", false, false, true));
		TS_ASSERT(!sound.load(store, movie, error));
		for (const char *name : {"0.langres", "012.langres", "+12.langres", "12z.langres", "4294967308.langres",
		                         "4294967295.langres", "13.langres"}) {
			TS_ASSERT(parse(movie, error, name, true));
			TS_ASSERT(!sound.load(store, movie, error));
			TS_ASSERT_EQUALS(error.resource, name);
		}
		TS_ASSERT(sound.sample(1, cues) && cues.size() == 1 && cues[0].type == Cue::kSFX && cues[0].member == "12.vox");
	}

	void test_rejects_unbalanced_annotations_and_missing_explicit_animation() {
		Sound sound;
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(parse(movie, error, "12.langres", true));
		for (const char *text : {"[open", "{nested[inside]}", "A}", "{mixed]"}) {
			Store store;
			TS_ASSERT(store.add({"12.aud"}, error, database(text)));
			TS_ASSERT(!sound.load(store, movie, error));
			TS_ASSERT_EQUALS(error.resource, "12.langres");
		}
		Store store;
		TS_ASSERT(store.add({"Other.aud", "18.anm"}, error, database()));
		TS_ASSERT(parse(movie, error, "18.langres", true));
		TS_ASSERT(!sound.load(store, movie, error));
		TS_ASSERT_EQUALS(error.resource, "Other.anm");
	}
};
