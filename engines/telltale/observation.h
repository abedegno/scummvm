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


#ifndef TELLTALE_OBSERVATION_H
#define TELLTALE_OBSERVATION_H

#include "common/array.h"
#include "common/str.h"

namespace Telltale {

// Values returned by the live game's getters. No scene or inventory names
// come from the comparison scenario.
struct GameObservation {
	Common::String mode, script, scene, camera, sceneDialog, music, ambient;
	Common::Array<Common::String> inventory;
	int act = 0;
	bool inventoryOpen = false, inventoryEnabled = false;
	bool enteredPrologue = false, enteredBeach = false, enteredDock = false;
};

} // End of namespace Telltale

#endif
