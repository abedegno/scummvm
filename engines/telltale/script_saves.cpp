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

#include "common/crc.h"
#include "common/endian.h"
#include "telltale/display.h"
#include "telltale/script_scheduler.h"
#include "telltale/lua50/lauxlib.h"

namespace Telltale {
using namespace Lua50;

const char ScriptSaves::kAuto[] = "101_auto.save";

bool ScriptSaves::validDate(const Common::String &date) {
	static const char pattern[] = "##/##/#### ##:##:##";
	if (date.size() != sizeof(pattern) - 1)
		return false;
	for (uint i = 0; i < date.size(); ++i) {
		if (pattern[i] == '#' ? (date[i] < '0' || date[i] > '9') : date[i] != pattern[i])
			return false;
	}
	auto pair = [&](uint i) { return (date[i] - '0') * 10 + date[i + 1] - '0'; };
	return pair(0) >= 1 && pair(0) <= 12 && pair(3) >= 1 && pair(3) <= 31 &&
	       pair(11) < 24 && pair(14) < 60 && pair(17) < 60;
}

bool ScriptSaves::validName(const Common::String &name) {
	if (name == kAuto)
		return true;
	// The retail menu substitutes separators in the local clock string.
	if (name.size() != 28 || !name.hasPrefix("101_") || !name.hasSuffix(".save") ||
	    name[6] != '-' || name[9] != '-' || name[14] != '_' || name[17] != '-' || name[20] != '-')
		return false;
	Common::String date = name.substr(4, 19);
	date.setChar('/', 2);
	date.setChar('/', 5);
	date.setChar(' ', 10);
	date.setChar(':', 13);
	date.setChar(':', 16);
	return validDate(date);
}

bool ScriptSaves::validList(const Names &names) {
	if (names.size() > kMaxFiles)
		return false;
	for (uint i = 0; i < names.size(); ++i) {
		if (!validName(names[i]))
			return false;
		for (uint j = 0; j < i; ++j)
			if (names[j] == names[i])
				return false;
	}
	return true;
}

int ScriptSaves::find(const char *name) const {
	for (uint i = 0; i < files.size(); ++i)
		if (files[i] == name)
			return i;
	return -1;
}

bool ScriptSaves::record(const Common::String &name) {
	if (!validName(name))
		return false;
	if (!replace.empty()) {
		if (replaceIndex > files.size() || files.size() >= kMaxFiles || name == kAuto ||
		    name == replace || find(name.c_str()) >= 0)
			return false;
		files.insert_at(replaceIndex, name);
	} else if (find(name.c_str()) < 0) {
		if (files.size() >= kMaxFiles)
			return false;
		files.push_back(name);
	}
	cursor = -1;
	return true;
}

static bool exactString(lua_State *state, int index, const char *expected) {
	return lua_type(state, index) == LUA_TSTRING && lua_strlen(state, index) == strlen(expected) &&
	       !memcmp(lua_tostring(state, index), expected, strlen(expected));
}

int ScriptScheduler::fileGetUserDirectory(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "FileGetUserDirectory expects no arguments");
	lua_pushliteral(state, "saves");
	return 1;
}

int ScriptScheduler::fileFindFirst(State *state) {
	owner(state)._scriptSaves.cursor = -1;
	if (lua_gettop(state) != 2 || !exactString(state, 2, "saves") || !exactString(state, 1, "101_*.save"))
		return luaL_error(state, "Expected the episode save filter and user directory");
	owner(state)._scriptSaves.cursor = 0;
	lua_pop(state, 1);
	return fileFindNext(state);
}

int ScriptScheduler::fileFindNext(State *state) {
	auto &saves = owner(state)._scriptSaves;
	if (lua_gettop(state) != 1 || !exactString(state, 1, "101_*.save") || saves.cursor < 0)
		return luaL_error(state, "Expected an active episode save search");
	if (uint(saves.cursor) < saves.files.size()) {
		lua_pushstring(state, saves.files[saves.cursor].c_str());
		++saves.cursor;
	} else {
		saves.cursor = -1;
		lua_pushnil(state);
	}
	return 1;
}

