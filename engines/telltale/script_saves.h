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

#ifndef TELLTALE_SCRIPT_SAVES_H
#define TELLTALE_SCRIPT_SAVES_H

#include "common/array.h"
#include "common/str.h"
#include "telltale/diagnostic.h"

namespace Telltale {

// A script only sees its own save basenames. Replaying a session reconstructs
// this list without any filesystem access or writes to the live profile.
struct ScriptSaves {
	enum { kMaxFiles = 40 };
	using Names = Common::Array<Common::String>;
	static const char kAuto[];
	static bool validDate(const Common::String &date);
	static bool validName(const Common::String &name);
	static bool validList(const Names &names);
	int find(const char *name) const;
	bool record(const Common::String &name);

	Names files;
	int cursor = -1;
	uint replaceIndex = 0;
	Common::String load, replace, date;
};

// Only numeric menu options and the identifiers used by the game's save
// browser cross between sessions. All other defaults come from the archives.
struct PlayerProfile {
	enum {
		kSubtitles, kPopUp, kWindowed, kQuality, kHints, kMusic, kVoice, kSound, kAmbient,
		kPage, kSlot, kSettingCount, kUnset = 255, kMaxBytes = 96 * 1024
	};
	struct Save {
		Common::String name, date, script, story;
	};

	PlayerProfile() { memset(settings, kUnset, sizeof(settings)); }
	bool valid() const;
	bool encode(ByteBuffer &out) const;
	bool decode(const byte *data, uint size);

	byte settings[kSettingCount];
	Common::Array<Save> saves;
};

} // End of namespace Telltale

#endif
