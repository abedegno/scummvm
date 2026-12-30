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

#ifndef TELLTALE_MENU_IDLE_H
#define TELLTALE_MENU_IDLE_H

#include "telltale/chores.h"
#include "telltale/scene_inline.h"

namespace Telltale {

struct MenuIdleSample {
	float alpha = 1;
	float offsetU = 0;
	SceneInlineVector position;
	SceneInlineQuaternion rotation;
	bool transform = false;
};

class MenuIdle {
public:
	bool parse(const ChoreDefinition &chore, Diagnostic &error);
	float duration() const { return _curve.empty() ? 0 : _duration; }

	// Loop on the authored duration. A spark pose replaces the local transform.
	bool sample(float seconds, MenuIdleSample &out) const;

private:
	struct Key {
		float time;
		uint32 tangent;
		float value[3] = {};
	};

	class Reader;
	static float interpolate(const Common::Array<Key> &keys, float t, uint axis);

	float _duration = 0;
	bool _texture = false;
	Common::Array<Key> _curve;
	Common::Array<Key> _positions;
	SceneInlineQuaternion _rotation;
};

} // End of namespace Telltale

#endif
