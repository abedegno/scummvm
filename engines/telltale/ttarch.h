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

#ifndef TELLTALE_TTARCH_H
#define TELLTALE_TTARCH_H

#include "common/archive.h"
#include "common/stream.h"
#include "telltale/diagnostic.h"

namespace Telltale {

class Blowfish;
namespace Internal {
Blowfish *createChapterOneCipher(Diagnostic &error);
bool isFlatResourceName(const Common::String &name);
}

class ArchiveState;
class TtarchArchive : public Common::Archive {
public:
	// With YES, any surviving member streams retain ownership of the input.
	// With NO, the caller must keep the input alive for those streams as well.
	static TtarchArchive *open(Common::SeekableReadStream *input, DisposeAfterUse::Flag dispose,
	                           const ReadLimits &limits, Diagnostic &error);
	bool hasFile(const Common::Path &path) const override;
	int listMembers(Common::ArchiveMemberList &list) const override;
	const Common::ArchiveMemberPtr getMember(const Common::Path &path) const override;
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &path) const override;

private:
	TtarchArchive() = default;
	Common::SharedPtr<ArchiveState> _state;
};

} // End of namespace Telltale

#endif
