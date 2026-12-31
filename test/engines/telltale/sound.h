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
#include "common/crc.h"
#include "test/engines/telltale/fixtures.h"
#include "telltale/resources.h"
#include "telltale/sound.h"
#include "telltale/script_scheduler.h"

class TelltaleSoundTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using AmbientSound = Telltale::AmbientSound;
	using SoundReader = Telltale::SoundReader;

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;

	public:
		~Store() { close(); }

		bool add(const ByteBuffer &sound, Diagnostic &error, const char *name = "Wind.aud") {
			ByteBuffer table;
			TelltaleFixtures::word(table, 0);
			TelltaleFixtures::word(table, 1);
			TelltaleFixtures::record(table, name, 0, sound.size());
			for (uint32 n : {7u, 0u, 2u, 1u, 0u, sound.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				TelltaleFixtures::word(_archive, n);
			_archive.push_back(table);
			_archive.push_back(sound);
			return mount("Authored", TelltaleFixtures::open(_archive, error), error);
		}
	};

	static void checksum(byte *page, uint length) {
		WRITE_LE_UINT32(page + 22, 0);
		const Common::CRCNormal<uint32> crc(0x04c11db7, 0, 0);
		WRITE_LE_UINT32(page + 22, crc.crcFast(page, length));
	}

	static void page(ByteBuffer &out, uint32 id, byte flags, uint32 samples,
	                 const ByteBuffer &data, byte split = 0) {
		ByteBuffer bytes((const byte *)"OggS", 4);
		bytes.push_back(0);
		bytes.push_back(flags);
		for (uint32 n : {samples, 0u, 33u, id, 0u})
			TelltaleFixtures::word(bytes, n);
		bytes.push_back(split ? 2 : 1);
		if (split)
			bytes.push_back(split);
		bytes.push_back(data.size() - split);
		bytes.push_back(data);
		checksum(bytes.data(), bytes.size());
		out.push_back(bytes);
	}

	// Synthetic packet boundaries only. The setup and audio bodies are placeholders.
	static ByteBuffer fixture(uint32 channels = 2, uint32 rate = 44100) {
		ByteBuffer bytes((const byte *)"ERTM", 4);
		for (uint32 n : {1u, 0xebc3abedu, 0xcc77a061u, 0x4b1f0026u, 0u, 0u, 0x100000u + channels,
		                 rate, rate * channels * 2, 0x10000u + channels * 2, 0u, 0u})
			TelltaleFixtures::word(bytes, n);
		WRITE_LE_FLOAT32(bytes.data() + 24, 0.01f);
		ByteBuffer id((const byte *)"\001vorbis", 7);
		TelltaleFixtures::word(id, 0);
		id.push_back(channels);
		for (uint n : {rate, 0u, 96000u, 0u})
			TelltaleFixtures::word(id, n);
		id.push_back(0xa8);
		id.push_back(1);
		page(bytes, 0, 2, 0, id);
		ByteBuffer headers((const byte *)"\003vorbis", 7);
		TelltaleFixtures::word(headers, 0);
		TelltaleFixtures::word(headers, 0);
		headers.push_back(1);
		headers.push_back(ByteBuffer((const byte *)"\005vorbis\001", 8));
		page(bytes, 1, 0, 0, headers, 16);
		page(bytes, 2, 0, 200, ByteBuffer((const byte *)"\002", 1));
		page(bytes, 3, 4, rate / 100, ByteBuffer((const byte *)"\004", 1));
		return bytes;
	}

	// One vendor packet and six placeholder frames. Only their framing is used.
	static ByteBuffer voice(uint32 rate = 32000) {
		const bool ultra = rate == 32000;
		const char vendor[] = "Encoded with Speex test";
		const uint32 comment = sizeof(vendor) - 1 + 8;
		ByteBuffer packet(ultra ? 30 : 25, 0);
		packet[0] = 3 << 3; // 160-bit base layer
		packet[20] = 0x90; // 36-bit wideband layer
		if (ultra)
			packet[24] = 9; // Another 36 bits
		packet.back() = ultra ? 0x7e : 6;

		ByteBuffer bytes((const byte *)"ERTM", 4);
		for (uint32 n : {1u, 0x4d941f67u, 0x338e4badu, 0x9edaa6b3u})
			TelltaleFixtures::word(bytes, n);
		bytes.push_back('0');
		for (uint32 n : {0u, comment + 6 * packet.size(), rate / 50, rate, ultra ? 2u : 1u, 7u, 0u})
			TelltaleFixtures::word(bytes, n);
		WRITE_LE_FLOAT32(bytes.data() + 21, ultra ? 0.08f : 0.06f);
		for (uint i = 0; i < 6; ++i)
			TelltaleFixtures::word(bytes, comment + i * packet.size());
		TelltaleFixtures::word(bytes, comment - 8);
		bytes.push_back(ByteBuffer((const byte *)vendor, comment - 8));
		TelltaleFixtures::word(bytes, 0);
		for (uint i = 0; i < 6; ++i)
			bytes.push_back(packet);
		return bytes;
	}

	void reject(const ByteBuffer &bytes) {
		AmbientSound sound;
		sound.name = "prior";
		sound.duration = 3;
		sound.ogg.push_back(99);
		Diagnostic error;
		TS_ASSERT(!SoundReader::parse(bytes, sound, error));
		TS_ASSERT(!error.code.empty());
		TS_ASSERT(!error.detail.empty());
		TS_ASSERT_EQUALS(sound.name, "prior");
		TS_ASSERT_EQUALS(sound.duration, 3);
		TS_ASSERT(sound.ogg.size() == 1 && sound.ogg[0] == 99);
	}

public:
	void test_script_sound_accepts_a_third_numeric_argument_and_keeps_separate_volume() {
		Diagnostic error;
		Store store;
		TS_ASSERT(store.add(fixture(), error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			local first = SoundPlay("Wind.wav", 0.25, 3)
			local second = SoundPlay("Wind.wav", 1)
			assert(ControllerIsPlaying(first) and ControllerIsPlaying(second))
			ControllerSetLooping(second, true)
			assert(not pcall(SoundPlay, "Wind.wav", 0.5, {}))
			assert(not pcall(SoundPlay, "Wind.wav", 2, 3))
			assert(not pcall(SoundPlay, "Wind.wav", 0.5, 0/0))
			assert(not pcall(SoundPlay, "Wind.wav", 0.5, 3, 0))
		)lua", "sound layers", 1000, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
		const auto &tracks = scheduler.soundTracks();
		TS_ASSERT_EQUALS(tracks.size(), 2U);
		if (tracks.size() != 2)
			return;
		TS_ASSERT_EQUALS(tracks.front().volume, 0.25f);
		TS_ASSERT(!tracks.front().looping);
		TS_ASSERT_EQUALS(tracks.back().volume, 1.0f);
		TS_ASSERT(tracks.back().looping);
	}

	void test_script_sound_missing_optional_effect_returns_inert_controller() {
		Diagnostic error;
		Store store;
		TS_ASSERT(store.add(fixture(), error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			local missing = SoundPlay("absent.wav")
			assert(not ControllerIsPlaying(missing))
			ControllerSetLooping(missing, true)
			ControllerFadeOut(missing, 0.25)
			ControllerStop(missing)
		)lua", "missing effect", 1000, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT_EQUALS(scheduler.soundTracks().size(), 1U);
		if (scheduler.soundTracks().size() != 1)
			return;
		TS_ASSERT(scheduler.soundTracks().front().stopped);

		result = scheduler.startAuthored("SoundPlayAndWait('absent.wav')", "missing effect wait", 1000, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Yielded);
		result = scheduler.dispatch(0, 1000);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
	}

	void test_script_sound_keeps_missing_voices_and_invalid_effects_strict() {
		Diagnostic error;
		Store effects;
		TS_ASSERT(effects.add(fixture(), error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &effects));
		uint32 id;
		auto result = scheduler.startAuthored("SoundPlay('absent.vox')", "missing voice", 1000, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::RuntimeError);
		TS_ASSERT(result.error.detail.contains("missing_resource"));

		Store wrongEncoding;
		TS_ASSERT(wrongEncoding.add(voice(), error));
		Telltale::ScriptScheduler malformedScheduler;
		TS_ASSERT(malformedScheduler.initialize(error, &wrongEncoding));
		result = malformedScheduler.startAuthored("SoundPlay('Wind.aud')", "wrong effect encoding", 1000, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::RuntimeError);
		TS_ASSERT(result.error.detail.contains("unsupported_sound_encoding"));
	}

	void test_reads_wideband_and_ultrawideband_voices_by_member_name() {
		AmbientSound sound;
		Diagnostic error;
		for (uint32 rate : {16000u, 32000u}) {
			Store store;
			TS_ASSERT(store.add(voice(rate), error, "Line.vox"));
			TS_ASSERT(SoundReader::load(store, "line.VoX", sound, error));
			TS_ASSERT_EQUALS(sound.name, "line.vox");
			TS_ASSERT_EQUALS(sound.channels, 1);
			TS_ASSERT_EQUALS(sound.rate, rate);
			TS_ASSERT_EQUALS(sound.duration, rate == 32000 ? 0.08f : 0.06f);
			TS_ASSERT(sound.ogg.empty());
			TS_ASSERT_EQUALS(sound.speex.size(), voice(rate).size() - 25);
			TS_ASSERT(!SoundReader::load(store, "line.wav", sound, error));
			TS_ASSERT_EQUALS(error.resource, "line.aud");
			TS_ASSERT(!SoundReader::load(store, "../line.vox", sound, error));
			TS_ASSERT_EQUALS(error.code, "invalid_sound_name");
			TS_ASSERT_EQUALS(sound.name, "line.vox");
		}
		TS_ASSERT(SoundReader::parse(fixture(), sound, error));
		TS_ASSERT(sound.speex.empty());
	}

	void test_voice_duration_rounds_once_to_binary32() {
		// Multiplying 73 by a float reciprocal of 1000 rounds one bit too high.
		ByteBuffer bytes = voice();
		WRITE_LE_FLOAT32(bytes.data() + 21, 0.073f);
		AmbientSound sound;
		Diagnostic error;
		TS_ASSERT(SoundReader::parse(bytes, sound, error));
		TS_ASSERT_EQUALS(sound.duration, 0.073f);
		WRITE_LE_UINT32(bytes.data() + 21, READ_LE_UINT32(bytes.data() + 21) + 1);
		reject(bytes);
	}

	void test_reports_missing_speex_decoder_or_mixer() {
		AmbientSound sound;
		Diagnostic error;
		TS_ASSERT(SoundReader::parse(voice(), sound, error));
		Telltale::AmbientPlayer player(nullptr);
		TS_ASSERT(!player.play(sound, 1, 0, false, error));
#ifdef USE_SPEEX
		TS_ASSERT_EQUALS(error.code, "sound_mixer");
#else
		TS_ASSERT_EQUALS(error.code, "sound_speex_unavailable");
#endif
	}

	void test_voice_member_must_match_the_encoding() {
		Store voices, effects;
		AmbientSound sound;
		sound.name = "prior";
		Diagnostic error;
		TS_ASSERT(voices.add(fixture(), error, "Line.vox"));
		TS_ASSERT(effects.add(voice(), error));
		TS_ASSERT(!SoundReader::load(voices, "Line.vox", sound, error));
		TS_ASSERT_EQUALS(error.code, "unsupported_sound_encoding");
		TS_ASSERT_EQUALS(error.resource, "Line.vox");
		TS_ASSERT(!SoundReader::load(effects, "Wind.aud", sound, error));
		TS_ASSERT_EQUALS(error.code, "unsupported_sound_encoding");
		TS_ASSERT_EQUALS(sound.name, "prior");
	}

	void test_rejects_bad_voice_descriptor_duration_offsets_and_packets() {
		ByteBuffer bytes = voice();
		for (uint i = 0; i < bytes.size(); ++i)
			reject(ByteBuffer(bytes.data(), i));
		for (uint offset : {0, 4, 8, 16, 20, 21, 25, 29, 33, 37, 41, 45, 49, 53, 69, 73, 77}) {
			bytes = voice();
			bytes[offset] ^= 1;
			reject(bytes);
		}
		for (uint offset : {21, 25, 29, 33, 37, 41, 49, 53, 69, 73}) {
			bytes = voice();
			WRITE_LE_UINT32(bytes.data() + offset, 0xffffffffu);
			reject(bytes);
		}
		for (float duration : {-1.f, 0.f, 0.02f, 0.09f, 301.f}) {
			bytes = voice();
			WRITE_LE_FLOAT32(bytes.data() + 21, duration);
			reject(bytes);
		}
		bytes = voice();
		WRITE_LE_UINT32(bytes.data() + 53, READ_LE_UINT32(bytes.data() + 49));
		reject(bytes);
		for (uint distance : {30, 10, 6, 1}) {
			bytes = voice();
			bytes[bytes.size() - distance] ^= distance == 6 ? 8 : 0x80;
			reject(bytes);
		}
		bytes = voice();
		bytes[bytes.size() - 30 * 6 - 4] = 1;
		reject(bytes);
		bytes = voice();
		bytes.push_back(0);
		reject(bytes);
		WRITE_LE_UINT32(bytes.data() + 25, bytes.size() - 73);
		reject(bytes);
	}

	void test_extracts_only_the_stream_and_checks_the_declared_duration() {
		ByteBuffer bytes = fixture();
		AmbientSound sound;
		sound.name = "prior";
		Diagnostic error;
		error.code = "prior";
		TS_ASSERT(SoundReader::parse(bytes, sound, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(sound.name.empty());
		TS_ASSERT_EQUALS(sound.duration, 0.01f);
		TS_ASSERT(sound.ogg.size() == bytes.size() - 52 && !memcmp(sound.ogg.data(), bytes.data() + 52, sound.ogg.size()));
	}

	void test_mono_voice_and_effects_match_embedded_vorbis() {
		AmbientSound sound;
		Diagnostic error;
		for (uint rate : {44100, 48000}) {
			ByteBuffer bytes = fixture(1, rate);
			TS_ASSERT(SoundReader::parse(bytes, sound, error));
			TS_ASSERT_EQUALS(sound.duration, 0.01f);
			byte *first = bytes.data() + 52;
			first[39] = 2;
			checksum(first, 58);
			reject(bytes);
		}
		reject(fixture(3, 44100));
		reject(fixture(1, 22050));
	}

	void test_voice_packet_boundaries_can_cross_pages() {
		ByteBuffer basic = fixture();
		ByteBuffer bytes(basic.data(), basic.size() - 58);
		ByteBuffer data;
		data.resize(256);
		memset(data.data(), 0, data.size());
		page(bytes, 2, 0, 200, data, 1);
		const uint last = bytes.size();
		// The closing byte is a continuation payload, not an audio packet header.
		page(bytes, 3, 5, 441, ByteBuffer((const byte *)"x", 1));
		bytes.back() = 7;
		checksum(bytes.data() + last, 29);
		AmbientSound sound;
		Diagnostic error;
		TS_ASSERT(SoundReader::parse(bytes, sound, error));
		bytes[last + 5] = 4;
		checksum(bytes.data() + last, 29);
		reject(bytes);
		basic[basic.size() - 24] = 5;
		checksum(basic.data() + basic.size() - 29, 29);
		reject(basic);
	}

	void test_audio_resampled_from_source_rate_uses_rounded_up_granule() {
		AmbientSound sound;
		Diagnostic error;
		for (uint rate : {22000, 24000, 28000}) {
			ByteBuffer bytes = fixture(1, 44100);
			WRITE_LE_FLOAT32(bytes.data() + 24, 442.0f / 44100.0f);
			byte *first = bytes.data() + 52;
			WRITE_LE_UINT32(first + 40, rate);
			checksum(first, 58);
			byte *last = bytes.data() + bytes.size() - 29;
			WRITE_LE_UINT32(last + 6, rate / 100 + 1);
			checksum(last, 29);
			TS_ASSERT(SoundReader::parse(bytes, sound, error));
			WRITE_LE_UINT32(last + 6, rate / 100);
			checksum(last, 29);
			reject(bytes);
		}
	}

	void test_resolves_flat_wave_and_archive_names_case_insensitively() {
		Store store;
		AmbientSound sound;
		Diagnostic error;
		TS_ASSERT(store.add(fixture(), error));
		TS_ASSERT(SoundReader::load(store, "Wind.WAV", sound, error));
		TS_ASSERT_EQUALS(sound.name, "Wind.aud");
		TS_ASSERT(SoundReader::load(store, "wind.mid", sound, error));
		TS_ASSERT_EQUALS(sound.name, "wind.aud");
		TS_ASSERT(SoundReader::load(store, "wind.AUD", sound, error));
		TS_ASSERT_EQUALS(sound.name, "wind.aud");
		for (const char *name : {"", ".wav", "..WAV", "x.ogg", "x", "dir/wind.wav", "a\\b.wav", "\xff.aud"}) {
			TS_ASSERT(!SoundReader::load(store, name, sound, error));
			TS_ASSERT_EQUALS(error.code, "invalid_sound_name");
		}
		TS_ASSERT(!SoundReader::load(store, Common::String("w\0ind.wav", 9), sound, error));
		TS_ASSERT_EQUALS(error.code, "invalid_sound_name");
		TS_ASSERT(!SoundReader::load(store, "absent.wav", sound, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT_EQUALS(error.resource, "absent.aud");
		TS_ASSERT_EQUALS(sound.name, "wind.aud");
	}

	void test_rejects_unexpected_metadata_and_unsupported_codecs() {
		for (uint offset : {0, 4, 8, 16, 20, 24, 28, 30, 32, 36, 40, 42, 44, 48, 52}) {
			ByteBuffer bytes = fixture();
			bytes[offset] ^= 1;
			reject(bytes);
		}
		for (uint32 duration : {0u, 0xbf800000u, 0x7f800000u, 0x7fc00000u}) {
			ByteBuffer bytes = fixture();
			WRITE_LE_UINT32(bytes.data() + 24, duration);
			reject(bytes);
		}
		Store store;
		AmbientSound sound;
		Diagnostic error;
		ByteBuffer bytes = fixture();
		memcpy(bytes.data() + 52, "RIFF", 4);
		TS_ASSERT(store.add(bytes, error));
		TS_ASSERT(!SoundReader::load(store, "wind.wav", sound, error));
		TS_ASSERT_EQUALS(error.code, "unsupported_sound_encoding");
		TS_ASSERT_EQUALS(error.resource, "wind.aud");
	}

	void test_checks_ogg_structure_even_with_fresh_checksums() {
		for (uint offset : {4, 5, 6, 18, 27, 28, 29, 35, 39, 40, 56, 57}) {
			ByteBuffer bytes = fixture();
			byte *first = bytes.data() + 52;
			first[offset] ^= 0x80;
			checksum(first, 58);
			reject(bytes);
		}
		for (uint offset : {14, 18, 27, 29, 36, 44, 45}) {
			ByteBuffer bytes = fixture();
			byte *headers = bytes.data() + 110;
			headers[offset] ^= 1;
			checksum(headers, 53);
			reject(bytes);
		}
		for (uint offset : {5, 6, 14, 18, 28}) {
			ByteBuffer bytes = fixture();
			byte *last = bytes.data() + bytes.size() - 29;
			last[offset] ^= 1;
			checksum(last, 29);
			reject(bytes);
		}
		ByteBuffer bytes = fixture();
		byte *penultimate = bytes.data() + bytes.size() - 58;
		WRITE_LE_UINT32(penultimate + 6, 442);
		checksum(penultimate, 29);
		reject(bytes);
		bytes = fixture();
		bytes.back() ^= 2;
		reject(bytes);
	}

	void test_rejects_truncated_trailing_and_oversized_members() {
		ByteBuffer bytes = fixture();
		for (uint i = 0; i < bytes.size(); ++i)
			reject(ByteBuffer(bytes.data(), i));
		bytes.push_back(0);
		reject(bytes);
		bytes.resize(4 * 1024 * 1024 + 1);
		reject(bytes);
		Store store;
		AmbientSound sound;
		Diagnostic error;
		TS_ASSERT(store.add(bytes, error));
		TS_ASSERT(!SoundReader::load(store, "wind.wav", sound, error));
		TS_ASSERT_EQUALS(error.code, "member_size");
	}

	void testMusicCrossfadeSeeksTheReplacementLoopToTheOutgoingClock() {
		Telltale::SoundPlayback track;
		track.data.duration = 2;
		track.looping = true;
		TS_ASSERT(track.seek(7.25));
		TS_ASSERT_EQUALS(track.position, 1.25f);
		TS_ASSERT_EQUALS(track.seekRevision, 1u);
		TS_ASSERT(!track.seek(-1));
		TS_ASSERT_EQUALS(track.seekRevision, 1u);
		track.advance(1);
		TS_ASSERT_EQUALS(track.position, .25f);
		track.looping = false;
		TS_ASSERT(track.seek(4));
		TS_ASSERT(track.stopped);
		TS_ASSERT_EQUALS(track.position, 2.0f);
	}

	void test_sound_control_can_interrupt_fades_pause_and_resume() {
		Telltale::SoundPlayback track;
		track.data.duration = 2;
		track.looping = true;
		track.fade(2, 0.5f);
		track.advance(1);
		TS_ASSERT_EQUALS(track.volume, 0.75f);
		track.fade(0.5f, 0.01f, Telltale::SoundPlayback::kPause);
		track.advance(3);
		TS_ASSERT(track.paused && !track.stopped);
		TS_ASSERT_EQUALS(track.volume, 0.01f);
		TS_ASSERT_EQUALS(track.position, 1.5f);
		track.advance(0.25f);
		TS_ASSERT_EQUALS(track.position, 1.5f);
		track.resume();
		track.fade(0, 0.5f);
		track.advance(1);
		TS_ASSERT(!track.paused && !track.stopped);
		TS_ASSERT_EQUALS(track.volume, 0.5f);
		TS_ASSERT_EQUALS(track.position, 0.5f);
		track.fade(1, 0, Telltale::SoundPlayback::kStop);
		track.advance(1);
		TS_ASSERT(track.stopped && !track.paused);
		TS_ASSERT_EQUALS(track.position, 1.5f);
	}

	void test_sound_control_zero_duration_pause_and_non_looping_end() {
		Telltale::SoundPlayback track;
		track.data.duration = 2;
		track.fade(0, 0.01f, Telltale::SoundPlayback::kPause);
		TS_ASSERT(track.paused);
		track.advance(1);
		TS_ASSERT_EQUALS(track.position, 0);
		track.resume();
		track.advance(4);
		TS_ASSERT_EQUALS(track.position, 2);
		TS_ASSERT(track.stopped);
	}

	void test_rejects_invalid_playback_parameters_and_reports_unavailable_output() {
		AmbientSound sound;
		Diagnostic error;
		TS_ASSERT(SoundReader::parse(fixture(), sound, error));
		Telltale::AmbientPlayer player(nullptr);
		for (float volume : {-0.5f, 1.5f}) {
			TS_ASSERT(!player.play(sound, volume, 1, true, error));
			TS_ASSERT_EQUALS(error.code, "sound_parameters");
		}
		TS_ASSERT(!player.play(sound, 1, -1, false, error));
		TS_ASSERT_EQUALS(error.code, "sound_parameters");
		TS_ASSERT(!player.play(sound, 1, 0, false, error));
#ifdef USE_VORBIS
		TS_ASSERT_EQUALS(error.code, "sound_mixer");
#else
		TS_ASSERT_EQUALS(error.code, "sound_vorbis_unavailable");
#endif
		player.update(42);
		player.stop();
	}
};
