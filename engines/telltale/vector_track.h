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

#ifndef TELLTALE_VECTOR_TRACK_H
#define TELLTALE_VECTOR_TRACK_H

#include "telltale/chores.h"
#include "telltale/scene_inline.h"

namespace Telltale {

class VectorTrack {
public:
	// Four-bit range codes in CompressedVector3Keys2. Code 15 is a literal.
	static const float kVectorRanges[15];

	// The payload excludes the property flags and the interval count.
	bool parse(const byte *data, uint32 size, bool single, Diagnostic &error);
	bool parseCinematic(const byte *data, uint32 size, Diagnostic &error);
	bool parseButton(const ChoreDefinition &chore, Diagnostic &error);
	bool sample(float seconds, SceneInlineVector &out) const;
	uint keyCount() const { return _keys.size(); }
	// Time of the last decoded key, independent of the enclosing chore length.
	float duration() const { return _keys.empty() ? 0 : _keys.back().time; }

private:
	struct Key {
		float time = 0;
		float components[3] = {};
		uint tangent = 2;
	};

	bool readPacked(const byte *data, uint32 size, bool cinematic);
	Common::Array<Key> _keys;
};

} // End of namespace Telltale

#endif
