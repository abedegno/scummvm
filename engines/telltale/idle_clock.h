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


#ifndef TELLTALE_IDLE_CLOCK_H
#define TELLTALE_IDLE_CLOCK_H

#include "telltale/property_sets.h"

namespace Telltale {

// The same underlying time drives an owner's motion and its sound cues.
// A scene idle may start partway through its cycle. Use a stable agent key
// for reproducible variation without consuming the scripts' random stream.
class IdleClock {
public:
	bool configure(const PropertyValue *range, const PropertyValue *start, uint64 key) {
		IdleClock clock;
		if (range) {
			const float low = range->components[0], high = range->components[1];
			if (range->type != PropertyValue::kRange || !(low > 0 && low <= high && high <= 100))
				return false;
			clock._rate = low + (high - low) * ((key >> 48) / 65536.f);
		}
		if (start) {
			if (start->type != PropertyValue::kFloat)
				return false;
			if (start->components[0] < 0)
				clock._phase = (key & 0xffff) / 65536.f;
			else
				clock._offset = start->components[0];
		}
		*this = clock;
		return true;
	}

	// A chore or dialogue action explicitly sets the new idle's origin.
	void restart(float time) {
		*this = IdleClock();
		_origin = time;
	}

	float rate() const { return _rate; }
	float elapsed(float time, float duration) const {
		return (time > _origin ? time - _origin : 0) * _rate + _offset + _phase * duration;
	}

private:
	float _origin = 0, _rate = 1, _offset = 0, _phase = 0;
};

} // End of namespace Telltale

#endif
