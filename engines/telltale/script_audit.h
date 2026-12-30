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

#ifndef TELLTALE_SCRIPT_AUDIT_H
#define TELLTALE_SCRIPT_AUDIT_H

#include "common/hash-str.h"
#include "telltale/diagnostic.h"

namespace Telltale {

namespace Lua50 { struct lua_State; }
class Cinematic;
class DialogGraph;
class ResourceStore;

// Inspection never runs guest code. Tracing is an optional player diagnostic.
class ScriptAudit {
public:
	struct Call {
		Common::String name;
		int line, arguments; // -1 denotes an open argument list.
	};
	Common::Array<Call> calls;
	Common::HashMap<Common::String, bool> declared;

	static void traceBindings(Lua50::lua_State *state);

	bool inspectSource(const Common::String &source, Diagnostic &error);
	bool inspectModule(const ByteBuffer &bytes, const Common::String &name, Diagnostic &error);
	bool inspectGame(const ResourceStore &store, Diagnostic &error);

private:
	bool inspectCommand(const Common::String &text, const Common::String &origin, Diagnostic &error);
	bool inspectTimeline(const Cinematic &clip, const Common::String &name, Diagnostic &error);
	bool inspectDialog(const DialogGraph &graph, const Common::String &name, Diagnostic &error);
	void report(const Common::String &name) const;
};

} // End of namespace Telltale

#endif
