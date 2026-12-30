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


#include "telltale/replay.h"
#include "common/crc.h"
#include "common/endian.h"
#include "common/substream.h"

namespace Telltale {
namespace {

const uint kMaxEntries = 1024 * 1024;
const uint kMaxBytes = 16 * 1024 * 1024;
// Extended records carry a second length-prefixed name. Keep the original
// event tags and byte layout for saves with just one hit.
const byte kInputWithHidden = 4;
const byte kRolloverWithHidden = 7;

bool fits(float n) {
	uint32 bits;
	memcpy(&bits, &n, sizeof(bits));
	return (bits & 0x7fffffff) <= 0x7f7fffff && ((bits & 0x7fffffff) == 0 || (bits & 0x7f800000));
}

bool validName(const Common::String &name) {
	return name.size() <= 255 && !memchr(name.c_str(), 0, name.size());
}

bool validInput(const InputEvent &e) {
	return e.code <= 0xffff && e.phase <= 1 && fits(e.x) && fits(e.y) &&
	       fabs(e.x) <= 65536 && fabs(e.y) <= 65536 && validName(e.agent) && validName(e.hiddenAgent);
}

} // End of anonymous namespace

byte *ReplayLog::append(byte kind, uint size) {
	const uint offset = _data.size();
	if (_count >= kMaxEntries || size >= kMaxBytes - offset)
		return nullptr;
	_data.push_back(kind);
	for (uint i = 0; i < size; ++i)
		_data.push_back(0);
	++_count;
	return _data.data() + offset + 1;
}

bool ReplayLog::frame(float time) {
	if (!fits(time) || time < _duration || time > 86400)
		return false;
	byte *p = append(kFrame, 4);
	if (!p)
		return false;
	WRITE_LE_FLOAT32(p, time);
	_duration = time;
	return true;
}

bool ReplayLog::mouse(int x, int y) {
	if (x < -32768 || x > 32767 || y < -32768 || y > 32767)
		return false;
	byte *p = append(kMouse, 4);
	if (!p)
		return false;
	WRITE_LE_UINT16(p, uint16(x));
	WRITE_LE_UINT16(p + 2, uint16(y));
	return true;
}

bool ReplayLog::rollover(const Common::String &name, const Common::String &under) {
	if (!validName(name) || !validName(under))
		return false;
	const uint extra = under.empty() ? 0 : 1 + under.size();
	byte *p = append(extra ? kRolloverWithHidden : byte(kRollover), 1 + name.size() + extra);
	if (!p)
		return false;
	*p++ = name.size();
	memcpy(p, name.c_str(), name.size());
	if (extra) {
		p += name.size();
		*p++ = under.size();
		memcpy(p, under.c_str(), under.size());
	}
	return true;
}

bool ReplayLog::input(const InputEvent &event) {
	if (!validInput(event))
		return false;
	const uint extra = event.hiddenAgent.empty() ? 0 : 1 + event.hiddenAgent.size();
	byte *p = append(extra ? kInputWithHidden : byte(kInput), 12 + event.agent.size() + extra);
	if (!p)
		return false;
	WRITE_LE_UINT16(p, event.code);
	p[2] = event.phase;
	WRITE_LE_FLOAT32(p + 3, event.x);
	WRITE_LE_FLOAT32(p + 7, event.y);
	p[11] = event.agent.size();
	memcpy(p + 12, event.agent.c_str(), event.agent.size());
	if (extra) {
		p += 12 + event.agent.size();
		*p++ = event.hiddenAgent.size();
		memcpy(p, event.hiddenAgent.c_str(), event.hiddenAgent.size());
	}
	return true;
}

bool ReplayLog::saveFiles(const ScriptSaves::Names &files) {
	if (!ScriptSaves::validList(files))
		return false;
	uint size = 1;
	for (const auto &name : files)
		size += 1 + name.size();
	byte *p = append(kSaveFiles, size);
	if (!p)
		return false;
	*p++ = files.size();
	for (const auto &name : files) {
		*p++ = name.size();
		memcpy(p, name.c_str(), name.size());
		p += name.size();
	}
	return true;
}

bool ReplayLog::date(const Common::String &value) {
	if (!ScriptSaves::validDate(value))
		return false;
	byte *p = append(kDate, value.size());
	if (!p)
		return false;
	memcpy(p, value.c_str(), value.size());
	return true;
}

bool ReplayLog::profile(const PlayerProfile &value) {
	ByteBuffer encoded;
	if (!value.encode(encoded))
		return false;
	byte *p = append(kProfile, 4 + encoded.size());
	if (!p)
		return false;
	WRITE_LE_UINT32(p, encoded.size());
	memcpy(p + 4, encoded.data(), encoded.size());
	return true;
}

ReplayLog ReplayLog::completed() const {
	// An input handler may open the menu partway through a frame. Never
	// include those pending actions in the manual save it creates.
	ReplayLog result;
	uint pos = 0, end = 0, count = 0;
	Event event;
	while (next(pos, event)) {
		++count;
		if (event.kind == kFrame) {
			end = pos;
			result._count = count;
			result._duration = event.time;
		}
	}
	if (end)
		result._data.assign(_data.begin(), _data.begin() + end);
	return result;
}

uint ReplayLog::frameEnd(float through) const {
	// The engine records input before the tick that consumes it. Looking
	// ahead prevents a rewind from including the next frame's button press.
	Event event;
	uint pos = 0, end = 0;
	while (next(pos, event)) {
		if (event.kind != kFrame)
			continue;
		if (!(event.time <= through))
			break;
		end = pos;
	}
	return end;
}

bool ReplayLog::next(uint &pos, Event &event) const {
	if (pos >= _data.size())
		return false;
	const byte *p = _data.data() + pos;
	const uint remaining = _data.size() - pos - 1;
	const bool hidden = *p == kInputWithHidden || *p == kRolloverWithHidden;
	const byte kind = *p == kInputWithHidden ? byte(kInput) : *p == kRolloverWithHidden ? byte(kRollover) : *p;
	++p;
	if (kind > kDate && kind != kProfile)
		return false;
	event = Event();
	event.kind = Kind(kind);
	if (kind == kProfile) {
		if (remaining < 4)
			return false;
		const uint size = READ_LE_UINT32(p);
		if (size > remaining - 4 || !event.profile.decode(p + 4, size))
			return false;
		pos += 5 + size;
		return true;
	}
	if (kind == kDate) {
		if (remaining < 19)
			return false;
		event.date = Common::String(reinterpret_cast<const char *>(p), 19);
		if (!ScriptSaves::validDate(event.date))
			return false;
		pos += 20;
		return true;
	}
	if (kind == kSaveFiles) {
		if (!remaining || *p > ScriptSaves::kMaxFiles)
			return false;
		uint offset = 1;
		for (uint i = 0; i < *p; ++i) {
			if (offset >= remaining || p[offset] > remaining - offset - 1)
				return false;
			event.files.push_back(Common::String(reinterpret_cast<const char *>(p + offset + 1), p[offset]));
			offset += 1 + p[offset];
		}
		if (!ScriptSaves::validList(event.files))
			return false;
		pos += 1 + offset;
		return true;
	}
	if (kind == kFrame || kind == kMouse) {
		if (remaining < 4)
			return false;
		if (kind == kFrame) {
			event.time = READ_LE_FLOAT32(p);
			if (!fits(event.time) || event.time < 0 || event.time > 86400)
				return false;
		} else {
			event.mouseX = int16(READ_LE_UINT16(p));
			event.mouseY = int16(READ_LE_UINT16(p + 2));
		}
		pos += 5;
		return true;
	}
	const uint prefix = kind == kInput ? 12 : 1;
	if (remaining < prefix || p[prefix - 1] > remaining - prefix)
		return false;
	if (kind == kInput) {
		event.input.code = READ_LE_UINT16(p);
		event.input.phase = p[2];
		event.input.x = READ_LE_FLOAT32(p + 3);
		event.input.y = READ_LE_FLOAT32(p + 7);
	}
	event.input.agent = Common::String(reinterpret_cast<const char *>(p + prefix), p[prefix - 1]);
	uint length = prefix + event.input.agent.size();
	if (hidden) {
		if (length >= remaining || !p[length] || p[length] > remaining - length - 1)
			return false;
		event.input.hiddenAgent = Common::String(reinterpret_cast<const char *>(p + length + 1), p[length]);
		length += 1 + p[length];
	}
	if (!validInput(event.input))
		return false;
	pos += 1 + length;
	return true;
}

bool ReplayLog::write(Common::WriteStream &stream) const {
	if (!_count || _data.empty())
		return false;
	stream.write("TTR1", 4);
	stream.writeUint32LE(_count);
	stream.writeUint32LE(_data.size());
	stream.writeUint32LE(Common::CRC32().crcFast(_data.data(), _data.size()));
	return stream.write(_data.data(), _data.size()) == _data.size() && !stream.err();
}

bool ReplayLog::readSlot(Common::SeekableReadStream &stream) {
	// Engine::saveGameState appends the ScummVM extended save header
	// and its starting offset. Keep standalone replay validation strict.
	const int64 size = stream.size();
	if (size < 26 || !stream.seek(size - 4))
		return false;
	const uint32 end = stream.readUint32LE();
	char signature[6];
	if (end < 16 || end > kMaxBytes + 16 || end > size - 10 || !stream.seek(end) ||
	    stream.read(signature, sizeof(signature)) != sizeof(signature) || memcmp(signature, "SVMCR", 6))
		return false;
	Common::SeekableSubReadStream payload(&stream, 0, end);
	return read(payload);
}

bool ReplayLog::read(Common::SeekableReadStream &stream) {
	byte header[16];
	if (stream.read(header, sizeof(header)) != sizeof(header) || memcmp(header, "TTR1", 4))
		return false;
	const uint32 count = READ_LE_UINT32(header + 4);
	const uint32 size = READ_LE_UINT32(header + 8);
	if (!count || count > kMaxEntries || !size || size > kMaxBytes || stream.size() - stream.pos() != size)
		return false;

	ReplayLog staged;
	staged._data.resize(size);
	if (stream.read(staged._data.data(), size) != size || stream.err() ||
			READ_LE_UINT32(header + 12) != Common::CRC32().crcFast(staged._data.data(), size))
		return false;
	uint pos = 0;
	Event event;
	for (uint i = 0; i < count; ++i) {
		if (!staged.next(pos, event))
			return false;
		if (event.kind == kFrame) {
			if (event.time < staged._duration)
				return false;
			staged._duration = event.time;
		}
	}
	if (pos != size)
		return false;
	staged._count = count;
	*this = Common::move(staged);
	return true;
}

} // End of namespace Telltale
