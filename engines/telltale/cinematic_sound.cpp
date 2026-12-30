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

#include "common/textconsole.h"
#include "common/util.h"
#include "telltale/cinematic_sound.h"
#include "telltale/ui_text.h"

namespace Telltale {
namespace {

const uint64 kContribution = 0x9bd341586e7fb5f6ULL;
const uint64 kPan = 0xd4ea83fdb828a5beULL;
const uint64 kPitch = 0xa3795043d4771e81ULL;
const uint64 kPhonemeTable = 0x1641e320e6ab658dULL;

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "cinematic_sound";
	error.resource = name;
	error.detail = detail;
	return false;
}

bool languageId(const Common::String &stem, uint32 &id) {
	if (stem.empty() || stem[0] == '0' || stem.size() > 10)
		return false;
	uint64 value = 0;
	for (char c : stem) {
		if (c < '0' || c > '9')
			return false;
		value = value * 10 + (c - '0');
	}
	if (value >= 0xffffffffU)
		return false;
	id = (uint32)value;
	return true;
}

bool subtitle(const Common::String &text, Common::String &out) {
	// Stage directions and expression changes remain in the raw entry.
	char close = 0;
	for (char c : text) {
		if (c == '[' || c == '{') {
			if (close)
				return false;
			close = c == '[' ? ']' : '}';
		} else if (c == ']' || c == '}') {
			if (c != close)
				return false;
			close = 0;
		} else if (!close) {
			out += c;
		}
	}
	out.trim();
	return !close;
}

bool describe(const ResourceStore &store, const CinematicResource &resource, LanguageCatalog &catalog,
              CinematicCue &cue, Diagnostic &error) {
	const Common::String &ref = resource.reference;
	cue.flags = resource.flags;
	if (resource.type == CinematicResource::kSound) {
		cue.type = resource.flags == 4 ? CinematicCue::kMusic : CinematicCue::kSFX;
		cue.member = ref.substr(0, ref.size() - 4) + ".aud";
		return true;
	}

	const Common::String stem = ref.substr(0, ref.size() - 8);
	if (!languageId(stem, cue.language))
		return fail(error, ref, "Invalid decimal language reference");
	if (!catalog.size() && !catalog.load(store, error))
		return false;
	const LanguageEntry *entry = catalog.find(cue.language);
	if (!entry || entry->speaker.empty())
		return fail(error, ref, "Missing language entry or speaker");
	cue.type = CinematicCue::kSpeech;
	cue.languageFlags = entry->flags;
	cue.speaker = entry->speaker;
	cue.text = entry->text;
	if (!subtitle(entry->text, cue.subtitle))
		return fail(error, ref, "Unbalanced language annotations");
	cue.member = (entry->voice.empty() ? stem : entry->voice.substr(0, entry->voice.size() - 4)) + ".aud";
	cue.animation = entry->animation.empty() ? stem + ".anm" : entry->animation;
	return true;
}

Common::String voiceName(const Common::String &member) {
	const Common::String stem = member.substr(0, member.size() - 4);
	uint32 id;
	return languageId(stem, id) ? stem + ".vox" : Common::String();
}

bool resolve(const ResourceStore &store, const LanguageCatalog &catalog, Common::Array<CinematicCue> &tracks, Diagnostic &error) {
	for (CinematicCue &cue : tracks) {
		const Common::String audio = store.memberName(cue.member);
		const Common::String voice = store.memberName(voiceName(cue.member));
		const Common::String animation = store.memberName(cue.animation);
		const bool hasVoice = !voice.empty();
		if (audio.empty() && !hasVoice) {
			// Some lines have text and timing but neither of the implicit
			// numbered assets. Keep their subtitle events. An explicit
			// override, or a companion animation, still requires a voice.
			if (cue.type == CinematicCue::kSpeech && !cue.subtitle.empty()) {
				const LanguageEntry *line = catalog.find(cue.language);
				if (line && line->voice.empty() && line->animation.empty() && animation.empty()) {
					cue.member.clear();
					cue.animation.clear();
					continue;
				}
			}
			// Some retail chores reference foley omitted from the sound
			// archive. Preserve every other track and its occurrence ID.
			if (cue.type != CinematicCue::kSFX)
				return fail(error, cue.member, "Missing cinematic sound member");
			warning("Telltale: Missing sound effect %s", cue.member.c_str());
			cue.member.clear();
			continue;
		}
		if (!audio.empty() && hasVoice)
			return fail(error, cue.member, "Ambiguous cinematic sound member");
		cue.member = hasVoice ? voice : audio;
		if (!cue.animation.empty()) {
			// Some numeric voice members have no companion animation.
			if (animation.empty() && !catalog.find(cue.language)->animation.empty())
				return fail(error, cue.animation, "Missing language animation override");
			cue.animation = animation;
		}
	}
	return true;
}

} // End of anonymous namespace

