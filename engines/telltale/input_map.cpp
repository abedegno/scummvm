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

#include "common/endian.h"
#include "telltale/input_map.h"

namespace Telltale {
namespace {

const uint kMaxMapBytes = 65536;

bool fail(Diagnostic &error, const char *detail) {
	error.code = "input_map";
	error.detail = detail;
	return false;
}

bool validName(const Common::String &name) {
	return name.size() > 5 && name.size() <= 255 && Internal::isAsciiResourceName(name) &&
	       name[0] != '.' && name.hasSuffixIgnoreCase(".imap");
}

bool readString(const ByteBuffer &bytes, uint &pos, Common::String &result) {
	if (bytes.size() - pos < 4)
		return false;
	const uint length = READ_LE_UINT32(bytes.data() + pos);
	pos += 4;
	if (!length || length > 255 || length > bytes.size() - pos)
		return false;
	result = Common::String((const char *)bytes.data() + pos, length);
	pos += length;
	return true;
}

bool validCallback(const Common::String &name) {
	for (uint i = 0; i < name.size(); ++i) {
		const byte c = name[i];
		if (c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
		    !(i && c >= '0' && c <= '9'))
			return false;
	}
	return true;
}

} // End of anonymous namespace

bool InputMap::load(const ResourceStore &store, const Common::String &name, Diagnostic &error) {
	error.clear();
	error.resource = name;
	if (!validName(name))
		return fail(error, "Invalid input map name");
	ByteBuffer bytes;
	Common::String archive;
	if (!store.read(Common::Path(name), bytes, archive, error, kMaxMapBytes))
		return false;
	InputMap parsed;
	if (!parsed.parse(bytes, error)) {
		error.resource = name;
		return false;
	}
	if (!name.equalsIgnoreCase(parsed.name())) {
		error.resource = name;
		return fail(error, "Mismatched input map filename");
	}
	*this = Common::move(parsed);
	return true;
}

bool InputMap::parse(const ByteBuffer &bytes, Diagnostic &error) {
	error.clear();
	if (bytes.size() < 32 || bytes.size() > kMaxMapBytes)
		return fail(error, "Invalid input map size");
	const byte *data = bytes.data();
	if (memcmp(data, "ERTM", 4) || READ_LE_UINT32(data + 4) != 2 ||
	    READ_LE_UINT64(data + 8) != 0xe4e87e07690a89e6ULL || READ_LE_UINT32(data + 16) != 0x4b417cda ||
	    READ_LE_UINT64(data + 20) != 0xfc21c32667fc91b4ULL || READ_LE_UINT32(data + 28) != 0xf88368fa)
		return fail(error, "Unsupported input map descriptors");

	uint pos = 32;
	InputMap staged;
	if (!readString(bytes, pos, staged._name) || !validName(staged._name) || bytes.size() - pos < 4)
		return fail(error, "Invalid input map header");
	const uint32 count = READ_LE_UINT32(data + pos);
	pos += 4;
	if (count > 1024 || count > (bytes.size() - pos) / 13)
		return fail(error, "Invalid input binding count");
	for (uint i = 0; i < count; ++i) {
		if (bytes.size() - pos < 8)
			return fail(error, "Truncated input event");
		Binding binding;
		binding.code = READ_LE_UINT32(data + pos);
		binding.phase = READ_LE_UINT32(data + pos + 4);
		pos += 8;
		if (binding.phase > 1 || !readString(bytes, pos, binding.callback) ||
		    !validCallback(binding.callback) || !staged.action(binding.code, binding.phase).empty())
			return fail(error, "Invalid or duplicate input binding");
		staged._bindings.push_back(binding);
	}
	if (pos != bytes.size())
		return fail(error, "Unexpected trailing input map data");
	*this = Common::move(staged);
	return true;
}

Common::String InputMap::action(uint32 code, uint32 phase) const {
	for (const Binding &binding : _bindings) {
		if (binding.code == code && binding.phase == phase)
			return binding.callback;
	}
	return Common::String();
}

} // End of namespace Telltale
