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

#ifndef TELLTALE_INPUT_MAP_H
#define TELLTALE_INPUT_MAP_H

#include "telltale/resources.h"

namespace Telltale {

struct InputEvent {
	uint32 code = 0;
	uint32 phase = 0;
	Common::String agent;
	Common::String hiddenAgent; // A hidden hit region beneath the visible input target.
	float x = 0, y = 0;
};

class InputMap {
public:
	bool parse(const ByteBuffer &bytes, Diagnostic &error);
	bool load(const ResourceStore &store, const Common::String &name, Diagnostic &error);
	const Common::String &name() const { return _name; }
	Common::String action(uint32 code, uint32 phase) const;

private:
	friend class ScriptAudit;
	struct Binding {
		uint32 code;
		uint32 phase;
		Common::String callback;
	};

	Common::String _name;
	Common::Array<Binding> _bindings;
};

} // End of namespace Telltale

#endif
