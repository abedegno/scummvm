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

#include "telltale/sound.h"
#include "telltale/resources.h"
#include "audio/audiostream.h"
#include "common/bitstream.h"
#include "common/crc.h"
#include "common/endian.h"

#ifdef USE_SPEEX
#include "audio/decoders/raw.h"
#include <speex/speex.h>
#endif

#ifdef USE_VORBIS
#include "audio/decoders/vorbis.h"
#include "common/memstream.h"
#endif

#include <float.h>

namespace Telltale {
namespace {

const uint32 kMaxSoundBytes = 4 * 1024 * 1024;
const uint32 kHeaderSize = 52;
const uint32 kVoiceHeaderSize = 25;
const uint32 kMaxVoicePacketSize = 111; // 492 + 352 + 36 bits and a terminator
const uint32 kMaxSeconds = 300;

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

bool validPackets(uint page, const byte *sizes, uint count, const byte *data, uint16 channels, uint32 &rate, bool continued) {
	if (page == 0) {
		if (count != 1 || sizes[0] != 30 || memcmp(data, "\001vorbis", 7) || READ_LE_UINT32(data + 7) != 0 ||
		    data[11] != channels || data[29] != 1)
			return false;
		const uint32 encoded = READ_LE_UINT32(data + 12);
		if (encoded != rate && !(channels == 1 &&
				((rate == 44100 && (encoded == 28000 || encoded == 24000 || encoded == 22000)) ||
				 (rate == 48000 && encoded == 44100))))
			return false;
		rate = encoded;
		const byte small = data[28] & 15;
		const byte large = data[28] >> 4;
		return small >= 6 && small <= large && large <= 13;
	}

	// The header packets finish on the second page. An audio packet can
	// cross a page. Only its first segment carries the packet type bit.
	uint length = 0;
	uint packets = 0;
	for (uint i = 0; i < count; ++i) {
		if (page > 1 && !length && (!continued || packets) && (!sizes[i] || (*data & 1)))
			return false;
		length += sizes[i];
		if (sizes[i] == 255)
			continue;
		if (page == 1 && packets == 0) {
			// Vendor string, no user comments, then the framing bit.
			if (length < 16 || memcmp(data, "\003vorbis", 7) || READ_LE_UINT32(data + 7) != length - 16 ||
			    READ_LE_UINT32(data + length - 5) != 0 || data[length - 1] != 1)
				return false;
		} else if (page == 1) {
			if (length <= 7 || memcmp(data, "\005vorbis", 7))
				return false;
		}
		++packets;
		data += length;
		length = 0;
	}
	return page == 1 ? !length && packets == 2 : packets != 0;
}

bool finiteDuration(float duration) {
	uint32 durationBits;
	memcpy(&durationBits, &duration, sizeof(duration));
	return (durationBits & 0x7f800000u) != 0x7f800000u;
}

bool validateOgg(const byte *data, uint32 size, const AmbientSound &format, Diagnostic &error) {
	const float duration = format.duration;
	uint32 rate = format.rate;
	if (!finiteDuration(duration))
		return fail(error, "sound_duration", "Non-finite sound duration");
	if ((format.channels != 1 && format.channels != 2) || (rate != 44100 && rate != 48000))
		return fail(error, "unsupported_sound_encoding", "Expected mono or stereo Vorbis at 44100 or 48000 Hz");
	if (size > kMaxSoundBytes - kHeaderSize || !(duration > 0 && duration <= kMaxSeconds))
		return fail(error, "sound_size", "Invalid sound length or duration");
	if (size < 4 || memcmp(data, "OggS", 4))
		return fail(error, "unsupported_sound_encoding", "Expected embedded Ogg Vorbis");

	// The wrapper retains the PCM duration before resampling. The Vorbis
	// granule position rounds a fractional final sample up at the encoded rate.
	const uint64 sourceSamples = uint64(double(duration) * rate + 0.5);
	if (!sourceSamples || float(sourceSamples) / rate != duration)
		return fail(error, "sound_duration", "Invalid source sample duration");

	const Common::CRCNormal<uint32> crc(0x04c11db7, 0, 0);
	uint32 serial = 0;
	uint64 previous = 0;
	bool continued = false;
	for (uint page = 0; size; ++page) {
		if (size < 27 || !data[26] || size < 27u + data[26])
			return fail(error, "sound_page", "Missing Ogg page header or segment table");
		const byte count = data[26];
		const byte *sizes = data + 27;
		uint length = 27 + count;
		for (uint i = 0; i < count; ++i)
			length += sizes[i];
		if (length > size)
			return fail(error, "sound_page", "Truncated Ogg page");

		if (!page)
			serial = READ_LE_UINT32(data + 14);
		const bool last = length == size;
		const byte flags = (page == 0 ? 2 : 0) | (last ? 4 : 0) | (continued ? 1 : 0);
		if (memcmp(data, "OggS", 4) || data[4] != 0 || data[5] != flags ||
		    READ_LE_UINT32(data + 14) != serial || READ_LE_UINT32(data + 18) != page)
			return fail(error, "sound_page", "Expected one ordered Ogg stream");

		uint32 checksum = 0;
		for (uint i = 0; i < length; ++i)
			checksum = crc.processByte(i >= 22 && i < 26 ? 0 : data[i], checksum);
		if (READ_LE_UINT32(data + 22) != checksum)
			return fail(error, "sound_checksum", "Ogg page checksum mismatch");
		if (!validPackets(page, sizes, count, sizes + count, format.channels, rate, continued))
			return fail(error, "unsupported_sound_encoding", "Expected Vorbis packets matching the sound format");
		continued = sizes[count - 1] == 255;
		if (last && continued)
			return fail(error, "sound_page", "Unfinished audio packet at end of stream");

		const uint64 samples = READ_LE_UINT64(data + 6);
		if ((page < 2 ? samples != 0 : samples <= previous) || samples > rate * kMaxSeconds ||
		    (last && samples != (sourceSamples * rate + format.rate - 1) / format.rate))
			return fail(error, "sound_duration", "Ogg sample count disagrees with sound metadata");
		previous = samples;
		data += length;
		size -= length;
	}
	return true;
}

bool validVoiceFrame(const byte *data, uint32 size, uint32 bands) {
	// Speex frame lengths in bits, including each layer's mode prefix.
	static const uint16 baseBits[] = {0, 43, 119, 160, 220, 300, 364, 492, 79};
	static const uint16 bandBits[] = {4, 36, 112, 192, 352};
	Common::BitStreamMemoryStream input(data, size);
	Common::BitStreamMemory8MSB bits(input);
	const uint base = bits.peekBits(5);
	if (!base || base >= ARRAYSIZE(baseBits) || baseBits[base] > bits.size())
		return false;
	bits.skip(baseBits[base]);
	for (uint i = 0; i < bands; ++i) {
		const uint mode = bits.peekBits(4);
		if (mode < 8 || mode >= 8 + ARRAYSIZE(bandBits) || (i && mode > 9) ||
		    bandBits[mode - 8] > bits.size() - bits.pos())
			return false;
		bits.skip(bandBits[mode - 8]);
	}
	// The remaining 1 to 8 bits are zero at both ends and ones in between.
	const uint left = bits.size() - bits.pos();
	return left && left <= 8 && bits.getBits(left) == (((1u << (left - 1)) - 1) & ~1u);
}

struct VoicePackets {
	const byte *offsets;
	const byte *payload;
	uint32 size;
	uint32 count;
	uint32 samples;