static const char *saveArgument(lua_State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 128 ||
	    memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))
		luaL_error(state, "Expected one save filename");
	const char *name = lua_tostring(state, 1);
	if (!ScriptSaves::validName(name))
		luaL_error(state, "Invalid episode save filename");
	return name;
}

int ScriptScheduler::fileExists(State *state) {
	const char *name = saveArgument(state);
	lua_pushboolean(state, owner(state)._scriptSaves.find(name) >= 0);
	return 1;
}

int ScriptScheduler::fileDelete(State *state) {
	auto &scheduler = owner(state);
	auto &saves = scheduler._scriptSaves;
	const char *name = saveArgument(state);
	const int index = saves.find(name);
	if (!saves.load.empty() || !saves.replace.empty() || !scheduler._saveRequest.empty() ||
	    index < 0 || !strcmp(name, ScriptSaves::kAuto))
		return luaL_error(state, "Expected a replaceable manual save");
	// Refresh can enumerate files immediately. Defer host I/O until the
	// end of the frame, when any accompanying SaveGame is also known.
	saves.replace = name;
	saves.replaceIndex = index;
	saves.files.remove_at(index);
	saves.cursor = -1;
	++scheduler._profileRevision;
	return 0;
}

int ScriptScheduler::loadGame(State *state) {
	auto &scheduler = owner(state);
	auto &saves = scheduler._scriptSaves;
	const char *name = saveArgument(state);
	if (!saves.load.empty() || !saves.replace.empty() || !scheduler._saveRequest.empty() || saves.find(name) < 0)
		return luaL_error(state, "Expected an available episode save");
	saves.load = name;
	return 0;
}

namespace {

struct Setting {
	const char *key;
	Preference::Type type;
	int low, high;
};

const char *const kSaveArrays[] = {"Saved Games", "Saved Game Dates", "Saved Game Scripts", "Saved Game Stories"};

uint64 fieldKey(const char *name) {
	return Preferences::hash(name, strlen(name));
}

const Setting kSettings[] = {
	{"Enable Subtitles", Preference::kBool, 0, 1},
	{"Enable Pop-Up Text", Preference::kBool, 0, 1},
	{"Windowed", Preference::kBool, 0, 1},
	{"Render Quality", Preference::kInt, 1, 9},
	{"Hint Level", Preference::kInt, 0, 4},
	{"Volume Music", Preference::kFloat, 0, 1},
	{"Volume Voice", Preference::kFloat, 0, 1},
	{"Volume Sound", Preference::kFloat, 0, 1},
	{"Volume Ambient", Preference::kFloat, 0, 1},
	{"Saved Game Page", Preference::kInt, 1, 10},
	{"Saved Game Slot", Preference::kInt, 1, 4}
};
static_assert(ARRAYSIZE(kSettings) == PlayerProfile::kSettingCount, "Incomplete preferences table");

bool validLabel(const Common::String &text, bool multiple) {
	if (text.size() > (multiple ? 2048u : 127u))
		return false;
	for (char c : text)
		if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
		    c != '_' && c != '-' && !(multiple && c == ' '))
			return false;
	return true;
}

bool matchesSetting(lua_State *state, const Preference &pref) {
	for (uint i = 0; i < PlayerProfile::kPage; ++i) {
		const auto &option = kSettings[i];
		if (pref.type != option.type || !exactString(state, 2, option.key))
			continue;
		if (option.type == Preference::kBool)
			return lua_type(state, 3) == LUA_TBOOLEAN && pref.integer == lua_toboolean(state, 3);
		if (lua_type(state, 3) != LUA_TNUMBER)
			return false;
		const double value = lua_tonumber(state, 3);
		return value >= option.low && value <= option.high &&
		       (option.type == Preference::kFloat ? pref.components[0] == float(value) : pref.integer == value);
	}
	if (!exactString(state, 2, "Fullscreen Size") || pref.type != Preference::kVector ||
	    pref.components[0] != kScreenWidth || pref.components[1] != kScreenHeight)
		return false;
	return exactString(state, 3, Common::String::format("%d x %d", kScreenWidth, kScreenHeight).c_str());
}

} // End of anonymous namespace

