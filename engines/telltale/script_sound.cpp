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
#include "telltale/lua50/lstate.h"
#include "common/debug.h"

#include <float.h>

namespace Telltale {
using namespace Lua50;

ScriptScheduler::AudioLevels ScriptScheduler::audioLevels() const {
	AudioLevels levels;
	const auto settings = _globalPropertySets.find("prefs_audio");
	if (settings == _globalPropertySets.end())
		return levels;
	const auto &values = settings->_value.entries;
	auto get = [&](const char *name) {
		const uint64 key = Preferences::hash(name, strlen(name));
		// The volume sliders override the project's initial levels. Category
		// mix multipliers remain under the control of the game scripts.
		if (!strncmp(name, "Volume ", 7)) {
			const auto option = _preferences.entries.find(key);
			if (option != _preferences.entries.end() && option->_value.type == Preference::kFloat)
				return CLIP(option->_value.components[0], 0.0f, 1.0f);
		}
		const auto i = values.find(key);
		if (i == values.end())
			return 1.0f;
		const auto &v = i->_value;
		const float value = v.type == PropertyValue::kInt ? float(v.integer) : v.components[0];
		return CLIP(value, 0.0f, 1.0f);
	};
	const float master = get("Volume Master") * get("Audio Mix Master");
	levels.music = master * get("Volume Music") * get("Audio Mix Music");
	levels.ambient = master * get("Volume Ambient") * get("Audio Mix Ambient");
	levels.effects = master * get("Volume Sound") * get("Audio Mix Sound");
	levels.voice = master * get("Volume Voice") * get("Audio Mix Voice");
	return levels;
}

ScriptScheduler::AudioLevels ScriptScheduler::mixerLevels() const {
	// Leave about 2 dB of headroom for overlapping speech, ambience and
	// effects. Scripted sounds and chore cues use the same gains.
	const float headroom = .8f;
	AudioLevels levels = audioLevels();
	levels.music *= headroom;
	levels.ambient *= headroom;
	levels.effects *= headroom * .42f;
	levels.voice *= headroom * (2.f / 3);
	return levels;
}

void ScriptScheduler::installSound(State *state) {
	const luaL_reg bindings[] = {
		{"ResourceGetName", resourceGetName}, {"FileStripExtention", fileStripExtension},
		{"FileSetExtention", fileSetExtension},
		{"ControllerFind", controllerFind}, {"SoundPlay", soundPlay}, {"SoundPlayAndWait", soundPlay},
		{"AgentGetProperty", agentPropertyAccess}, {"AgentSetProperty", agentPropertyAccess},
		{"ControllerDisableTimeSync", soundControl}, {"ControllerSetLooping", soundControl},
		{"ControllerFadeIn", soundControl}, {"ControllerFadeOut", soundControl}, {"ControllerDrift", soundControl},
		{"ControllerSetAmbient", soundControl}, {"ControllerSetMusic", soundControl}, {"ControllerSetName", soundControl},
		{"ControllerPlay", soundControl}, {"ControllerPause", soundControl}, {"ControllerSetContribution", soundControl}
	};
	for (const auto &binding : bindings) {
		lua_pushvalue(state, 1);
		lua_pushstring(state, binding.name);
		lua_pushcclosure(state, binding.func, 2);
		lua_setglobal(state, binding.name);
	}
}

int ScriptScheduler::agentPropertyAccess(State *state) {
	const bool write = !strcmp(lua_tostring(state, lua_upvalueindex(2)), "AgentSetProperty");
	if (lua_gettop(state) != (write ? 3 : 2) || lua_type(state, 2) != LUA_TSTRING)
		return luaL_error(state, "Invalid agent property arguments");
	auto &scheduler = owner(state);
	auto *object = lua_type(state, 1) == LUA_TSTRING ? scheduler.namedAgent(state) :
	               lua_istable(state, 1) ? scheduler.rootedAgentObject(state, false) : nullptr;
	if (!object)
		return luaL_error(state, "Unknown active agent");
	pushAgentPair(state, *object);
	lua_rawgeti(state, -1, 2);
	lua_pushvalue(state, 2);
	if (write) {
		lua_pushvalue(state, 3);
		lua_settable(state, -3);
		return 0;
	}
	lua_gettable(state, -2);
	return 1;
}

PropertyValue *ScriptScheduler::soundResource(const Common::String &name) {
	if (!name.empty() && (!Internal::isAsciiResourceName(name) || name.size() > 255))
		return nullptr;
	for (auto &value : _soundResources) {
		if (value.string == name)
			return &value;
	}
	if (_soundResources.size() >= 256)
		return nullptr;
	_soundResources.emplace_back();
	auto &value = _soundResources.back();
	value.type = PropertyValue::kSoundHandle;
	value.string = name;
	return &value;
}

int ScriptScheduler::resourceGetName(State *state) {
	if (lua_gettop(state) != 1 || !lua_istable(state, 1))
		return luaL_error(state, "ResourceGetName expects a resource handle");
	const auto *value = propertyHandle(state, 1);
	if (!value || (value->type != PropertyValue::kSoundHandle && value->type != PropertyValue::kTextureHandle &&
			value->type != PropertyValue::kChoreHandle && value->type != PropertyValue::kInputMapperHandle &&
			value->type != PropertyValue::kWalkBoxesHandle && value->type != PropertyValue::kDialogResourceHandle) || value->string.empty())
		return luaL_error(state, "Unsupported resource handle");
	lua_pushlstring(state, value->string.c_str(), value->string.size());
	return 1;
}

int ScriptScheduler::fileStripExtension(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "FileStripExtention expects a filename");
	const char *name = lua_tostring(state, 1);
	size_t length = lua_strlen(state, 1);
	if (!length || length > 255 || memchr(name, 0, length))
		return luaL_error(state, "Invalid filename");
	const char *extension = strrchr(name, '.');
	lua_pushlstring(state, name, extension ? (size_t)(extension - name) : length);
	return 1;
}

