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

#ifndef TELLTALE_LUA_CHUNK_H
#define TELLTALE_LUA_CHUNK_H

#include "telltale/diagnostic.h"

namespace Telltale {
namespace Lua50 { struct lua_State; }

bool validateTomiChunk(const ByteBuffer &bytes, const Common::String &resource, Diagnostic &error);
namespace Internal {
void tagScriptResource(Lua50::lua_State *state, const Common::String &resource);
bool loadTomiChunk(Lua50::lua_State *state, const ByteBuffer &bytes, const Common::String &resource, Diagnostic &error);
}
}

#endif