	uint32 offset(uint32 index) const {
		return index == count ? size : READ_LE_UINT32(offsets + index * 4);
	}

	bool read(const byte *data, uint32 length, const AmbientSound &sound, Diagnostic &error) {
		if (length < 20 || length > kMaxSoundBytes - kVoiceHeaderSize)
			return fail(error, "sound_size", "Invalid Speex resource size");
		size = READ_LE_UINT32(data);
		const uint32 frame = READ_LE_UINT32(data + 4);
		const uint32 rate = READ_LE_UINT32(data + 8);
		const uint32 bands = READ_LE_UINT32(data + 12);
		count = READ_LE_UINT32(data + 16);
		if (sound.channels != 1 || sound.rate != rate || (rate != 16000 && rate != 32000) ||
		    frame != rate / 50 || bands != rate / 16000)
			return fail(error, "unsupported_sound_encoding", "Expected mono wideband or ultra-wideband Speex");
		if (count < 2 || count > (length - 20) / 4 || size != length - 20 - count * 4)
			return fail(error, "sound_size", "Invalid Speex packet table or payload size");
		if (!finiteDuration(sound.duration) || !(sound.duration > 0 && sound.duration <= kMaxSeconds))
			return fail(error, "sound_duration", "Invalid Speex duration");

		// The first packet is a comment. The remaining 20 ms frames include
		// codec delay and end padding, absent from the wrapper's millisecond time.
		const uint32 ms = uint32(double(sound.duration) * 1000 + 0.5);
		const int32 extra = int32((count - 1) * 20) - int32(ms);
		if (float(double(ms) / 1000.0) != sound.duration ||
		    (bands == 2 ? (extra < 32 || extra > 52) : (extra < 56 || extra > 63)))
			return fail(error, "sound_duration", "Speex frame count disagrees with sound metadata");
		samples = ms * (rate / 1000);
		offsets = data + 20;
		payload = offsets + count * 4;
		if (offset(0) != 0)
			return fail(error, "sound_packet", "Missing start of Speex packet data");
		for (uint32 i = 0; i < count; ++i) {
			const uint32 start = offset(i);
			const uint32 end = offset(i + 1);
			if (end <= start || end > size)
				return fail(error, "sound_packet", "Invalid Speex packet offset");
			if (!i) {
				const char prefix[] = "Encoded with Speex ";
				if (end < sizeof(prefix) + 8 || READ_LE_UINT32(payload) != end - 8 ||
				    memcmp(payload + 4, prefix, sizeof(prefix) - 1) || READ_LE_UINT32(payload + end - 4))
					return fail(error, "unsupported_sound_encoding", "Expected a Speex vendor comment");
			} else if (end - start > kMaxVoicePacketSize || !validVoiceFrame(payload + start, end - start, bands)) {
				return fail(error, "sound_packet", "Invalid Speex frame");
			}
		}
		return true;
	}
};

#ifdef USE_SPEEX
Audio::SeekableAudioStream *decodeVoice(const VoicePackets &packets, uint32 rate) {
	const SpeexMode *mode = speex_lib_get_mode(rate == 32000 ? SPEEX_MODEID_UWB : SPEEX_MODEID_WB);
	void *state = mode ? speex_decoder_init(mode) : nullptr;
	if (!state)
		return nullptr;

	// Decode in order to preserve the predictor state across seeks and loops.
	const uint32 frame = rate / 50;
	const uint32 total = frame * (packets.count - 1);
	int frameSize = 0;
	int delay = 0;
	if (speex_decoder_ctl(state, SPEEX_GET_FRAME_SIZE, &frameSize) || frameSize != int(frame) ||
	    speex_decoder_ctl(state, SPEEX_GET_LOOKAHEAD, &delay) || delay < 0 || uint32(delay) > total - packets.samples) {
		speex_decoder_destroy(state);
		return nullptr;
	}

	spx_int16_t *pcm = (spx_int16_t *)malloc(total * sizeof(*pcm));
	SpeexBits bits;
	byte packet[kMaxVoicePacketSize];
	speex_bits_init_buffer(&bits, packet, sizeof(packet));
	bool ok = pcm != nullptr;
	for (uint32 i = 1; ok && i < packets.count; ++i) {
		const uint32 start = packets.offset(i);
		const uint32 length = packets.offset(i + 1) - start;
		speex_bits_read_from(&bits, (const char *)packets.payload + start, length);
		ok = !speex_decode_int(state, &bits, pcm + (i - 1) * frame);
		const int left = speex_bits_remaining(&bits);
		ok = ok && left > 0 && left <= 8;
	}
	speex_bits_destroy(&bits);
	speex_decoder_destroy(state);
	if (!ok) {
		free(pcm);
		return nullptr;
	}

	const uint32 bytes = packets.samples * sizeof(*pcm);
	memmove(pcm, pcm + delay, bytes);
	byte flags = Audio::FLAG_16BITS;
#ifdef SCUMM_LITTLE_ENDIAN
	flags |= Audio::FLAG_LITTLE_ENDIAN;
#endif
	return Audio::makeRawStream((byte *)pcm, bytes, rate, flags, DisposeAfterUse::YES);
}
#endif

byte channelVolume(float volume) {
	return byte(volume * Audio::Mixer::kMaxChannelVolume + 0.5f);
}

} // End of anonymous namespace

bool SoundReader::parse(const ByteBuffer &bytes, AmbientSound &out, Diagnostic &error) {
	error.clear();
	if (bytes.size() < kHeaderSize || bytes.size() > kMaxSoundBytes)
		return fail(error, "sound_size", "Invalid sound resource size");
	const byte *data = bytes.data();
	if (memcmp(data, "ERTM", 4) || READ_LE_UINT32(data + 4) != 1)
		return fail(error, "unsupported_sound", "Expected a single sound descriptor");
	AmbientSound sound;
	if (READ_LE_UINT64(data + 8) == 0x338e4bad4d941f67ULL) {
		if (READ_LE_UINT32(data + 16) != 0x9edaa6b3 || data[20] != '0')
			return fail(error, "unsupported_sound", "Unsupported voice descriptor");
		sound.duration = READ_LE_FLOAT32(data + 21);
		sound.channels = 1;
		sound.rate = READ_LE_UINT32(data + 33);
		VoicePackets packets;
		if (!packets.read(data + kVoiceHeaderSize, bytes.size() - kVoiceHeaderSize, sound, error))
			return false;
		sound.speex = ByteBuffer(data + kVoiceHeaderSize, bytes.size() - kVoiceHeaderSize);
		out = Common::move(sound);
		return true;
	}
	if (READ_LE_UINT64(data + 8) != 0xcc77a061ebc3abedULL || READ_LE_UINT32(data + 16) != 0x4b1f0026 ||
	    READ_LE_UINT32(data + 20) != 0 || READ_LE_UINT64(data + 44) != 0)
		return fail(error, "unsupported_sound", "Expected the Chapter One sound descriptor");
	sound.channels = READ_LE_UINT16(data + 28);
	sound.rate = READ_LE_UINT32(data + 32);
	const uint32 frameSize = 2 * sound.channels;
	if (READ_LE_UINT16(data + 30) != 16 || READ_LE_UINT32(data + 36) != sound.rate * frameSize ||
	    READ_LE_UINT16(data + 40) != frameSize || READ_LE_UINT16(data + 42) != 1)
		return fail(error, "unsupported_sound_encoding", "Inconsistent 16-bit sound format");

	sound.duration = READ_LE_FLOAT32(data + 24);
	if (!validateOgg(data + kHeaderSize, bytes.size() - kHeaderSize, sound, error))
		return false;
	sound.ogg = ByteBuffer(data + kHeaderSize, bytes.size() - kHeaderSize);
	out = Common::move(sound);
	return true;
}

bool SoundReader::load(const ResourceStore &store, const Common::String &name, AmbientSound &out, Diagnostic &error) {
	error.clear();
	const bool voice = name.hasSuffixIgnoreCase(".vox");
	if (name.size() <= 4 || name.size() > 255 || !Internal::isAsciiResourceName(name) ||
	    !(voice || name.hasSuffixIgnoreCase(".wav") || name.hasSuffixIgnoreCase(".aud") || name.hasSuffixIgnoreCase(".mid")) ||
	    !Internal::isFlatResourceName(name.substr(0, name.size() - 4))) {
		error.resource = name;
		return fail(error, "invalid_sound_name", "Expected a flat .wav, .mid, .aud or .vox name");
	}

	const Common::String member = name.substr(0, name.size() - 4) + (voice ? ".vox" : ".aud");
	ByteBuffer bytes;
	Common::String archive;
	if (!store.read(Common::Path(member), bytes, archive, error, kMaxSoundBytes))
		return false;
	AmbientSound sound;
	if (!parse(bytes, sound, error)) {
		error.resource = member;
		return false;
	}
	if (voice ? sound.speex.empty() : sound.ogg.empty()) {
		error.resource = member;
		return fail(error, "unsupported_sound_encoding", "Sound descriptor does not match the member extension");
	}
	sound.name = member;
	out = Common::move(sound);
	return true;
}

bool SoundPlayback::seek(double seconds) {
	if (stopped || !(seconds >= 0 && seconds <= FLT_MAX && data.duration > 0))
		return false;
	// A crossfade transfers the outgoing loop clock to a new sound.
	// The two recordings can have different lengths.
	position = looping ? fmod(seconds, data.duration) : MIN(float(seconds), data.duration);
	if (position >= data.duration) {
		if (looping)
			position = 0;
		else
			stopped = true;
	}
	++seekRevision;
	return true;
}

void SoundPlayback::advance(float delta) {
	if (stopped || paused)
		return;
	if (_duration > 0 || _endAction != kContinue) {
		const float remain = _duration - _elapsed;
		if (delta >= remain) {
			volume = _to;
			if (_endAction != kContinue)
				delta = remain;
			stopped = _endAction == kStop;
			paused = _endAction == kPause;
			_endAction = kContinue;
			_duration = 0;
		} else {
			_elapsed += delta;
			volume = _from + (_to - _from) * (_elapsed / _duration);
		}
	}
	if (looping && data.duration > 0) {
		position = fmod(double(position) + delta, data.duration);
	} else if (delta >= data.duration - position) {
		position = data.duration;
		stopped = true;
		paused = false;
	} else {
		position += delta;
	}
}

void SoundPlayback::fade(float seconds, float to, EndAction endAction) {
	_from = volume;
	_to = to;
	_elapsed = 0;
	_duration = seconds;
	_endAction = endAction;
	if (!seconds) {
		volume = to;
		paused = endAction == kPause || (paused && endAction == kContinue);
		stopped |= endAction == kStop;
		_endAction = kContinue;
	}
}

void SoundPlayback::resume() {
	paused = false;
	_endAction = kContinue;
	_duration = 0;
}

bool AmbientPlayer::play(const AmbientSound &sound, float volume, float fadeSeconds, bool loop, Diagnostic &error,
                         Audio::Mixer::SoundType type, float offset) {
	error.clear();
	error.resource = sound.name;
	if (!(volume >= 0 && volume <= 1 && fadeSeconds >= 0 && fadeSeconds <= FLT_MAX && offset >= 0 && offset < sound.duration))
		return fail(error, "sound_parameters", "Invalid sound volume or fade duration");
	const bool voice = !sound.speex.empty();
#ifndef USE_SPEEX
	if (voice)
		return fail(error, "sound_speex_unavailable", "This build has no Speex decoder");
#endif
#ifndef USE_VORBIS
	if (!voice)
		return fail(error, "sound_vorbis_unavailable", "This build has no Vorbis decoder");
#endif
	if (!_mixer || !_mixer->isReady())
		return fail(error, "sound_mixer", "Audio mixer is unavailable");

	// The mixer can outlive the caller's copy of the sound.
	Audio::SeekableAudioStream *decoder = nullptr;
	if (voice) {
#ifdef USE_SPEEX
		if (!sound.ogg.empty())
			return fail(error, "unsupported_sound_encoding", "Ambiguous sound payload");
		VoicePackets packets;
		if (!packets.read(sound.speex.data(), sound.speex.size(), sound, error))
			return false;
		decoder = decodeVoice(packets, sound.rate);
#endif
	} else {
#ifdef USE_VORBIS
		if (!validateOgg(sound.ogg.data(), sound.ogg.size(), sound, error))
			return false;
		Common::MemoryReadStream source(sound.ogg.data(), sound.ogg.size());
		decoder = Audio::makeVorbisStream(source.readStream(sound.ogg.size()), DisposeAfterUse::YES);
#endif
	}
	if (!decoder)
		return fail(error, "sound_decode", voice ? "Could not decode Speex data" : "Could not open Vorbis data");
	uint32 start = uint32(offset * 1000);
	// A float immediately below the voice duration can round up to EOF.
	if (voice && start && start == uint32(decoder->getLength().msecs()))
		--start;
	if (offset > 0 && !decoder->seek(start)) {
		delete decoder;
		return fail(error, "sound_seek", "Could not seek to the sound start time");
	}
	Audio::AudioStream *stream = decoder;
	if (loop)
		stream = new Audio::LoopingAudioStream(decoder, 0, DisposeAfterUse::YES, false);
	if (stream->endOfStream()) {
		delete stream;
		return fail(error, "sound_decode", "Could not rewind sound data");
	}

	Audio::SoundHandle handle;
	_mixer->playStream(type, &handle, stream, -1, fadeSeconds > 0 ? 0 : channelVolume(volume));
	if (!_mixer->isSoundHandleActive(handle))
		return fail(error, "sound_mixer", "Could not start sound channel");
	stop();
	_handle = handle;
	_rate = sound.rate;
	_balance = 0;
	_volume = volume;
	_fadeSeconds = fadeSeconds;
	error.clear();
	return true;
}

void AmbientPlayer::apply(float volume, bool paused) {
	if (_handle == Audio::SoundHandle())
		return;
	if (volume != _volume) {
		_volume = volume;
		_mixer->setChannelVolume(_handle, channelVolume(CLIP(volume, 0.0f, 1.0f)));
	}
	if (_paused != paused) {
		_paused = paused;
		_mixer->pauseHandle(_handle, paused);
	}
}

void AmbientPlayer::setPlayback(int8 balance, uint32 rate) {
	if (_handle == Audio::SoundHandle() || !rate)
		return;
	if (_balance != balance) {
		_balance = balance;
		_mixer->setChannelBalance(_handle, balance);
	}
	if (_rate != rate) {
		_rate = rate;
		_mixer->setChannelRate(_handle, rate);
	}
}

void AmbientPlayer::fadeOut(float start, float duration) {
	if (_handle == Audio::SoundHandle() || !(start >= 0 && start <= FLT_MAX && duration >= 0 && duration <= FLT_MAX))
		return;
	_fadeOutStart = start;
	_fadeOutDuration = duration;
}

void AmbientPlayer::update(float elapsedSeconds) {
	if ((_fadeSeconds == 0 && _fadeOutStart < 0) || !(elapsedSeconds >= 0 && elapsedSeconds <= FLT_MAX))
		return;
	const bool fadingOut = _fadeOutStart >= 0 && elapsedSeconds >= _fadeOutStart;
	const float timeIn = fadingOut ? _fadeOutStart : elapsedSeconds;
	float fraction = timeIn >= _fadeSeconds ? 1 : timeIn / _fadeSeconds;
	if (fadingOut) {
		if (elapsedSeconds - _fadeOutStart >= _fadeOutDuration) {
			stop();
			return;
		}
		fraction *= 1 - (elapsedSeconds - _fadeOutStart) / _fadeOutDuration;
	}
	_mixer->setChannelVolume(_handle, channelVolume(_volume * fraction));
	if (elapsedSeconds >= _fadeSeconds && !fadingOut)
		_fadeSeconds = 0;
}

void AmbientPlayer::stop() {
	if (_handle != Audio::SoundHandle())
		_mixer->stopHandle(_handle);
	_handle = Audio::SoundHandle();
	_paused = false;
	_fadeSeconds = 0;
	_fadeOutStart = -1;
	_fadeOutDuration = 0;
}

} // End of namespace Telltale
