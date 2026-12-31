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

#ifndef TELLTALE_WALK_CYCLE_H
#define TELLTALE_WALK_CYCLE_H

#include "telltale/animation.h"
#include "telltale/cinematic.h"

namespace Telltale {

struct PropertySet;

// A walk may be a single animation or a chore with separate body and eye
// layers. Only the body interval sets the period of a complete stride.
struct WalkCycle {
	Common::String file;
	float duration = 0, speed = 0, timelineDuration = 0;
	Common::Array<float> contacts; // Sorted fractions of one stride.
	Cinematic chore;
	AnimationClip animation;
	ByteBuffer bytes;

	bool load(const ResourceStore &store, const Common::String &name, const PropertySet &props, Diagnostic &error);

private:
	friend struct WalkCycleTestAccess;
	static bool durationSupported(const CinematicResource *body, float duration);
public:
	bool hasLayeredTimeline() const { return timelineDuration > duration; }
};

class WalkClock {
public:
	// Advance once per script tick. Contact ages are in scene seconds,
	// oldest first, including contacts crossed during a long frame.
	bool advance(const WalkCycle &cycle, float delta, float distance, float minRate,
	             float fadeIn, float fadeOut, Common::Array<float> &ages);

	double phase() const { return _phase; }
	float weight() const { return _weight; }
	float timelineTime() const { return _timelineTime; }
	void resetTimeline() { _timelineTime = 0; }

private:
	double _phase = 0;
	float _weight = 0;
	float _timelineTime = 0;
};

} // End of namespace Telltale

#endif
