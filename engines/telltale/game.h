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

#ifndef TELLTALE_GAME_H
#define TELLTALE_GAME_H

#include "telltale/script_scheduler.h"
#include "telltale/replay.h"

namespace Telltale {

// These cursors belong to a single script environment.
class SceneDispatcher {
public:
	bool activatePending(ScriptScheduler &scheduler, Diagnostic &error);
	bool flush(ScriptScheduler &scheduler, Diagnostic &error);

private:
	uint _nextOpen = 0;
	uint _nextActivation = 0;
	uint _nextScene = 0;
};

class GameSession {
public:
	bool start(const ResourceStore &store, Diagnostic &error, bool (*cancel)(void *) = nullptr, void *context = nullptr);
	void setLoadingDisplay(ScriptScheduler::LoadingDisplay *display) { _scheduler.setLoadingDisplay(display); }
	bool tick(float time, Diagnostic &error);
	bool input(const InputEvent &event, Diagnostic &error);
	void setSaveFiles(const ScriptSaves::Names &names);
	void setDate(const Common::String &date);
	bool setProfile(const PlayerProfile &profile, Diagnostic &error);
	const Common::String &manualSave() const { return _manualSave; }
	const Common::String &replacedSave() const { return _replacedSave; }
	const ReplayLog &menuEntry() const { return _menuEntry; }
	Common::String takeLoadRequest();
	void setMousePosition(int x, int y);
	// The replay-only poll runs between batches of complete host events.
	// Unlike the VM cancellation hook, it is never kept by the new session.
	bool replay(const ResourceStore &store, const ReplayLog &log, float through, Diagnostic &error,
	            bool (*cancel)(void *) = nullptr, void *context = nullptr, bool (*poll)(void *) = nullptr);
	bool recording() const { return _recording; }
	const ReplayLog &history() const { return _history; }
	const ReplayLog &checkpoint() const { return _checkpoint; }
	uint checkpointRevision() const { return _checkpointRevision; }
	bool cursorWarped() const { return _cursorWarped; }
	int mouseX() const { return _mouseX; }
	int mouseY() const { return _mouseY; }
	bool rollover(const Common::String &name, Diagnostic &error, const Common::String &under = Common::String());
	uint32 generation() const { return _generation; }
	bool observe(GameObservation &out, Diagnostic &error) { return _scheduler.observe(out, error); }
	const ScriptScheduler &scheduler() const { return _scheduler; }

private:
	bool advance(float time, Diagnostic &error);
	bool startEnvironment(const Common::String &entry, Diagnostic &error);
	bool runEntry(const ResourceStore &store, const Common::String &name, Diagnostic &error);

	const ResourceStore *_store = nullptr;
	bool (*_cancel)(void *) = nullptr;
	void *_context = nullptr;
	uint32 _generation = 0;
	ScriptScheduler _scheduler;
	SceneDispatcher _scenes;
	ReplayLog _history, _checkpoint, _menuEntry;
	Common::String _manualSave, _replacedSave;
	uint _checkpointRevision = 0;
	bool _cursorWarped = false;
	int _mouseX = 0, _mouseY = 0;
	bool _recording = true;
};

} // End of namespace Telltale

#endif
