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

#ifndef TELLTALE_SOUND_H
#define TELLTALE_SOUND_H

#include "audio/mixer.h"
#include "telltale/diagnostic.h"

namespace Telltale {

class ResourceStore;

struct AmbientSound {
	Common::String name;
	float duration = 0;
	uint32 rate = 44100;
	uint16 channels = 2;
	ByteBuffer ogg;
	ByteBuffer speex; // Voice format, packet offsets and payload
};

// Script time is independent of the mixer. Fades, pauses and one-shot
// completion must also run when the output device is disabled.
struct SoundPlayback {
	enum EndAction { kContinue, kPause, kStop };
	AmbientSound data;
	float position = 0;
	uint32 seekRevision = 0;
	float volume = 1;
	bool looping = false;
	bool paused = false;
	bool stopped = false;

	bool seek(double seconds);
	void advance(float delta);
	void fade(float seconds, float to, EndAction endAction = kContinue);
	void resume();

private:
	float _from = 0, _to = 0, _elapsed = 0, _duration = 0;
	EndAction _endAction = kContinue;
};

class SoundReader {
public:
	static bool load(const ResourceStore &store, const Common::String &name, AmbientSound &out, Diagnostic &error);
	static bool parse(const ByteBuffer &bytes, AmbientSound &out, Diagnostic &error);
};

class AmbientPlayer : private Common::NonCopyable {
public:
	explicit AmbientPlayer(Audio::Mixer *mixer) : _mixer(mixer) {}
	~AmbientPlayer() { stop(); }

	bool play(const AmbientSound &sound, float volume, float fadeSeconds, bool loop, Diagnostic &error,
	          Audio::Mixer::SoundType type = Audio::Mixer::kSFXSoundType, float offset = 0);
	void apply(float volume, bool paused);
	void setPlayback(int8 balance, uint32 rate);
	// Time since the last successful play, in seconds.
	void update(float elapsedSeconds);
	void fadeOut(float start, float duration);
	void stop();

private:
	Audio::Mixer *_mixer;
	Audio::SoundHandle _handle;
	bool _paused = false;
	int8 _balance = 0;
	uint32 _rate = 0;
	float _volume = 0;
	float _fadeSeconds = 0;
	float _fadeOutStart = -1;
	float _fadeOutDuration = 0;
};

} // End of namespace Telltale

#endif