int ScriptScheduler::fileSetExtension(State *state) {
	if (lua_gettop(state) != 2 || lua_type(state, 1) != LUA_TSTRING || lua_type(state, 2) != LUA_TSTRING ||
	    lua_strlen(state, 1) > 255 || !lua_strlen(state, 2) || lua_strlen(state, 2) > 255 ||
	    !Internal::isAsciiResourceName(Common::String(lua_tostring(state, 1), lua_strlen(state, 1))))
		return luaL_error(state, "Expected a flat filename and extension");
	const char *name = lua_tostring(state, 1);
	const char *dot = strrchr(name, '.');
	const size_t stem = dot ? size_t(dot - name) : lua_strlen(state, 1);
	const char *extension = lua_tostring(state, 2);
	for (size_t i = 0; i < lua_strlen(state, 2); ++i)
		if (!Common::isAlnum(extension[i]))
			return luaL_error(state, "Invalid resource extension");
	if (!stem || stem + 1 + lua_strlen(state, 2) > 255)
		return luaL_error(state, "Invalid resource filename");
	lua_pushlstring(state, name, stem);
	lua_pushliteral(state, ".");
	lua_pushvalue(state, 2);
	lua_concat(state, 3);
	return 1;
}

int ScriptScheduler::controllerFind(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING || !lua_strlen(state, 1) ||
	    lua_strlen(state, 1) > 255 || memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))
		return luaL_error(state, "ControllerFind expects one controller name");
	auto &scheduler = owner(state);
	for (auto &track : scheduler._sounds) {
		if (!track.stopped && track.name == lua_tostring(state, 1)) {
			lua_pushlightuserdata(state, &track);
			lua_rawget(state, LUA_REGISTRYINDEX);
			return 1;
		}
	}
	lua_pushnil(state);
	return 1;
}

