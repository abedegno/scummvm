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

#ifndef TELLTALE_DIAGNOSTIC_H
#define TELLTALE_DIAGNOSTIC_H

#include "common/array.h"
#include "common/str.h"

namespace Telltale {

using ByteBuffer = Common::Array<byte>;

struct Diagnostic {
	Common::String code, resource, detail;
	uint32 prototype = 0xffffffff;
	uint32 pc = 0xffffffff;

	void clear() {
		code.clear();
		resource.clear();
		detail.clear();
		prototype = pc = 0xffffffff;
	}
};

struct ReadLimits {
	uint32 maxDecodedTableBytes = 16 * 1024 * 1024;
	uint32 maxMembers = 100000;
	uint32 maxNameBytes = 4096;
	uint32 maxMemberBytes = 64 * 1024 * 1024;
	uint32 maxBlockBytes = 1024 * 1024;
	uint32 maxCacheBytes = 8 * 1024 * 1024;
};

} // End of namespace Telltale

#endif
