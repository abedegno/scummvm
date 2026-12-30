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


#ifndef TELLTALE_REPLAY_H
#define TELLTALE_REPLAY_H

#include "common/stream.h"
#include "telltale/input_map.h"
#include "telltale/script_saves.h"

namespace Telltale {

// Record host inputs, including clock samples and the guest's virtual
// save directory. Never serialize mounted resources or VM memory.
class ReplayLog {
public:
	enum Kind { kFrame, kMouse, kRollover, kInput, kSaveFiles = 5, kDate, kProfile = 8 };
	struct Event {
		Kind kind = kFrame;
		float time = 0;
		int mouseX = 0, mouseY = 0;
		InputEvent input;
		ScriptSaves::Names files;
		Common::String date;
		PlayerProfile profile;
	};

	bool frame(float time);
	bool mouse(int x, int y);
	bool rollover(const Common::String &name, const Common::String &under = Common::String());
	bool input(const InputEvent &event);
	bool saveFiles(const ScriptSaves::Names &files);
	bool date(const Common::String &value);
	bool profile(const PlayerProfile &value);
	ReplayLog completed() const;

	float duration() const { return _duration; }
	uint count() const { return _count; }
	// Byte offset just past the last complete frame at or before through.
	uint frameEnd(float through) const;
	bool next(uint &pos, Event &event) const;
	bool read(Common::SeekableReadStream &stream);
	bool readSlot(Common::SeekableReadStream &stream);
	bool write(Common::WriteStream &stream) const;

private:
	byte *append(byte kind, uint size);
	ByteBuffer _data;
	float _duration = 0;
	uint _count = 0;
};

} // End of namespace Telltale

#endif
