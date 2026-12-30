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

#include "common/debug.h"
#include "telltale/game.h"
#include "telltale/display.h"

namespace Telltale {
namespace {

const uint32 kInstructionBudget = 1000000;

bool succeeded(const ScriptResult &result, Diagnostic &error, bool allowYield) {
	if (result.status == ScriptStatus::Complete || (allowYield && result.status == ScriptStatus::Yielded))
		return true;
	error = result.error;
	if (result.status == ScriptStatus::Yielded) {
		error.code = "boot.yield";
		error.detail = "Startup script yielded before registering its scenes";
	}
	return false;
}

} // End of anonymous namespace

bool SceneDispatcher::activatePending(ScriptScheduler &scheduler, Diagnostic &error) {
	while (_nextActivation < scheduler.scenes().size()) {
		if (!scheduler.activateScene(scheduler.scenes()[_nextActivation].name, error))
			return false;
		++_nextActivation;
	}
	return true;
}

bool SceneDispatcher::flush(ScriptScheduler &scheduler, Diagnostic &error) {
	if (!scheduler.applySceneRemovals(error))
		return false;
	while (_nextOpen < scheduler.sceneOpenRequests().size()) {
		if (!scheduler.realizeSceneOpen(_nextOpen, error))
			return false;
		++_nextOpen;
	}

	// Activate the batch before invoking any callbacks. A callback can add a scene,
	// so copy its name and leave new registrations until the next frame.
	const uint end = scheduler.scenes().size();
	if (!activatePending(scheduler, error))
		return false;
	while (_nextScene < end) {
		const auto &scene = scheduler.scenes()[_nextScene++];
		if (scene.callback.empty())
			continue;
		const Common::String callback = scene.callback;
		debug(1, "Telltale scene %s starts %s", scene.name.c_str(), callback.c_str());
		uint32 task = 0;
		if (!succeeded(scheduler.startGlobal(callback, kInstructionBudget, task), error, true))
			return false;
	}
	return scheduler.updateWorld(kInstructionBudget, error);
}

bool GameSession::runEntry(const ResourceStore &store, const Common::String &name, Diagnostic &error) {
	ByteBuffer chunk;
	Common::String archive;
	if (!store.readScript(name, chunk, archive, error))
		return false;
	debug(1, "Telltale entry %s from %s", name.c_str(), archive.c_str());
	uint32 task = 0;
	return succeeded(_scheduler.startChunk(chunk, name, kInstructionBudget, task), error, false);
}

bool GameSession::startEnvironment(const Common::String &entry, Diagnostic &error) {
	if (!(_generation ? _scheduler.restart(error) : _scheduler.initialize(error, _store)))
		return false;
	_scheduler.setCancelPoll(_cancel, _context);
	_scenes = SceneDispatcher();
	++_generation;
	return runEntry(*_store, "_system", error) && runEntry(*_store, entry, error) &&
	       _scenes.flush(_scheduler, error);
}

bool GameSession::start(const ResourceStore &store, Diagnostic &error, bool (*cancel)(void *), void *context) {
	_generation = 0;
	_history = ReplayLog();
	_checkpoint = ReplayLog();
	_menuEntry = ReplayLog();
	_manualSave.clear();
	_replacedSave.clear();
	_checkpointRevision = 0;
	_recording = true;
	_cursorWarped = false;
	_mouseX = kScreenWidth / 2;
	_mouseY = kScreenHeight / 2;
	_scheduler.setMousePosition(_mouseX, _mouseY);
	_store = &store;
	_cancel = cancel;
	_context = context;
	Common::String entry = "_project";
	for (uint phase = 0; phase < 3; ++phase) {
		if (!startEnvironment(entry, error))
			return false;
		if (phase == 0) {
			entry = "_boot";
		} else if (phase == 1) {
			if (_scheduler.scriptRequests().size() != 1) {
				error.code = "boot.request";
				error.resource = entry;
				error.detail = "Expected a single queued startup script";
				return false;
			}
			entry = _scheduler.scriptRequests().front();
		}
	}
	return true;
}

bool GameSession::tick(float time, Diagnostic &error) {
	_manualSave.clear();
	_replacedSave.clear();
	if (!advance(time, error))
		return false;
	// Scripted cursor moves are reproduced by replaying the command that
	// caused them. Only physical input belongs in the input history.
	_cursorWarped = _scheduler.takeCursorWarp(_mouseX, _mouseY);
	_recording = _recording && _history.frame(time);
	if (!_scheduler.saveRequest().empty()) {
		if (!_recording) {
			error.code = "replay.limit";
			error.detail = "Cannot create a complete replay checkpoint";
			return false;
		}
		const auto &name = _scheduler.saveRequest();
		if (name == ScriptSaves::kAuto) {
			_checkpoint = _history;
			++_checkpointRevision;
			debug(1, "Telltale replay checkpoint '%s' at %.3f", name.c_str(), time);
		} else if (ScriptSaves::validName(name) && _menuEntry.count()) {
			_manualSave = name;
			_replacedSave = _scheduler.scriptSaves().replace;
		} else {
			error.code = "save.request";
			error.detail = "Expected a manual save opened from gameplay";
			return false;
		}
		_scheduler.clearSaveRequest();
	} else if (!_scheduler.scriptSaves().replace.empty()) {
		_replacedSave = _scheduler.scriptSaves().replace;
		_scheduler.clearSaveRequest();
	}
	return true;
}

bool GameSession::advance(float time, Diagnostic &error) {
	// SceneAdd can run inside an input or end-of-frame callback. Make its
	// registration visible before resuming a caller that yielded one frame.
	if (!_scenes.activatePending(_scheduler, error) ||
	    !succeeded(_scheduler.dispatch(time, kInstructionBudget), error, true))
		return false;
	if (_scheduler.newGameRequest().empty() && _scheduler.scriptRequests().empty())
		return _scenes.flush(_scheduler, error);

	// Copy the request before releasing its environment. Never close a Lua
	// state inside NewGame itself or while an input callback is on its stack.
	if (_scheduler.scriptRequests().size() > 1) {
		error.code = "game.request";
		error.detail = "Expected one script transition at a time";
		return false;
	}
	const Common::String entry = !_scheduler.newGameRequest().empty() ?
	                             _scheduler.newGameRequest() : _scheduler.scriptRequests().front();
	return startEnvironment(entry, error);
}

void GameSession::setMousePosition(int x, int y) {
	if (_mouseX == x && _mouseY == y)
		return;
	_mouseX = x;
	_mouseY = y;
	_scheduler.setMousePosition(x, y);
	_recording = _recording && _history.mouse(x, y);
}

void GameSession::setSaveFiles(const ScriptSaves::Names &names) {
	if (names == _scheduler.scriptSaves().files)
		return;
	_recording = _recording && _history.saveFiles(names);
	_scheduler.setSaveFiles(names);
}

void GameSession::setDate(const Common::String &date) {
	if (date == _scheduler.scriptSaves().date)
		return;
	_recording = _recording && _history.date(date);
	_scheduler.setDate(date);
}

bool GameSession::setProfile(const PlayerProfile &profile, Diagnostic &error) {
	if (!_scheduler.applyProfile(profile, kInstructionBudget, error))
		return false;
	_recording = _recording && _history.profile(profile);
	return true;
}

Common::String GameSession::takeLoadRequest() {
	Common::String name = _scheduler.scriptSaves().load;
	_scheduler.clearLoadRequest();
	return name;
}

bool GameSession::input(const InputEvent &event, Diagnostic &error) {
	// Escape can also mean "back" inside the menu. Only capture gameplay
	// before the first press, so loading will never re-enter the save UI.
	if (event.code == 27 && !event.phase && _recording) {
		for (const auto &scene : _scheduler.scenes()) {
			if (scene.active && scene.hidden && scene.name == "ui_menu") {
				_menuEntry = _history.completed();
				break;
			}
		}
	}
	_recording = _recording && _history.input(event);
	return succeeded(_scheduler.input(event, kInstructionBudget), error, true);
}

bool GameSession::rollover(const Common::String &name, Diagnostic &error, const Common::String &under) {
	_recording = _recording && _history.rollover(name, under);
	return succeeded(_scheduler.rollover(name, kInstructionBudget, under), error, true);
}

bool GameSession::replay(const ResourceStore &store, const ReplayLog &log, float through, Diagnostic &error,
                         bool (*cancel)(void *), void *context, bool (*poll)(void *)) {
	// Replay onto a fresh session. The caller keeps the live session intact
	// until every recorded action and scene transition has succeeded.
	if (_store || !(through >= 0 && through <= log.duration())) {
		error.code = "replay.request";
		error.detail = "Expected a fresh session and a recorded time";
		return false;
	}
	if (!start(store, error, cancel, context))
		return false;
	const uint end = log.frameEnd(through);
	uint pos = 0, processed = 0;
	ReplayLog::Event event;
	while (pos < end && log.next(pos, event)) {
		if (poll && processed++ % 32 == 0 && poll(context)) {
			error.code = "replay.cancelled";
			error.detail = "Replay interrupted";
			return false;
		}
		switch (event.kind) {
		case ReplayLog::kFrame:
			if (!tick(event.time, error))
				return false;
			break;
		case ReplayLog::kProfile:
			if (!setProfile(event.profile, error))
				return false;
			break;
		case ReplayLog::kDate:
			setDate(event.date);
			break;
		case ReplayLog::kSaveFiles:
			setSaveFiles(event.files);
			break;
		case ReplayLog::kMouse:
			setMousePosition(event.mouseX, event.mouseY);
			break;
		case ReplayLog::kRollover:
			if (!rollover(event.input.agent, error, event.input.hiddenAgent))
				return false;
			break;
		case ReplayLog::kInput:
			if (!input(event.input, error))
				return false;
			break;
		}
	}
	// Restore never publishes I/O requests produced by past input.
	_manualSave.clear();
	_replacedSave.clear();
	_scheduler.clearLoadRequest();
	return true;
}

} // End of namespace Telltale