bool PlayerProfile::valid() const {
	for (uint i = 0; i < kSettingCount; ++i) {
		const auto &option = kSettings[i];
		const int upper = option.type == Preference::kFloat ? 10 : option.high;
		if (settings[i] != kUnset && (settings[i] < option.low || settings[i] > upper))
			return false;
	}
	if (saves.size() > ScriptSaves::kMaxFiles)
		return false;
	ScriptSaves::Names names;
	for (const auto &save : saves) {
		if ((!save.date.empty() && !ScriptSaves::validDate(save.date)) ||
		    !validLabel(save.script, false) || !validLabel(save.story, true))
			return false;
		names.push_back(save.name);
	}
	return ScriptSaves::validList(names);
}

bool PlayerProfile::encode(ByteBuffer &out) const {
	if (!valid())
		return false;
	ByteBuffer data((const byte *)"TTP1", 4);
	for (byte value : settings)
		data.push_back(value);
	data.push_back(saves.size());
	for (const auto &save : saves) {
		for (const auto *field : {&save.name, &save.date, &save.script, &save.story}) {
			data.push_back(byte(field->size()));
			data.push_back(byte(field->size() >> 8));
			for (char c : *field)
				data.push_back(byte(c));
		}
	}
	const uint size = data.size();
	if (size > kMaxBytes - 4)
		return false;
	data.resize(size + 4);
	WRITE_LE_UINT32(data.data() + size, Common::CRC32().crcFast(data.data(), size));
	out = Common::move(data);
	return true;
}

bool PlayerProfile::decode(const byte *data, uint size) {
	if (!data || size > kMaxBytes || size < 9 + sizeof(settings) || memcmp(data, "TTP1", 4))
		return false;
	size -= 4;
	if (READ_LE_UINT32(data + size) != Common::CRC32().crcFast(data, size))
		return false;
	PlayerProfile parsed;
	memcpy(parsed.settings, data + 4, sizeof(settings));
	uint pos = 4 + sizeof(settings);
	const uint count = data[pos++];
	if (count > ScriptSaves::kMaxFiles)
		return false;
	parsed.saves.resize(count);
	for (auto &save : parsed.saves) {
		for (auto *field : {&save.name, &save.date, &save.script, &save.story}) {
			if (size - pos < 2)
				return false;
			const uint length = READ_LE_UINT16(data + pos);
			pos += 2;
			if (length > size - pos || length > 2048 || memchr(data + pos, 0, length))
				return false;
			*field = Common::String((const char *)data + pos, length);
			pos += length;
		}
	}
	if (pos != size || !parsed.valid())
		return false;
	*this = Common::move(parsed);
	return true;
}

PlayerProfile ScriptScheduler::profile() const {
	PlayerProfile result;
	for (uint i = 0; i < ARRAYSIZE(kSettings); ++i) {
		const auto &option = kSettings[i];
		const auto found = _preferences.entries.find(fieldKey(option.key));
		if (found == _preferences.entries.end() || found->_value.type != option.type)
			continue;
		const auto &value = found->_value;
		if (option.type == Preference::kFloat) {
			const float level = value.components[0];
			if (level >= 0 && level <= 1)
				result.settings[i] = byte(level * 10 + .5f);
		} else if (value.integer >= option.low && value.integer <= option.high) {
			result.settings[i] = value.integer;
		}
	}

	// The Lua menu stores four parallel arrays, all indexed from zero.
	const PropertyValue *columns[ARRAYSIZE(kSaveArrays)];
	for (uint i = 0; i < ARRAYSIZE(kSaveArrays); ++i) {
		const auto found = _preferenceArrays.find(fieldKey(kSaveArrays[i]));
		if (found == _preferenceArrays.end() || (i && found->_value.strings.size() != columns[0]->strings.size()))
			return result;
		columns[i] = &found->_value;
	}
	for (uint i = 0; i < columns[0]->strings.size(); ++i) {
		const Common::String &name = columns[0]->strings[i];
		if (_scriptSaves.find(name.c_str()) >= 0)
			result.saves.push_back({name, columns[1]->strings[i], columns[2]->strings[i], columns[3]->strings[i]});
	}
	return result;
}

