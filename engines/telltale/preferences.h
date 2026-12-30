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


#ifndef TELLTALE_PREFERENCES_H
#define TELLTALE_PREFERENCES_H

#include "telltale/resources.h"

namespace Telltale {

struct Preference {
	enum Type { kBool, kInt, kFloat, kString, kVector, kRange, kColor, kRect, kPropertyHandle,
		kDialogHandle, kSoundHandle, kArray, kSet, kMap };
	Type type;
	bool localized = false;
	int32 integer = 0;
	float components[4] = {};
	Common::String string;
};

class Preferences {
public:
	using Entries = Common::HashMap<uint64, Preference>;
	static uint64 hash(const char *text, uint size);
	bool load(const ResourceStore &resources, Diagnostic &error);
	static bool parse(const ByteBuffer &bytes, Entries &entries);
	Entries entries;
	bool excludeFromSaveGames = false;
};

} // End of namespace Telltale
#endif
