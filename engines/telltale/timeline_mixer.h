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


#ifndef TELLTALE_TIMELINE_MIXER_H
#define TELLTALE_TIMELINE_MIXER_H

#include "common/list.h"
#include "telltale/sound.h"

namespace Telltale {

class ScriptScheduler;

class TimelineMixer : private Common::NonCopyable {
public:
	explicit TimelineMixer(Audio::Mixer *mixer) : _mixer(mixer) {}
	bool mix(const ResourceStore &store, const ScriptScheduler &scheduler, Diagnostic &error);
	void clear() { _voices.clear(); }

private:
	struct Voice {
		Voice(Audio::Mixer *mixer, uint32 playbackId, uint32 cueId)
			: playback(playbackId), cue(cueId), player(mixer) {}
		uint32 playback, cue;
		AmbientPlayer player;
		bool started = false;
		float elapsed = 0;
		uint32 rate = 0;
	};
	Common::List<Voice> _voices;
	Audio::Mixer *_mixer;
};

} // End of namespace Telltale

#endif
