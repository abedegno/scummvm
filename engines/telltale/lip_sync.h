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

#ifndef TELLTALE_LIP_SYNC_H
#define TELLTALE_LIP_SYNC_H

#include "telltale/animation.h"

namespace Telltale {

struct CinematicCue;

class LipSync {
public:
	// The caller resolves the active actor or expression table.
	bool load(const ResourceStore &store, const CinematicCue &cue, Diagnostic &error);

	bool loadTable(const ResourceStore &store, const Common::String &name, Diagnostic &error);
	bool sample(const LipTrack &track, float seconds, Common::Array<AnimationPose> &out, Diagnostic &error) const;

	// Use source seconds (cue.elapsed). An inactive frame has no poses.
	bool sample(float seconds, Common::Array<AnimationPose> &out, Diagnostic &error) const;

private:
	LipTrack _track;
	Common::Array<Common::Array<AnimationPose>> _poses;
};

} // End of namespace Telltale

#endif