bool ScriptScheduler::applyProfile(const PlayerProfile &profile, uint32 budget, Diagnostic &error) {
	if (!profile.valid() || !_resources) {
		error.code = "profile";
		error.detail = "Invalid player preferences";
		return false;
	}
	if (_preferences.entries.empty() && !_preferences.load(*_resources, error))
		return false;
	Common::Array<WorldEvent> changes;
	for (uint i = 0; i < ARRAYSIZE(kSettings); ++i) {
		const auto &option = kSettings[i];
		const auto found = _preferences.entries.find(fieldKey(option.key));
		if (profile.settings[i] == PlayerProfile::kUnset || found == _preferences.entries.end() ||
		    found->_value.type != option.type)
			continue;
		auto &value = found->_value;
		WorldEvent event;
		event.kind = WorldEvent::kProperty;
		event.property = option.key;
		event.numeric = option.type != Preference::kBool;
		event.number = profile.settings[i];
		event.flag = profile.settings[i] != 0;
		if (option.type == Preference::kFloat) {
			event.number /= 10;
			if (value.components[0] == event.number)
				continue;
			value.components[0] = event.number;
		} else {
			if (value.integer == profile.settings[i])
				continue;
			value.integer = profile.settings[i];
		}
		if (i == PlayerProfile::kQuality)
			_renderQualityLevel = value.integer;
		changes.push_back(event);
	}
	// Keep the property objects themselves alive. A Lua proxy may already
	// be referring to one when the player restores a different checkpoint.
	for (uint i = 0; i < ARRAYSIZE(kSaveArrays); ++i) {
		const uint64 key = fieldKey(kSaveArrays[i]);
		const auto found = _preferences.entries.find(key);
		if (found == _preferences.entries.end() || found->_value.type != Preference::kArray)
			continue;
		auto &values = _preferenceArrays[key];
		values.type = PropertyValue::kStringArray;
		values.strings.clear();
		for (const auto &save : profile.saves) {
			if (_scriptSaves.find(save.name.c_str()) < 0)
				continue;
			const Common::String *fields[] = {&save.name, &save.date, &save.script, &save.story};
			values.strings.push_back(*fields[i]);
		}
	}
	_savedPreferences = _preferences.entries;
	_savedArrays = _preferenceArrays;
	for (const auto &event : changes) {
		Common::Array<Common::String> callbacks;
		const uint64 key = fieldKey(event.property.c_str());
		for (const auto &entry : _keyCallbacks)
			if (entry.owner == &_preferences && entry.key == key)
				callbacks.push_back(entry.name);
		for (const auto &name : callbacks)
			if (!callWorld(name, event, budget, error))
				return false;
	}
	return true;
}

int ScriptScheduler::registrySetValue(State *state) {
	auto &scheduler = owner(state);
	const auto &entries = scheduler._preferences.entries;
	const auto project = entries.find(Preferences::hash("Project Registry Key", 20));
	const Preference *value = findPreference(state);
	if (lua_gettop(state) != 3 || project == entries.end() || project->_value.type != Preference::kString ||
	    !exactString(state, 1, project->_value.string.c_str()) || !value || !matchesSetting(state, *value))
		return luaL_error(state, "Expected a matching project preference");
	// Keep this title's settings in its ScummVM profile. No script can
	// address arbitrary host registry keys or change another target.
	if (scheduler._savedPreferences.empty())
		scheduler._savedPreferences = entries;
	else
		scheduler._savedPreferences[Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2))] = *value;
	++scheduler._profileRevision;
	return 0;
}

int ScriptScheduler::savePreferences(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1 || scheduler.propertyCallbackOwner(state) != &scheduler._preferences)
		return luaL_error(state, "Save expects the current preferences");
	// Retain plain data across script environments. Handles and callbacks
	// stay with the originating Lua state.
	scheduler._savedPreferences = scheduler._preferences.entries;
	scheduler._savedArrays = scheduler._preferenceArrays;
	++scheduler._profileRevision;
	return 0;
}

} // End of namespace Telltale
