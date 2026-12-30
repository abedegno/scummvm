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

namespace Telltale {

using namespace Lua50;

namespace {

enum ContainerOperation {
	kCount, kRead, kName, kAppend, kReplace, kRemove, kClear
};

const char *const kOperations[] = {
	"ContainerGetNumElements", "ContainerGetElement", "ContainerGetElementName", "ContainerInsertElement",
	"ContainerSetElement", "ContainerRemoveElement", "ContainerClear"
};

} // End of anonymous namespace

void ScriptScheduler::installContainers(State *state) {
	for (uint i = 0; i < ARRAYSIZE(kOperations); ++i) {
		lua_pushvalue(state, 1);
		lua_pushnumber(state, i);
		lua_pushcclosure(state, containerAccess, 2);
		lua_setglobal(state, kOperations[i]);
	}
}

// All visible handles are empty Lua tables apart from __ScriptObject. Their
// identity in the private weak map is the only authority to access an array.
PropertyValue *ScriptScheduler::activeContainer(State *state, bool &writable) {
	writable = false;
	if (!lua_istable(state, 1))
		return nullptr;
	const PropertyValue *value = propertyHandle(state, 1);
	if (!value)
		return nullptr;
	if (value->type == PropertyValue::kChoreArray || value->type == PropertyValue::kSoundArray)
		if (auto *resource = fileProperty(value))
			return resource;
	for (auto &entry : _preferenceArrays)
		if (&entry._value == value) {
			writable = true;
			return &entry._value;
		}
	for (auto &object : _agentObjects) {
		if (!object.loaded || object.scene >= _scenes.size() || !_scenes[object.scene].active)
			continue;
		for (auto &entry : object.properties.entries) {
			if (&entry._value == value) {
				writable = value->type == PropertyValue::kStringArray || object.localizedKeys.contains(entry._key);
				if (value->type == PropertyValue::kStringArray || value->type == PropertyValue::kChoreArray ||
						value->type == PropertyValue::kSoundArray)
					return &entry._value;
				return nullptr;
			}
		}
	}
	return nullptr;
}

// A handle refers to the selected resource even after a local array
// is cleared or reordered. Never key these records by a mutable index.
PropertyValue *ScriptScheduler::containerResource(const PropertyValue &array, uint index) {
	for (auto &entry : _containerResources)
		if (entry.source == &array && entry.value.string == array.strings[index])
			return &entry.value;
	if (_containerResources.size() >= 4096)
		return nullptr;
	_containerResources.emplace_back();
	auto &entry = _containerResources.back();
	entry.source = &array;
	entry.value.type = array.type == PropertyValue::kChoreArray ? PropertyValue::kChoreHandle : PropertyValue::kSoundHandle;
	entry.value.string = array.strings[index];
	return &entry.value;
}

int ScriptScheduler::containerAccess(State *state) {
	auto &scheduler = owner(state);
	const int op = lua_tonumber(state, lua_upvalueindex(2));
	const int args[] = {1, 2, 2, 2, 3, 2, 1};
	// DCArray elements are unnamed. Generic copy helpers pass a third
	// argument even when the source has no keys.
	const bool unnamed = op == kAppend && lua_gettop(state) == 3 &&
		(lua_isnil(state, 3) || (lua_type(state, 3) == LUA_TSTRING && lua_strlen(state, 3) == 0));
	if (op < kCount || op > kClear || (!unnamed && lua_gettop(state) != args[op]))
		return luaL_error(state, "Invalid container arguments");
	bool writable;
	auto *value = scheduler.activeContainer(state, writable);
	if (!value)
		return luaL_error(state, "Expected an active container handle");

	auto &items = value->strings;
	if (op == kCount) {
		lua_pushnumber(state, items.size());
		return 1;
	}
	if (op != kRead && op != kName && !writable)
		return luaL_error(state, "Resource arrays are read-only");
	if (op == kClear) {
		items.clear();
		return 0;
	}

	uint index = items.size();
	if (op != kAppend) {
		const double n = lua_tonumber(state, 2);
		uint64 bits;
		memcpy(&bits, &n, sizeof(bits));
		if (lua_type(state, 2) != LUA_TNUMBER || (bits & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL ||
				n < 0 || n >= items.size() || n != (uint)n)
			return luaL_error(state, "Invalid container index");
		index = (uint)n;
	}

	if (op == kName) {
		lua_pushnil(state);
		return 1;
	}
	if (op == kRead) {
		if (value->type == PropertyValue::kStringArray) {
			lua_pushlstring(state, items[index].c_str(), items[index].size());
		} else {
			auto *handle = scheduler.containerResource(*value, index);
			if (!handle)
				return luaL_error(state, "Container resource limit exceeded");
			scheduler.pushPropertyHandle(state, *handle);
		}
		return 1;
	}
	if (op == kRemove) {
		items.remove_at(index);
		return 0;
	}

	if (op == kAppend && items.size() >= 1024)
		return luaL_error(state, "Container limit exceeded");
	const int slot = args[op];
	const PropertyValue *resource = nullptr;
	if (value->type == PropertyValue::kStringArray) {
		if (lua_type(state, slot) != LUA_TSTRING || lua_strlen(state, slot) > 4096)
			return luaL_error(state, "Invalid string container element");
	} else {
		const auto expected = value->type == PropertyValue::kChoreArray ?
				PropertyValue::kChoreHandle : PropertyValue::kSoundHandle;
		if (lua_istable(state, slot))
			resource = propertyHandle(state, slot);
		if (!resource || resource->type != expected || resource->string.empty() ||
		    (!scheduler.propertyOwner(resource) && !scheduler.fromPropertyFile(resource)))
			return luaL_error(state, "Expected a matching resource handle");
	}
	const Common::String text = resource ? resource->string : Common::String(lua_tostring(state, slot), lua_strlen(state, slot));
	if (op == kAppend)
		items.push_back(text);
	else
		items[index] = text;
	return 0;
}

} // End of namespace Telltale