bool CinematicSound::load(const ResourceStore &store, const Cinematic &cinematic, Diagnostic &error) {
	error.clear();
	if (!cinematic.duration())
		return fail(error, cinematic.scene(), "Expected a parsed cinematic");

	const auto &resources = cinematic.resources();
	Common::Array<uint32> owners(resources.size(), 0xffffffff);
	for (uint i = 0; i < cinematic.targets().size(); ++i) {
		for (uint index : cinematic.targets()[i].resources) {
			const CinematicResource &r = resources[index];
			if (r.type != CinematicResource::kSound && r.type != CinematicResource::kLanguage)
				continue;
			if (owners[index] != 0xffffffff)
				return fail(error, r.reference, "Multiple targets for a sound resource");
			owners[index] = i;
		}
	}

	LanguageCatalog catalog;
	Common::Array<CinematicCue> tracks;
	Common::Array<Occurrence> occurrences;
	for (uint index = 0; index < resources.size(); ++index) {
		const CinematicResource &r = resources[index];
		if (owners[index] == 0xffffffff || r.intervals.empty())
			continue;
		CinematicCue cue;
		cue.resource = index;
		cue.targetIndex = owners[index];
		cue.target = cinematic.targets()[cue.targetIndex].name;
		if (!describe(store, r, catalog, cue, error))
			return false;

		// Cinematic validates the first control as normalized Time. Its stepped
		// 1-to-0 resets may occur between two adjacent float timestamps.
		const auto &keys = r.channels[0].keys;
		uint next = 0;
		for (const auto &interval : r.intervals) {
			float start = interval.start;
			const uint first = next;
			while (next < keys.size() && keys[next].time <= interval.end) {
				if (interval.looping && next > first && keys[next - 1].tangent == 1 &&
				    keys[next - 1].value.components[0] == 1 && keys[next].value.components[0] == 0) {
					occurrences.push_back({tracks.size(), start, keys[next].time});
					start = keys[next].time;
				}
				++next;
			}
			if (start < interval.end)
				occurrences.push_back({tracks.size(), start, interval.end});
		}
		tracks.push_back(Common::move(cue));
	}
	if (!tracks.empty() && !resolve(store, catalog, tracks, error))
		return false;
	_cinematic = cinematic;
	_tracks.swap(tracks);
	_occurrences.swap(occurrences);
	return true;
}

bool CinematicSound::sample(float seconds, Common::Array<CinematicCue> &out) const {
	// Check the sign before a floating-point comparison can round a negative
	// subnormal to zero. Both encodings of zero select the first frame.
	uint32 raw;
	memcpy(&raw, &seconds, sizeof(raw));
	const volatile uint32 bits = raw;
	if (!_cinematic.duration() || (bits & 0x7f800000U) == 0x7f800000U)
		return false;
	if (bits > 0x80000000U || seconds >= _cinematic.duration()) {
		out.clear();
		return true;
	}

	Common::Array<CinematicCue> active;
	for (uint i = 0; i < _occurrences.size(); ++i) {
		const Occurrence &occurrence = _occurrences[i];
		const auto &track = _tracks[occurrence.track];
		if (seconds < occurrence.start || seconds >= occurrence.end || (track.member.empty() && track.type != CinematicCue::kSpeech))
			continue;
		CinematicCue cue = track;
		cue.id = i + 1;
		cue.start = occurrence.start;
		cue.end = occurrence.end;
		MenuValue value;
		if (!_cinematic.localTime(cue.resource, seconds, cue.elapsed) ||
		    !_cinematic.sampleResource(cue.resource, kContribution, seconds, value))
			return false;
		cue.gain = CLIP(value.components[0], 0.0f, 1.0f);
		if (_cinematic.sampleResource(cue.resource, kPan, seconds, value))
			cue.pan = CLIP(value.components[0], -1.0f, 1.0f);
		if (_cinematic.sampleResource(cue.resource, kPitch, seconds, value))
			cue.pitch = CLIP(value.components[0], 0.0f, 2.0f);
		if (cue.type == CinematicCue::kSpeech) {
			// Until a dialog explicitly selects a table, the current
			// actor expression supplies it.
			const auto *table = _cinematic.heldKey(cue.targetIndex, kPhonemeTable, seconds);
			if (table && table->time <= seconds)
				cue.phonemeTable = table->value.string;
		}
		active.push_back(Common::move(cue));
	}
	out.swap(active);
	return true;
}

} // End of namespace Telltale
