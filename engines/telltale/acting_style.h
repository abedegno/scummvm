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

#ifndef TELLTALE_ACTING_STYLE_H
#define TELLTALE_ACTING_STYLE_H

#include "common/hash-str.h"
#include "telltale/diagnostic.h"

namespace Telltale {

class ActingStyle {
public:
	bool parse(const ByteBuffer &source, const Common::String &name, Diagnostic &error);

	// An unknown expression or an unbound default variation leaves out unchanged.
	bool idle(const Common::String &expression, Common::String &out) const;

private:
	Common::StringMap _idles;
};

} // End of namespace Telltale

#endif
