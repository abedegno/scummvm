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

#include "telltale/resources.h"
#include "telltale/blowfish.h"
#include "telltale/build_admission.h"
#include "engines/advancedDetector.h"

namespace Telltale {

static bool fail(Diagnostic &error, const char *code, const Common::String &resource, const Common::String &detail) {
	error.code = code;
	error.resource = resource;
	error.detail = detail;
	return false;
}

bool Internal::isAsciiResourceName(const Common::String &name) {
	for (const char c : name) {
		if ((byte)c >= 128)
			return false;
	}
	return isFlatResourceName(name);
}

void ResourceStore::close() {
	_resources.clear();
	_archives.clear();
}

bool ResourceStore::mount(const Common::String &name, TtarchArchive *archive, Diagnostic &error) {
	Common::SharedPtr<TtarchArchive> owner(archive);
	if (!archive)
		return false;
	Common::ArchiveMemberList members;
	archive->listMembers(members);
	for (const auto &member : members) {
		auto existing = _resources.find(member->getName());
		if (existing != _resources.end())
			return fail(error, "ambiguous_resource", member->getName(),
			            existing->_value.archiveName + " and " + name + " contain the same logical name");
	}
	_archives.push_back(MountedArchive{name, owner});
	for (const auto &member : members)
		_resources[member->getName()] = Resource{member, name};
	error.clear();
	return true;
}

Common::String ResourceStore::memberName(const Common::String &name) const {
	const auto it = _resources.find(name);
	return it == _resources.end() ? Common::String() : it->_key;
}

void ResourceStore::listArchiveMembers(uint index, Common::ArchiveMemberList &members) const {
	_archives[index].archive->listMembers(members);
}

bool ResourceStore::open(const Common::FSNode &root, const ReadLimits &limits, Diagnostic &error,
                         bool (*shouldCancel)(void *), void *context) {
	const ADGameDescription *chapter1 = findGameDescription("tomi101");
	if (!chapter1) {
		close();
		return fail(error, "unknown_game", "tomi101", "Chapter 1 descriptor is unavailable");
	}
	return openResolved(root, *chapter1, limits, error, shouldCancel, context, nullptr);
}

bool ResourceStore::openForGame(const Common::FSNode &root, const ADGameDescription &description,
                                const ReadLimits &limits, Diagnostic &error,
                                bool (*shouldCancel)(void *), void *context,
                                Common::Array<Diagnostic> *archiveChecks) {
	const ADGameDescription *selected = description.gameId ? findGameDescription(description.gameId) : nullptr;
	if (!selected) {
		close();
		if (archiveChecks)
			archiveChecks->clear();
		return fail(error, "unknown_game", description.gameId ? description.gameId : "", "Unsupported Telltale episode");
	}
	return openResolved(root, *selected, limits, error, shouldCancel, context, archiveChecks);
}

bool ResourceStore::openResolved(const Common::FSNode &root, const ADGameDescription &description,
                                 const ReadLimits &limits, Diagnostic &error,
                                 bool (*shouldCancel)(void *), void *context,
                                 Common::Array<Diagnostic> *archiveChecks) {
	close();
	if (archiveChecks)
		archiveChecks->clear();
	if (!Internal::admitBuild(root, description.filesDescriptions, error))
		return false;
	Common::FSList children;
	Common::FSNode pack;
	if (!root.getChildren(children, Common::FSNode::kListAll))
		return fail(error, "missing_archive", "Pack", "Could not enumerate game directory");
	if (!Internal::findUniqueChild(children, "Pack", "Pack", true, pack, error))
		return false;
	children.clear();
	if (!pack.getChildren(children, Common::FSNode::kListAll))
		return fail(error, "missing_archive", pack.getName(), "Could not enumerate archive directory");
	for (const auto *file = description.filesDescriptions; file->fileName; ++file) {
		if (shouldCancel && shouldCancel(context)) {
			close();
			return fail(error, "audit.cancelled", file->fileName, "Quit requested");
		}
		const Common::String name = Common::lastPathComponent(file->fileName, '/');
		Common::FSNode node;
		Diagnostic check;
		if (Internal::findUniqueChild(children, name, file->fileName, false, node, check)) {
			TtarchArchive *archive = TtarchArchive::open(node.createReadStream(), DisposeAfterUse::YES, limits, check);
			if (!archive)
				check.resource = node.getName();
			else if (!mount(node.getName(), archive, check)) {
				close();
				error = check;
				return false;
			}
		}

		// Audits check every archive. The caller still gets the first failure.
		if (archiveChecks)
			archiveChecks->push_back(check);
		if (!check.code.empty()) {
			if (error.code.empty())
				error = check;
			if (!archiveChecks)
				break;
		}
	}
	if (!error.code.empty()) {
		close();
		return false;
	}
	return true;
}

bool ResourceStore::read(const Common::Path &path, ByteBuffer &output, Common::String &archiveName, Diagnostic &error,
                         uint32 maxBytes) const {
	error.clear();
	output.clear();
	archiveName.clear();
	const Common::String name = path.toString();
	if (!Internal::isFlatResourceName(name))
		return fail(error, "invalid_name", name, "Expected a flat resource name");
	auto it = _resources.find(name);
	if (it == _resources.end())
		return fail(error, "missing_resource", name, "Member was not found in the mounted archives");
	const Resource &r = it->_value;
	Common::ScopedPtr<Common::SeekableReadStream> stream(r.member->createReadStream());
	if (!stream)
		return fail(error, "read_error", r.member->getName(), r.archiveName);
	if (stream->size() < 0 || uint64(stream->size()) > maxBytes)
		return fail(error, "member_size", name, "Member exceeds read limit");
	output.resize(stream->size());
	if ((!output.empty() && stream->read(output.data(), output.size()) != output.size()) || stream->err()) {
		output.clear();
		return fail(error, "read_error", r.member->getName(), r.archiveName);
	}
	archiveName = r.archiveName;
	return true;
}

bool ResourceStore::readScript(const Common::String &logicalName, ByteBuffer &output, Common::String &archiveName, Diagnostic &error) const {
	static const byte header[] = {
		0x1b, 0x4c, 0x75, 0x61, 0x50, 0x01, 0x04, 0x04, 0x04,
		0x06, 0x08, 0x09, 0x09, 0x04, 0x3b, 0xaf, 0xef, 0x4b
	};
	Common::String stem = logicalName;
	if (stem.hasSuffixIgnoreCase(".lua"))
		stem.chop(4);
	if (!Internal::isFlatResourceName(stem)) {
		error.clear();
		output.clear();
		archiveName.clear();
		return fail(error, "invalid_name", logicalName, "Expected a flat script name");
	}
	const Common::String name = stem + ".lenc";
	if (!read(Common::Path(name), output, archiveName, error))
		return false;
	Common::ScopedPtr<Blowfish> cipher(Internal::createChapterOneCipher(error));
	if (!cipher || !cipher->decrypt(output.data(), output.size(), error) ||
	    output.size() < sizeof(header) || memcmp(output.data(), header, sizeof(header))) {
		fail(error, "unsupported_chunk", _resources.find(name)->_value.member->getName(), archiveName);
		output.clear();
		archiveName.clear();
		return false;
	}
	return true;
}

} // End of namespace Telltale
