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

#ifndef TELLTALE_CINEMATIC_SOUND_H
#define TELLTALE_CINEMATIC_SOUND_H

#include "telltale/cinematic.h"

namespace Telltale {

struct CinematicCue {
	enum Type { kSFX, kSpeech, kMusic };
	Type type = kSFX;

	// Stable within one timeline. A stepped Time reset begins another occurrence.
	uint32 id = 0;
	uint32 resource = 0;
	uint32 targetIndex = 0xffffffff;
	uint32 flags = 0;
	uint32 language = 0;
	uint32 languageFlags = 0;
	Common::String member, target, speaker; // Text-only speech has no audio member.
	Common::String text, subtitle; // Raw catalog bytes and the line without stage directions.
	Common::String animation, phonemeTable;

	float start = 0, end = 0; // Half-open occurrence in chore seconds.
	float elapsed = 0;        // Source seconds from the authored Time channel.
	float gain = 0, pan = 0, pitch = 1;
};

class CinematicSound {
public:
	// Resolve member names without reading the audio streams. No borrowed references.
	bool load(const ResourceStore &store, const Cinematic &cinematic, Diagnostic &error);

	// Resolved media metadata, including text-only speech and omitted effects.
	const Common::Array<CinematicCue> &tracks() const { return _tracks; }

	// A valid silent frame returns an empty array. Failure leaves out unchanged.
	bool sample(float seconds, Common::Array<CinematicCue> &out) const;

private:
	struct Occurrence {
		uint32 track;
		float start, end;
	};

	Cinematic _cinematic;
	Common::Array<CinematicCue> _tracks;
	Common::Array<Occurrence> _occurrences;
};

} // End of namespace Telltale

#endif
