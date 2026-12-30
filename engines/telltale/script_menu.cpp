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

#include "telltale/script_scheduler.h"
#include "telltale/lua50/lauxlib.h"

#include <float.h>

namespace Telltale {
using namespace Lua50;

namespace {

const uint64 kPosition = 0xa1fb3b4404d8c439ULL;
const uint64 kQuaternion = 0x53f29be330d2d613ULL;
const uint64 kVisible = 0x9c3c5c9dcb9e790eULL;

} // End of anonymous namespace

bool ScriptScheduler::menuSample(const Common::String &target, uint64 property, MenuValue &out) const {
	return _submenu.timeline.sample(target, property, _submenu.elapsed, out) ||
	       (_transitionElapsed < _transition.duration() && _transition.sample(target, property, _transitionElapsed, out)) ||
	       _menu.timeline.sample(target, property, _menu.elapsed, out);
}

bool ScriptScheduler::startMenu(uint scene, const ChoreDefinition &chore, MenuPlayback &slot, Diagnostic &error) {
	if (_menu.task || _submenu.task || scene >= _scenes.size() || !_scenes[scene].active || _scenes[scene].name != "ui_menu") {
		error.code = "menu.scene";
		error.detail = "Menu playback requires an idle menu scene";
		return false;
	}

	MenuPlayback playback;
	if (!playback.timeline.parse(chore, error))
		return false;
	const auto &agents = _scenes[scene].definition.agents;
	for (uint i = 0; i < agents.size(); ++i) {
		MenuValue value;
		const bool moves = playback.timeline.sample(agents[i].name, kPosition, 0, value);
		if (!moves && !playback.timeline.sample(agents[i].name, kVisible, 0, value))
			continue;
		auto *object = agentObject(scene, i);
		if (moves && !initPosition(*object, error))
			return false;
		playback.targets.push_back(object);
	}

	playback.task = _active;
	playback.elapsed = -1; // Include time-zero events on the first sample.
	playback.playback = ++_nextMenuPlayback;
	slot = Common::move(playback);
	if (&slot == &_menu) {
		_submenu = MenuPlayback();
		_transition = MenuTimeline();
		_transitionElapsed = 0;
	}
	_active->choreStart = _time;
	_active->deadline = _time + slot.timeline.duration();
	sampleMenu(slot);
	return true;
}

void ScriptScheduler::updateMenu() {
	sampleMenu(_menu);
	sampleMenu(_submenu);
	if (_transitionElapsed < _transition.duration()) {
		_transitionElapsed = MIN(_time - _transitionStart, _transition.duration());
		++_animationRevision;
	}
}

void ScriptScheduler::sampleMenu(MenuPlayback &playback) {
	if (!playback.task)
		return;
	++_animationRevision;
	const Task &task = *playback.task;
	const bool done = _time >= task.deadline;
	const float previous = playback.elapsed;
	playback.elapsed = done ? playback.timeline.duration() : _time - task.choreStart;
	// Commit the final transforms before resuming the waiting Lua coroutine.
	// Subsequent script writes must survive after the chore has finished.
	for (auto *object : playback.targets) {
		const auto &scene = _scenes[object->scene];
		if (!scene.active)
			continue;
		const auto &name = scene.definition.agents[object->agent].name;
		MenuValue value;
		if (playback.timeline.sample(name, kVisible, playback.elapsed, value))
			object->hidden = !value.boolean;
		const float *v = value.components;
		if (playback.timeline.sample(name, kPosition, playback.elapsed, value)) {
			object->localPosition.x = v[0];
			object->localPosition.y = v[1];
			object->localPosition.z = v[2];
		}
		if (playback.timeline.sample(name, kQuaternion, playback.elapsed, value)) {
			object->localRotation.x = v[0];
			object->localRotation.y = v[1];
			object->localRotation.z = v[2];
			object->localRotation.w = v[3];
		}
	}
	// One-shot handles are independent of the placed effect tracks. A
	// change to this key is delivered through the script's subscription.
	const uint64 play = 0xa2cdf1ec99eef414ULL;
	Common::Array<MenuValue> changes;
	playback.timeline.collectChanges("logic_sound", play, previous, playback.elapsed, changes);
	uint scene, index;
	if (!changes.empty() && activeAgent("logic_sound", 11, scene, index)) {
		auto *owner = agentObject(scene, index);
		for (const auto &sound : changes)
			queueTimelineProperty(*owner, play, sound);
	}
	if (done)
		playback.task = nullptr;
}

// Load() keeps the immutable name and bytes in a weak-key registry. Public
// Lua fields are writable, so resolve the original table by identity.
bool ScriptScheduler::loadedChore(State *state, ChoreDefinition &chore, int index) {
	lua_pushlightuserdata(state, &choreHandleMapKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	lua_pushvalue(state, index);
	lua_rawget(state, -2);
	if (!lua_istable(state, -1)) {
		lua_pop(state, 2);
		return false;
	}
	lua_rawgeti(state, -1, 1);
	lua_rawgeti(state, -2, 2);
	const bool ok = lua_type(state, -2) == LUA_TSTRING && lua_type(state, -1) == LUA_TSTRING &&
	                lua_strlen(state, -2) <= 255 && lua_strlen(state, -1) <= 1024 * 1024;
	if (ok) {
		chore.filename = Common::String(lua_tostring(state, -2), lua_strlen(state, -2));
		chore.bytes = ByteBuffer((const byte *)lua_tostring(state, -1), lua_strlen(state, -1));
	}
	lua_pop(state, 4);
	return ok && Internal::isAsciiResourceName(chore.filename);
}

int ScriptScheduler::playLoadedChore(State *state, bool wait) {
	auto &scheduler = owner(state);
	uint scene = 0;
	while (scene < scheduler._scenes.size() &&
	       (!scheduler._scenes[scene].active || scheduler._scenes[scene].name != "ui_menu"))
		++scene;

	char message[256] = {};
	bool general = false;
	{
		ChoreDefinition chore;
		Diagnostic error;
		if (!loadedChore(state, chore)) {
			Common::strlcpy(message, "Expected a loaded chore handle", sizeof(message));
		} else if (wait && (chore.filename.equalsIgnoreCase("ui_overlay_fadein.chore") ||
		                    chore.filename.equalsIgnoreCase("ui_overlay_fadeout.chore"))) {
			if (scheduler._overlay.parse(chore, error)) {
				scheduler._overlayStart = scheduler._time;
				scheduler._active->choreStart = scheduler._time;
				scheduler._active->deadline = scheduler._time + scheduler._overlay.duration();
				scheduler._active->waitingChore = chore.filename.substr(0, chore.filename.size() - strlen(".chore"));
				scheduler._active->waitingChore.toLowercase();
			} else {
				Common::sprintf_s(message, "%s: %s", error.code.c_str(), error.detail.c_str());
			}
		} else if (!wait && !chore.filename.equalsIgnoreCase("ui_menu_submenu_transition.chore")) {
			general = true;
		} else if (scene == scheduler._scenes.size()) {
			Common::strlcpy(message, "Menu chore requires an active menu scene", sizeof(message));
		} else if (wait && (chore.filename.equalsIgnoreCase("ui_menu_submenuopen.chore") ||
		                    chore.filename.equalsIgnoreCase("ui_menu_submenuclose.chore"))) {
			if (scheduler.startMenu(scene, chore, scheduler._submenu, error)) {
				scheduler._active->waitingChore = chore.filename.substr(0, chore.filename.size() - strlen(".chore"));
				scheduler._active->waitingChore.toLowercase();
			} else {
				Common::sprintf_s(message, "%s: %s", error.code.c_str(), error.detail.c_str());
			}
		} else if (!wait && chore.filename.equalsIgnoreCase("ui_menu_submenu_transition.chore")) {
			// The lights and candle tracks may outlive the blocking camera move.
			if (scheduler._transition.parse(chore, error)) {
				scheduler._transitionStart = scheduler._time;
				scheduler._transitionPlayback = ++scheduler._nextMenuPlayback;
				scheduler._transitionElapsed = 0;
				++scheduler._animationRevision;
			} else {
				Common::sprintf_s(message, "%s: %s", error.code.c_str(), error.detail.c_str());
			}
		} else {
			general = true;
		}
	}
	if (*message)
		return luaL_error(state, "%s", message);
	if (general) {
		const int results = playTimeline(state);
		if (!wait)
			return results;
		lua_replace(state, 1);
		lua_settop(state, 1);
		return controllerWait(state);
	}
	return wait ? lua_yield(state, 0) : 0;
}

int ScriptScheduler::chorePlayAndWait(State *state) {
	ScriptScheduler &scheduler = owner(state);
	const bool legal = lua_type(state, 1) == LUA_TSTRING && lua_strlen(state, 1) == 8 &&
	                   !memcmp(lua_tostring(state, 1), "ui_legal", 8);
	if (lua_gettop(state) == 2 && lua_type(state, 1) == LUA_TSTRING && lua_type(state, 2) == LUA_TNUMBER) {
		int priority = 0;
		if (!signedChorePriority(state, 2, priority))
			return luaL_error(state, "ChorePlayAndWait expects a signed integer priority");
		playTimeline(state, priority);
		return waitForController(state);
	}
	if (lua_gettop(state) == 4 || (lua_gettop(state) == 1 && lua_type(state, 1) == LUA_TSTRING && !legal)) {
		chorePlay(state);
		return waitForController(state);
	}
	if (lua_gettop(state) != 1 || !scheduler._resources)
		return luaL_error(state, "ChorePlayAndWait expects a single chore and mounted resources");
	const auto *source = lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	if (!source && lua_istable(state, 1))
		return playLoadedChore(state, true);
	if (!legal && (!scheduler.activeChoreHandle(source) || !Internal::isAsciiResourceName(source->string)))
		return luaL_error(state, "ChorePlayAndWait expects a chore name or an active Chore property");
	if (source && scheduler._scenes[scheduler.propertyOwner(source)->scene].name != "ui_menu") {
		playTimeline(state);
		return waitForController(state);
	}

	char message[256] = {};
	{
		const Common::String name = legal ? "ui_legal.chore" : source->string;
		ChoreDefinition chore;
		Diagnostic error;
		float length = 0;
		if (!scheduler.readChore(name, chore, error) ||
		    (legal ? !ChoreReader::playbackLength(chore, length, error) :
		             !scheduler.startMenu(scheduler.propertyOwner(source)->scene, chore, scheduler._menu, error))) {
			Common::sprintf_s(message, "ChorePlayAndWait: %s: %s", error.code.c_str(), error.detail.c_str());
		} else {
			if (legal) {
				scheduler._active->choreStart = scheduler._time;
				scheduler._active->deadline = scheduler._time + length;
			}
			scheduler._active->waitingChore = name.substr(0, name.size() - strlen(".chore"));
			scheduler._active->waitingChore.toLowercase();
		}
	}
	if (*message)
		return luaL_error(state, "%s", message);
	if (!(scheduler._active->deadline >= scheduler._time && scheduler._active->deadline <= FLT_MAX))
		return luaL_error(state, "ChorePlayAndWait deadline overflow");
	return lua_yield(state, 0);
}

} // End of namespace Telltale
