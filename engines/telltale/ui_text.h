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

#ifndef TELLTALE_UI_TEXT_H
#define TELLTALE_UI_TEXT_H

#include "telltale/resources.h"

namespace Telltale {

struct LanguageEntry {
	// Dialogs and .langres references use the map key, not the embedded record ID.
	uint32 id = 0;
	uint32 record = 0;
	Common::String speaker, text;
	Common::String animation, voice;
	bool tags[3] = {};
	uint32 flags = 0;

	bool displayText(Common::String &out) const;
};

class LanguageCatalog {
public:
	bool parse(const ByteBuffer &bytes, Diagnostic &error);
	bool load(const ResourceStore &store, Diagnostic &error);
	uint size() const { return _entries.size(); }

	// A failed reload preserves the catalog and previously returned entries.
	const LanguageEntry *find(uint32 id) const;

private:
	Common::Array<LanguageEntry> _entries;
};

class UITextReader {
public:
	// The original single-byte text is returned only after both resources validate.
	static bool lookup(const ResourceStore &store, const Common::String &dialog, const Common::String &key,
	                   Common::String &out, Diagnostic &error);
};

} // End of namespace Telltale

#endif
