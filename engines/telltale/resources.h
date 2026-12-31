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

#ifndef TELLTALE_RESOURCES_H
#define TELLTALE_RESOURCES_H

#include "common/fs.h"
#include "common/hash-str.h"
#include "telltale/ttarch.h"

struct ADGameDescription;

namespace Telltale {

namespace Internal {
bool isAsciiResourceName(const Common::String &name);
}

class ResourceStore : private Common::NonCopyable {
public:
	bool open(const Common::FSNode &root, const ReadLimits &limits, Diagnostic &error,
	          bool (*shouldCancel)(void *) = nullptr, void *context = nullptr);
	// A report can collect per-archive diagnostics without exposing a partially mounted store.
	bool openForGame(const Common::FSNode &root, const ADGameDescription &description, const ReadLimits &limits,
	                 Diagnostic &error, bool (*shouldCancel)(void *) = nullptr, void *context = nullptr,
	                 Common::Array<Diagnostic> *archiveChecks = nullptr);
	uint archiveCount() const { return _archives.size(); }
	const Common::String &archiveName(uint index) const { return _archives[index].name; }
	// Return the mounted spelling, or an empty string if there is no such member.
	Common::String memberName(const Common::String &name) const;
	void listArchiveMembers(uint index, Common::ArchiveMemberList &members) const;
	void close();
	bool read(const Common::Path &path, ByteBuffer &output, Common::String &archiveName, Diagnostic &error,
	          uint32 maxBytes = 0xffffffffU) const;
	bool readScript(const Common::String &logicalName, ByteBuffer &output, Common::String &archiveName, Diagnostic &error) const;

protected:
	// Takes ownership, including on failure.
	bool mount(const Common::String &name, TtarchArchive *archive, Diagnostic &error);

private:
	bool openResolved(const Common::FSNode &root, const ADGameDescription &description, const ReadLimits &limits,
	                  Diagnostic &error, bool (*shouldCancel)(void *), void *context,
	                  Common::Array<Diagnostic> *archiveChecks);
	struct Resource {
		Common::ArchiveMemberPtr member;
		Common::String archiveName;
	};
	struct MountedArchive {
		Common::String name;
		Common::SharedPtr<TtarchArchive> archive;
	};
	Common::Array<MountedArchive> _archives;
	Common::HashMap<Common::String, Resource, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _resources;
};

} // End of namespace Telltale

#endif
