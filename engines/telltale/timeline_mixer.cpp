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


#include "common/textconsole.h"
#include "telltale/script_scheduler.h"
#include "telltale/timeline_mixer.h"

namespace Telltale {

bool TimelineMixer::mix(const ResourceStore &store, const ScriptScheduler &scheduler, Diagnostic &error) {
	if (!_mixer || !_mixer->isReady()) {
		clear();
		return true;
	}
	const auto &cues = scheduler.activeCues();
	const auto levels = scheduler.audioLevels();
	// Release old handles first. A repeated interval on the same resource is
	// a new occurrence and may start before the previous stream reaches EOF.
	for (auto it = _voices.begin(); it != _voices.end();) {
		bool live = false;
		for (const auto &cue : cues) {
			if (!cue.member.empty() && cue.playback == it->playback && cue.id == it->cue && cue.elapsed >= it->elapsed) {
				live = true;
				break;
			}
		}
		if (!live)
			it = _voices.erase(it);
		else
			++it;
	}
	for (const auto &cue : cues) {
		if (cue.member.empty())
			continue; // Subtitle-only speech.
		auto it = _voices.begin();
		while (it != _voices.end() && (it->playback != cue.playback || it->cue != cue.id))
			++it;
		if (it == _voices.end()) {
			_voices.emplace_back(_mixer, cue.playback, cue.id);
			it = _voices.end();
			--it;
		}
		it->elapsed = cue.elapsed;
		// The mast break layers several full-scale impacts over the score.
		// Reserve headroom on the effects bus without attenuating speech.
		const float level = cue.type == CinematicCue::kMusic ? levels.music :
		                    cue.type == CinematicCue::kSpeech ? levels.voice * (2.f / 3) :
		                    levels.effects * .42f;
		const float gain = cue.gain * level;
		const bool paused = cue.speed == 0 || cue.pitch == 0;
		if (!it->started) {
			if (paused)
				continue;
			it->started = true;
			AmbientSound data;
			if (!SoundReader::load(store, cue.member, data, error))
				return false;
			// A stepped source can hold the final sample before its next reset.
			if (cue.elapsed >= data.duration)
				continue;
			const auto type = cue.type == CinematicCue::kSpeech ? Audio::Mixer::kSpeechSoundType :
			                  cue.type == CinematicCue::kMusic ? Audio::Mixer::kMusicSoundType : Audio::Mixer::kSFXSoundType;
			it->rate = data.rate;
			if (!it->player.play(data, gain, 0, false, error, type, cue.elapsed)) {
				if (error.code != "sound_mixer" && error.code != "sound_vorbis_unavailable" && error.code != "sound_speex_unavailable")
					return false;
				warning("Telltale audio: %s", error.detail.c_str());
				error.clear();
			}
		}
		it->player.apply(gain, paused);
		if (!paused && it->rate) {
			const uint32 rate = uint32(CLIP(it->rate * cue.speed * cue.pitch + .5f, 1.f, 192000.f));
			it->player.setPlayback(int8(cue.pan * 127), rate);
		}
	}
	return true;
}

} // End of namespace Telltale
