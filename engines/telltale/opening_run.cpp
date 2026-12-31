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


#include "common/fs.h"
#include "common/tokenizer.h"
#include "graphics/surface.h"
#include "telltale/agent_pose.h"
#include "telltale/display.h"
#include "telltale/observation.h"
#include "telltale/opening_run.h"

namespace Telltale {
namespace {

using Common::JSONArray;
using Common::JSONObject;
using Common::JSONValue;

// Measured from the first settled control frame. Keep an uninterrupted
// stretch of navigation and another with the inventory fully open.
const uint kInspectShip = 636;
const uint kOpenTray = kInspectShip + 92;
const uint kInspectTray = kOpenTray + 128;
const uint kCloseTray = kInspectTray + 344;
const uint kInspectClosed = kCloseTray + 60;

const uint kMaxRouteFrame = 60 * 3600;

bool decimal(const Common::String &text, uint limit, uint &out) {
	out = 0;
	if (text.empty())
		return false;
	for (char c : text) {
		if (c < '0' || c > '9')
			return false;
		out = 10 * out + (c - '0');
		if (out > limit)
			return false;
	}
	return true;
}

bool fail(Diagnostic &error, const char *reason) {
	error.code = "opening.adapter";
	error.resource = "ScummVM opening run";
	error.detail = reason;
	return false;
}

JSONValue *number(int n) {
	return new JSONValue((long long)n);
}

} // End of anonymous namespace

void OpeningRun::CaptureMixer::playStream(SoundType type, Audio::SoundHandle *handle, Audio::AudioStream *stream,
                                         int id, byte volume, int8 balance, DisposeAfterUse::Flag dispose,
                                         bool permanent, bool reverse) {
	Audio::MixerImpl::playStream(type, handle, stream, id, volume, balance, dispose, permanent, reverse);
	if (!handle || !isSoundHandleActive(*handle))
		return;
	switch (type) {
	case kSpeechSoundType: ++speech; break;
	case kMusicSoundType: ++music; break;
	case kSFXSoundType: ++effects; break;
	default: break;
	}
}

bool OpeningRoute::read(Common::SeekableReadStream &input) {
	if (input.size() <= 0 || input.size() > 256 * 1024)
		return false;
	Common::Array<Step> steps;
	while (input.pos() < input.size()) {
		Common::StringTokenizer fields(input.readLine());
		Step step;
		if (input.err() || steps.size() >= 4096 || !decimal(fields.nextToken(), kMaxRouteFrame, step.frame) ||
		    (!steps.empty() && step.frame <= steps.back().frame))
			return false;
		const Common::String op = fields.nextToken();
		if (op == "inspect") {
			step.snapshot = fields.nextToken();
			if (step.snapshot.empty() || step.snapshot.size() > 64 || !Internal::isAsciiResourceName(step.snapshot))
				return false;
		} else if (op == "down" || op == "up") {
			const Common::String key = fields.nextToken();
			step.event.type = op == "down" ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP;
			if (key == "tab")
				step.event.kbd.keycode = Common::KEYCODE_TAB;
			else if (key == "escape")
				step.event.kbd.keycode = Common::KEYCODE_ESCAPE;
			else if (key == "f7" || key == "f8")
				step.event.kbd.keycode = key == "f7" ? Common::KEYCODE_F7 : Common::KEYCODE_F8;
			else if (key.size() == 1 && key[0] >= 'a' && key[0] <= 'z')
				step.event.kbd.keycode = Common::KeyCode(Common::KEYCODE_a + key[0] - 'a');
			else
				return false;
		} else if (op == "move" || op == "press" || op == "release" ||
		           op == "right-press" || op == "right-release") {
			uint x, y;
			if (!decimal(fields.nextToken(), kScreenWidth - 1, x) || !decimal(fields.nextToken(), kScreenHeight - 1, y))
				return false;
			step.event.type = op == "move" ? Common::EVENT_MOUSEMOVE :
			                  op == "press" ? Common::EVENT_LBUTTONDOWN :
			                  op == "release" ? Common::EVENT_LBUTTONUP :
			                  op == "right-press" ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP;
			step.event.mouse = Common::Point(x, y);
		} else {
			return false;
		}
		if (!fields.empty())
			return false;
		steps.push_back(Common::move(step));
	}
	if (steps.empty() || steps.back().snapshot.empty())
		return false;
	_steps = Common::move(steps);
	return true;
}

void OpeningRun::restored(float time) {
	_origin = time;
	_base = _frame;
	// A startup checkpoint has already run the opening. The first
	// environment owns the route and will announce readiness as usual.
	if (!_frame && !_route.steps().empty())
		_complete = true;
}

bool OpeningRun::begin(const Common::Path &report, const Common::String &run, bool record,
                       const Common::Path &route, Diagnostic &error) {
	if (report.empty() || run.size() != 32)
		return fail(error, "Invalid report path or run identifier");
	for (char c : run)
		if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f'))
			return fail(error, "Invalid run identifier");
	if (!route.empty()) {
		Common::ScopedPtr<Common::SeekableReadStream> input(Common::FSNode(route).createReadStream());
		if (record || !input || !_route.read(*input))
			return fail(error, "A timed input route requires a valid file and state-only mode");
	}
	_id = run;
	_report.reset(Common::FSNode(report).createExclusiveWriteStream());
	if (!_report)
		return fail(error, "Cannot create opening report");
	if (record) {
		_video.reset(Common::FSNode(report.append(".rgba")).createExclusiveWriteStream());
		_audio.reset(Common::FSNode(report.append(".pcm")).createExclusiveWriteStream());
		if (!_video || !_audio)
			return fail(error, "Cannot create private media streams");
	}
	_mixer.setReady(true);
	return true;
}

bool OpeningRun::event(Common::Event &event) {
	if (_injected)
		return false;
	_injected = true;
	// Aim at the visible New Game and confirmation controls. Let picking
	// determine which actor, if any, actually receives the button.
	if (!_complete && ((_frame >= 680 && _frame <= 682) || (_frame >= 856 && _frame <= 858))) {
		const bool confirm = _frame >= 856;
		const uint phase = _frame - (confirm ? 856 : 680);
		event.mouse = confirm ? Common::Point(414, 498) : Common::Point(284, 245);
		event.type = phase == 0 ? Common::EVENT_MOUSEMOVE : phase == 1 ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
		return true;
	}
	if (_ready && _frame >= _ready) {
		const uint elapsed = _frame - _ready;
		if (_next < _route.steps().size()) {
			const auto &step = _route.steps()[_next];
			if (step.frame != elapsed || !step.snapshot.empty())
				return false;
			event = step.event;
			return true;
		}
		// Publish the inventory key 1.53 game seconds after inspection.
		if (elapsed == kOpenTray || elapsed == kOpenTray + 1 ||
		    elapsed == kCloseTray || elapsed == kCloseTray + 1) {
			event.type = (elapsed & 1) ? Common::EVENT_KEYUP : Common::EVENT_KEYDOWN;
			event.kbd.keycode = Common::KEYCODE_TAB;
			return true;
		}
	}
	return false;
}

bool OpeningRun::draw(uint32 subtitle) const {
	// Record at 15 Hz from the same 60 Hz simulation. Without media, also
	// draw immediately before clicks, at state inspections and in transitions.
	if (_video)
		return _frame % 4 == 0;
	if (_frame % 60 == 0 || _frame == 680 || _frame == 856 || (!_complete && subtitle && subtitle != _lastSubtitle))
		return true;
	if (!_ready || _frame < _ready)
		return false;
	const uint elapsed = _frame - _ready;
	if (_next < _route.steps().size()) {
		const uint frame = _route.steps()[_next].frame;
		return frame == elapsed || frame == elapsed + 1;
	}
	return elapsed == kInspectShip || elapsed == kInspectTray || elapsed == kInspectClosed ||
	       (elapsed % 4 == 0 && ((elapsed >= kOpenTray && elapsed <= kOpenTray + 60) ||
	                             (elapsed >= kCloseTray && elapsed <= kInspectClosed)));
}

bool OpeningRun::write(const char *type, JSONObject &row, const GameSession &game, Diagnostic &error) {
	row["type"] = new JSONValue(type);
	row["run_id"] = new JSONValue(_id);
	row["generation"] = number(game.generation());
	row["frame"] = number(_frame);
	Common::String text = JSONValue(row).stringify() + "\n";
	if (_report->write(text.c_str(), text.size()) != text.size() || _report->err())
		return fail(error, "Cannot write opening report");
	return true;
}

bool OpeningRun::receipt(const InputEvent &event, const GameSession &game, Diagnostic &error) {
	JSONObject row;
	row["code"] = number(event.code);
	row["phase"] = number(event.phase);
	row["agent"] = new JSONValue(event.agent);
	row["x"] = number(game.mouseX());
	row["y"] = number(game.mouseY());
	return write("input", row, game, error);
}

Common::JSONValue OpeningRun::makeUIObservation(const Common::Array<Common::String> &names, bool cursorVisible) {
	JSONObject values;
	JSONArray scenes;
	bool credits = false, menu = false;
	for (const auto &name : names) {
		scenes.push_back(new JSONValue(name));
		credits = credits || name.equalsIgnoreCase("ui_credits") || name.equalsIgnoreCase("ui_creditstext");
		menu = menu || name.equalsIgnoreCase("ui_menu");
	}
	values["mode"] = new JSONValue("ui");
	values["ui_scenes"] = new JSONValue(scenes);
	values["cursor_visible"] = new JSONValue(cursorVisible);
	values["ui_label"] = new JSONValue(credits ? "credits" : menu ? "menu" : "ui");
	return JSONValue(values);
}

bool OpeningRun::hasActiveWorld(const Common::Array<ScriptScheduler::SceneRegistration> &scenes) {
	for (const auto &scene : scenes)
		if (scene.active && scene.world)
			return true;
	return false;
}

Common::Array<Common::String> OpeningRun::visibleUIScenes(const Common::Array<ScriptScheduler::SceneRegistration> &scenes) {
	Common::Array<Common::String> names;
	for (const auto &scene : scenes)
		if (scene.active && !scene.hidden && scene.name.hasPrefix("ui_"))
			names.push_back(scene.name);
	return names;
}

bool OpeningRun::snapshot(const char *id, GameSession &game, Diagnostic &error) {
	const auto &scheduler = game.scheduler();
	const Common::Array<Common::String> uiScenes = visibleUIScenes(scheduler.scenes());
	const bool worldActive = hasActiveWorld(scheduler.scenes());
	if (!worldActive) {
		JSONValue values = makeUIObservation(uiScenes, !scheduler.cursorHidden());
		JSONObject row;
		row["id"] = new JSONValue(id);
		row["observed"] = new JSONValue(values);
		row["checkpoint_revision"] = number(game.checkpointRevision());
		row["game_time"] = new JSONValue(double(game.history().duration()));
		row["unsupported"] = new JSONValue(JSONArray());
		return write("snapshot", row, game, error);
	}
	GameObservation state;
	if (!game.observe(state, error))
		return false;
	JSONObject values;
	values["scene"] = new JSONValue(state.scene);
	values["mode"] = new JSONValue(state.mode);
	values["script"] = new JSONValue(state.script);
	values["camera"] = new JSONValue(state.camera);
	values["scene_dialog"] = new JSONValue(state.sceneDialog);
	values["act"] = number(state.act);
	values["inventory_enabled"] = new JSONValue(state.inventoryEnabled);
	values["inventory_open"] = new JSONValue(state.inventoryOpen);
	values["entered_prologue"] = new JSONValue(state.enteredPrologue);
	values["entered_beach"] = new JSONValue(state.enteredBeach);
	values["entered_dock"] = new JSONValue(state.enteredDock);
	values["opening_complete"] = new JSONValue(_complete);
	values["last_music_cue"] = new JSONValue(state.music);
	values["last_ambient_cue"] = new JSONValue(state.ambient);
	JSONArray ui;
	for (const auto &name : uiScenes)
		ui.push_back(new JSONValue(name));
	values["ui_scenes"] = new JSONValue(ui);
	values["cursor_visible"] = new JSONValue(!scheduler.cursorHidden());
	JSONArray items;
	for (const auto &item : state.inventory)
		items.push_back(new JSONValue(item));
	values["inventory"] = new JSONValue(items);
	JSONObject row;
	if (!_route.steps().empty()) {
		for (uint s = 0; s < scheduler.scenes().size(); ++s) {
			const auto &scene = scheduler.scenes()[s];
			if (!scene.active || !scene.world || !scene.name.equalsIgnoreCase(state.scene))
				continue;
			for (uint a = 0; a < scene.definition.agents.size(); ++a) {
				if (!scene.definition.agents[a].name.equalsIgnoreCase("Guybrush"))
					continue;
				AgentPose pose;
				if (!scheduler.worldPose(s, a, pose, error))
					return false;
				JSONArray position;
				for (float v : {pose.position.x(), pose.position.y(), pose.position.z()})
					position.push_back(new JSONValue(double(v)));
				row["position"] = new JSONValue(position);
				break;
			}
		}
		row["checkpoint_revision"] = number(game.checkpointRevision());
		row["game_time"] = new JSONValue(double(game.history().duration()));
		row["speech"] = number(_mixer.speech);
		row["effects"] = number(_mixer.effects);
		row["music"] = number(_mixer.music);
	}
	row["id"] = new JSONValue(id);
	row["observed"] = new JSONValue(values);
	row["unsupported"] = new JSONValue(JSONArray());
	return write("snapshot", row, game, error);
}

bool OpeningRun::media(const Graphics::Surface &output, Diagnostic &error) {
	// One tick at 48000 Hz, interleaved stereo. Drive the private mixer
	// even on a state-only run so audio errors and stopped cues are visible.
	int16 samples[800 * 2] = {};
	_mixer.mixCallback((byte *)samples, sizeof(samples));
	for (int sample : samples) {
		_peak = MAX(_peak, uint(ABS(sample)));
		if (sample == -32768 || sample == 32767)
			++_clipped;
		if (_ready && _frame >= _ready)
			_energy += double(sample) * sample;
	}
	if (!_audio)
		return true;
#ifdef SCUMM_BIG_ENDIAN
	for (int16 &v : samples)
		v = TO_LE_16(v);
#endif
	if (_audio->write(samples, sizeof(samples)) != sizeof(samples))
		return fail(error, "Cannot write mixer capture");
	if (_frame % 4 == 0) {
		if (output.w != kScreenWidth || output.h != kScreenHeight ||
		    output.format != Graphics::PixelFormat::createFormatRGBA32())
			return fail(error, "Unexpected frame format");
		for (int y = 0; y < output.h; ++y)
			if (_video->write(output.getBasePtr(0, y), kScreenWidth * 4) != kScreenWidth * 4)
				return fail(error, "Cannot write frame capture");
		++_captures;
	}
	return true;
}

bool OpeningRun::advance(GameSession &game, const Graphics::Surface &output, Diagnostic &error, uint32 subtitle) {
	const auto &scheduler = game.scheduler();
	if (_generation != game.generation()) {
		_generation = game.generation();
		// The route and its time origin span scene changes and replay restores.
		JSONObject row;
		row["media"] = new JSONValue(bool(_video));
		if (!write("environment", row, game, error))
			return false;
	}
	if (subtitle && !_complete) {
		if (subtitle != _lastSubtitle)
			++_subtitles;
		_lastSubtitle = subtitle;
		++_subtitleFrames;
	}
	if (!_complete && scheduler.lastCompletedDialog().equalsIgnoreCase("cs_demoOpening")) {
		_complete = true;
		JSONObject row;
		row["dialog"] = new JSONValue(scheduler.lastCompletedDialog());
		if (!write("dialog_completed", row, game, error))
			return false;
	}
	if (_complete && !_ready && !scheduler.cursorHidden() && game.checkpointRevision() && !scheduler.renderingDelayed())
		_ready = (_frame / 4 + 3) * 4;
	if (_ready && _frame >= _ready && _next < _route.steps().size()) {
		const auto &step = _route.steps()[_next];
		if (step.frame == _frame - _ready) {
			if (!step.snapshot.empty() && !snapshot(step.snapshot.c_str(), game, error))
				return false;
			_done = ++_next == _route.steps().size();
		}
	} else if (_ready && _frame >= _ready) {
		const uint elapsed = _frame - _ready;
		if (elapsed == kInspectShip && !snapshot("opening-state", game, error))
			return false;
		if (elapsed == kInspectTray && !snapshot("open-inventory", game, error))
			return false;
		if (elapsed == kInspectClosed && !snapshot("close-inventory", game, error))
			return false;
		_done = elapsed == kInspectClosed + 63;
	}
	if (!media(output, error))
		return false;
	if (_frame >= 60 * 185 && (!_ready || _route.steps().empty()))
		return fail(error, "Did not reach the opening through the menu within 185 seconds");
	if (_done) {
		if (_video) {
			_video->finalize();
			_audio->finalize();
			if (_video->err() || _audio->err())
				return fail(error, "Could not finalize capture");
		}
		JSONObject row;
		row["video_frames"] = number(_captures);
		row["ticks"] = number(_frame + 1);
		row["ship_frame"] = number(_ready);
		row["opening_subtitles"] = number(_subtitles);
		row["subtitle_frames"] = number(_subtitleFrames);
		row["speech"] = number(_mixer.speech);
		row["music"] = number(_mixer.music);
		row["effects"] = number(_mixer.effects);
		row["peak"] = number(_peak);
		row["clipped"] = number(_clipped);
		row["ship_rms"] = new JSONValue(sqrt(_energy / ((_frame + 1 - _ready) * 1600.0)) / 32768);
		row["checkpoint_revision"] = number(game.checkpointRevision());
		if (!write("complete", row, game, error))
			return false;
		_report->finalize();
		if (_report->err())
			return fail(error, "Cannot finalize opening report");
	}
	++_frame;
	_injected = false;
	return true;
}

} // End of namespace Telltale