int ScriptScheduler::pushSoundController(State *state) {
	auto *track = static_cast<SoundTrack *>(lua_touserdata(state, 1));
	lua_newtable(state);
	lua_pushliteral(state, "__ScriptObject");
	lua_newuserdata(state, 0);
	lua_rawset(state, -3);
	lua_pushlightuserdata(state, track);
	lua_pushvalue(state, -2);
	lua_rawset(state, LUA_REGISTRYINDEX);
	return 1;
}

ScriptScheduler::SoundTrack *ScriptScheduler::soundController(State *state) {
	if (!lua_istable(state, 1))
		return nullptr;
	for (auto &track : _sounds)
		if (track.handle == lua_topointer(state, 1))
			return &track;
	return nullptr;
}

int ScriptScheduler::soundPlay(State *state) {
	const int count = lua_gettop(state);
	const bool wait = !strcmp(lua_tostring(state, lua_upvalueindex(2)), "SoundPlayAndWait");
	if (wait && !owner(state)._active)
		return luaL_error(state, "SoundPlayAndWait expects a running task");
	auto &scheduler = owner(state);
	if (!scheduler._resources || count < 1 || count > (wait ? 2 : 3) || (count >= 2 && lua_type(state, 2) != LUA_TNUMBER))
		return luaL_error(state, "SoundPlay expects a sound and optional volume");
	// The jungle uses a third numeric argument on its initial door cues.
	// Its effect on playback has yet to be established.
	if (count == 3 && (lua_type(state, 3) != LUA_TNUMBER || !(fabs(lua_tonumber(state, 3)) <= FLT_MAX)))
		return luaL_error(state, "Invalid third sound argument");
	const PropertyValue *resource = nullptr;
	if (lua_istable(state, 1)) {
		resource = propertyHandle(state, 1);
	} else if (lua_type(state, 1) == LUA_TSTRING && lua_strlen(state, 1) <= 255 && lua_strlen(state, 1) > 0) {
		Common::String name(lua_tostring(state, 1), lua_strlen(state, 1));
		if (!name.contains('.'))
			name += ".wav";
		resource = scheduler.soundResource(name);
	}
	const float volume = count == 1 ? 1 : lua_tonumber(state, 2);
	if (!resource || resource->type != PropertyValue::kSoundHandle || !(volume >= 0 && volume <= 1))
		return luaL_error(state, "Invalid sound resource or volume");
	uint active = 0;
	for (const auto &sound : scheduler._sounds)
		if (!sound.stopped)
			++active;
	if (active >= 24 || scheduler._sounds.size() >= 4096)
		return luaL_error(state, "Sound controller limit reached");

	lua_pushcfunction(state, pushSoundController);
	scheduler._sounds.emplace_back();
	auto &track = scheduler._sounds.back();
	char message[256] = {};
	bool missingEffect = false;
	{
		Diagnostic error;
		if (!SoundReader::load(*scheduler._resources, resource->string, track.data, error)) {
			missingEffect = error.code == "missing_resource" && error.resource.hasSuffixIgnoreCase(".aud");
			if (missingEffect) {
				warning("Telltale: Missing sound effect %s", error.resource.c_str());
				track.stopped = true;
			} else {
				Common::sprintf_s(message, "%s: %s: %s", error.code.c_str(), resource->string.c_str(), error.detail.c_str());
			}
		}
	}
	if (*message) {
		scheduler._sounds.pop_back();
		return luaL_error(state, "SoundPlay: %s", message);
	}
	track.volume = volume;
	lua_pushlightuserdata(state, &track);
	if (lua_pcall(state, 1, 1, 0)) {
		scheduler._sounds.pop_back();
		return lua_error(state);
	}
	track.handle = lua_topointer(state, -1);
	if (wait) {
		scheduler._active->waitingSound = &track;
		return lua_yield(state, 0);
	}
	return 1;
}

