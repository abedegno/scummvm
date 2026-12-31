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


#ifndef TELLTALE_OPENING_RUN_H
#define TELLTALE_OPENING_RUN_H

#include "audio/mixer_intern.h"
#include "common/events.h"
#include "common/formats/json.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "telltale/game.h"

namespace Graphics { struct Surface; }

namespace Telltale {

// A test route starts at the first settled frame after the opening.
// Pointer events carry only screen coordinates. Picking happens in playGame.
class OpeningRoute {
public:
	struct Step {
		uint frame = 0;
		Common::Event event;
		Common::String snapshot;
	};

	bool read(Common::SeekableReadStream &input);
	const Common::Array<Step> &steps() const { return _steps; }

private:
	Common::Array<Step> _steps;
};

// Optional reference adapter. The clock, events and destination of the mixer
// are substituted. Input handling, scripts, drawing and mixing use playGame.
class OpeningRun : private Common::NonCopyable {
public:
	static Common::JSONValue makeUIObservation(const Common::Array<Common::String> &scenes, bool cursorVisible);
	static bool hasActiveWorld(const Common::Array<ScriptScheduler::SceneRegistration> &scenes);
	static Common::Array<Common::String> visibleUIScenes(const Common::Array<ScriptScheduler::SceneRegistration> &scenes);
	bool begin(const Common::Path &report, const Common::String &run, bool record, const Common::Path &route, Diagnostic &error);
	Audio::Mixer *mixer() { return &_mixer; }
	float gameTime() const { return _origin + (_frame - _base) / 60.0f; }
	void restored(float time);
	bool event(Common::Event &event);
	bool receipt(const InputEvent &event, const GameSession &game, Diagnostic &error);
	bool draw(uint32 subtitle) const;
	bool advance(GameSession &game, const Graphics::Surface &output, Diagnostic &error, uint32 subtitle = 0);
	bool done() const { return _done; }

private:
	bool write(const char *type, Common::JSONObject &row, const GameSession &game, Diagnostic &error);
	bool snapshot(const char *id, GameSession &game, Diagnostic &error);
	bool media(const Graphics::Surface &output, Diagnostic &error);
	class CaptureMixer : public Audio::MixerImpl {
	public:
		CaptureMixer() : Audio::MixerImpl(48000) {}
		void playStream(SoundType type, Audio::SoundHandle *handle, Audio::AudioStream *stream, int id,
		                byte volume, int8 balance, DisposeAfterUse::Flag dispose, bool permanent, bool reverse) override;
		uint speech = 0, music = 0, effects = 0;
	};
	OpeningRoute _route;
	uint _next = 0, _base = 0;
	float _origin = 0;
	CaptureMixer _mixer;
	Common::ScopedPtr<Common::SeekableWriteStream> _report, _video, _audio;
	Common::String _id;
	uint _frame = 0, _ready = 0, _generation = 0, _captures = 0;
	uint _peak = 0, _clipped = 0;
	uint32 _lastSubtitle = 0, _subtitles = 0, _subtitleFrames = 0;
	double _energy = 0;
	bool _injected = false, _done = false, _complete = false;
};

} // End of namespace Telltale

#endif
