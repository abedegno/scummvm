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

#ifndef TELLTALE_LEGAL_FADE_H
#define TELLTALE_LEGAL_FADE_H

#include "telltale/resources.h"

namespace Telltale {

struct ChoreDefinition;

// The black overlay holds its last key after playback ends.
class OverlayFade {
public:
	bool parse(const ChoreDefinition &chore, Diagnostic &error);
	float duration() const { return _duration; }
	float brightness(float elapsed) const;

private:
	float _duration = 0;
	bool _fadeOut = false;
};

// Chapter 1 legal card. A failed load leaves the previous timeline intact.
class LegalFade {
public:
	bool load(const ResourceStore &store, const Common::String &chore, Diagnostic &error);
	float duration() const { return _duration; }
	float brightness(float seconds) const;

private:
	float _duration = 0;
	float _fadeLength = 0;
};

} // End of namespace Telltale

#endif