int ScriptScheduler::soundControl(State *state) {
	auto &scheduler = owner(state);
	const char *setter = lua_tostring(state, lua_upvalueindex(2));
	const bool resume = !strcmp(setter, "ControllerPlay");
	const bool pause = !strcmp(setter, "ControllerPause");
	if (lua_gettop(state) != (resume || pause ? 1 : 2) || !lua_istable(state, 1))
		return luaL_error(state, "Invalid sound controller arguments");
	if (resume || pause || !strcmp(setter, "ControllerSetLooping")) {
		auto *controller = scheduler.rootedController(state);
		if (controller) {
			if (resume || pause) {
				if (controller->dialogId)
					return luaL_error(state, "Cannot pause a dialogue from its animation controller");
				controller->paused = pause;
				return 0;
			}
			if (lua_type(state, 2) != LUA_TBOOLEAN)
				return luaL_error(state, "Expected a boolean looping setting");
			controller->looping = lua_toboolean(state, 2);
			return 0;
		}
	}
	for (auto &track : scheduler._sounds) {
		if (track.handle != lua_topointer(state, 1))
			continue;
		if (resume) {
			track.resume();
		} else if (pause) {
			track.paused = true;
		} else if (!strcmp(setter, "ControllerSetContribution")) {
			const double value = lua_tonumber(state, 2);
			if (lua_type(state, 2) != LUA_TNUMBER || !(value >= 0 && value <= 1))
				return luaL_error(state, "Invalid sound contribution");
			track.fade(0, value);
		} else if (!strcmp(setter, "ControllerSetName")) {
			if (lua_type(state, 2) != LUA_TSTRING || !lua_strlen(state, 2) || lua_strlen(state, 2) > 255 ||
			    memchr(lua_tostring(state, 2), 0, lua_strlen(state, 2)))
				return luaL_error(state, "Invalid sound controller name");
			track.name = lua_tostring(state, 2);
		} else if (!strcmp(setter, "ControllerFadeIn") || !strcmp(setter, "ControllerFadeOut")) {
			const double seconds = lua_tonumber(state, 2);
			if (lua_type(state, 2) != LUA_TNUMBER || !(seconds >= 0 && seconds <= 3600))
				return luaL_error(state, "Invalid fade duration");
			if (!strcmp(setter, "ControllerFadeOut")) {
				track.fade(seconds, 0, SoundPlayback::kStop);
			} else {
				const float volume = track.volume;
				track.volume = 0;
				track.fade(seconds, volume);
			}
		} else {
			if (lua_type(state, 2) != LUA_TBOOLEAN)
				return luaL_error(state, "Expected a boolean sound controller setting");
			const bool value = lua_toboolean(state, 2);
			if (!strcmp(setter, "ControllerSetLooping"))
				track.looping = value;
			else if (!strcmp(setter, "ControllerDrift"))
				track.drift = value;
			else if (!strcmp(setter, "ControllerDisableTimeSync"))
				track.disableTimeSync = value;
			else if (!strcmp(setter, "ControllerSetAmbient"))
				track.ambient = value;
			else if (!strcmp(setter, "ControllerSetMusic"))
				track.music = value;
		}
		return 0;
	}
	if (!strcmp(setter, "ControllerFadeIn") || !strcmp(setter, "ControllerFadeOut")) {
		const double seconds = lua_tonumber(state, 2);
		if (lua_type(state, 2) != LUA_TNUMBER || !(seconds >= 0 && seconds <= 3600))
			return luaL_error(state, "Invalid fade duration");
		auto *controller = scheduler.rootedController(state);
		if (!controller)
			return luaL_error(state, "Unknown sound or animation controller");
		if (!strcmp(setter, "ControllerFadeOut")) {
			controller->fade(scheduler._time, seconds, controller->contribution, 0);
		} else {
			const float contribution = controller->contribution;
			controller->fade(scheduler._time, seconds, 0, contribution);
		}
		return 0;
	}
	return luaL_error(state, "Unknown sound controller");
}

} // End of namespace Telltale
