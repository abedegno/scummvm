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

#ifndef TELLTALE_MENU_TIMELINE_H
#define TELLTALE_MENU_TIMELINE_H

#include "telltale/chores.h"
#include "telltale/vector_track.h"

namespace Telltale {

struct CinematicCue;

struct MenuValue {
	enum Type { kFloat, kColor, kVector, kBool, kQuaternion, kString, kInt };
	Type type = kFloat;
	float components[4] = {};
	Common::String string;
	bool boolean = false;
	int32 integer = 0;
};

class MenuTimeline {
public:
	// A rejected chore leaves the previous timeline intact.
	bool parse(const ChoreDefinition &chore, Diagnostic &error);
	float duration() const { return _duration; }

	// Blocking transforms use the scene position and quaternion property keys.
	// Empty tracks leave the caller's scene value unchanged.
	bool sample(const Common::String &target, uint64 property, float seconds, MenuValue &out) const;

	// Only placed effects. The logic_sound play handle is a separate stepped property.
	bool sampleSounds(float seconds, Common::Array<CinematicCue> &out) const;

	// Replace out with play handle changes in (previous, seconds], including resets.
	// Use previous = -1 on the first tick to include the value held at time zero.
	void collectChanges(const Common::String &target, uint64 property, float previous, float seconds,
	                    Common::Array<MenuValue> &out) const;

private:
	struct Key {
		float time;
		uint32 tangent;
		MenuValue value;
	};

	struct Track {
		Common::String target;
		uint64 property;
		Common::Array<Key> keys;
		VectorTrack scale;
	};

	struct Sound {
		uint32 resource;
		Common::String member, target;
		float length, pan, pitch;
		Common::Array<Key> time, gain;
	};

	static float sampleControl(const Common::Array<Key> &keys, float seconds);
	class Reader;
	Common::Array<Track> _tracks;
	Common::Array<Sound> _sounds;
	float _duration = 0;
};

} // End of namespace Telltale

#endif
