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

#ifndef TELLTALE_BUILD_ADMISSION_H
#define TELLTALE_BUILD_ADMISSION_H

#include "common/fs.h"
#include "telltale/diagnostic.h"

struct ADGameFileDescription;
struct ADGameDescription;

namespace Telltale {

bool admitBuild(const Common::FSNode &root, Diagnostic &error);
bool admitBuild(const Common::FSNode &root, const ADGameDescription &description, Diagnostic &error);
const ADGameDescription *findGameDescription(const Common::String &gameId);

namespace Internal {

bool findUniqueChild(const Common::FSList &children, const Common::String &name,
                     const Common::String &resource, bool directory, Common::FSNode &match, Diagnostic &error);

bool admitBuild(const Common::FSNode &root, const ADGameFileDescription *files, Diagnostic &error);

} // End of namespace Internal
} // End of namespace Telltale

#endif
