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

#include "telltale/build_admission.h"
#include "telltale/detection_tables.h"

#include "common/file.h"
#include "common/fs.h"
#include "common/md5.h"

namespace Telltale {

static bool reject(Diagnostic &error, const char *code, const Common::String &resource, const char *detail) {
	error.code = code;
	error.resource = resource;
	error.detail = detail;
	return false;
}

static bool checkLooseOverrides(const Common::FSList &children, const Common::String &prefix, Diagnostic &error) {
	for (const Common::FSNode &child : children) {
		if (child.isDirectory())
			continue;

		const Common::String name = child.getName();
		if (name.hasSuffixIgnoreCase(".lenc"))
			return reject(error, "loose_override", prefix + name, "Loose scripts are not admitted");
	}
	return true;
}

bool Internal::findUniqueChild(const Common::FSList &children, const Common::String &name,
                               const Common::String &resource, bool directory, Common::FSNode &match, Diagnostic &error) {
	error.clear();
	Common::FSNode found;
	bool matched = false;
	for (const Common::FSNode &child : children) {
		if (child.isDirectory() != directory)
			continue;

		Common::String candidate = child.getName();
		// AdvancedDetector strips a trailing dot from file names.
		if (!directory && candidate.hasSuffix("."))
			candidate.deleteLastChar();

		if (!candidate.equalsIgnoreCase(name))
			continue;
		if (matched)
			return reject(error, "ambiguous_archive", resource, "Multiple entries match the required archive path");

		found = child;
		matched = true;
	}

	if (!matched)
		return reject(error, "missing_archive", resource, "Required archive path is missing");

	match = found;
	return true;
}

bool Internal::admitBuild(const Common::FSNode &root, const ADGameFileDescription *files, Diagnostic &error) {
	error.clear();

	if (!root.isDirectory())
		return reject(error, "missing_archive", "Pack", "Required archive path is missing");

	Common::FSList rootChildren;
	if (!root.getChildren(rootChildren, Common::FSNode::kListAll))
		return reject(error, "unsupported_build", "", "Could not list the game directory");

	Common::FSNode pack;
	if (!findUniqueChild(rootChildren, "Pack", "Pack", true, pack, error))
		return false;

	const Common::String packPrefix = pack.getName() + "/";
	Common::FSList packChildren;
	if (!pack.getChildren(packChildren, Common::FSNode::kListAll))
		return reject(error, "unsupported_build", pack.getName(), "Could not list the archive directory");

	for (const ADGameFileDescription *entry = files; entry->fileName; ++entry) {
		const Common::String name = Common::lastPathComponent(entry->fileName, '/');
		Common::FSNode node;
		if (!findUniqueChild(packChildren, name, entry->fileName, false, node, error))
			return false;

		Common::File stream;
		if (!stream.open(node))
			return reject(error, "unsupported_build", entry->fileName, "Could not open archive");
		if (stream.size() != entry->fileSize)
			return reject(error, "unsupported_build", entry->fileName, "Archive size does not match the admitted build");

		const Common::String hash = Common::computeStreamMD5AsString(stream, kBuildMD5Bytes);
		if (stream.err() || stream.pos() != kBuildMD5Bytes || hash != entry->md5)
			return reject(error, "unsupported_build", entry->fileName, "Archive prefix does not match the admitted build");
	}

	return checkLooseOverrides(rootChildren, "", error) && checkLooseOverrides(packChildren, packPrefix, error);
}

const ADGameDescription *findGameDescription(const Common::String &gameId) {
	for (const ADGameDescription *entry = kGameDescriptions; entry->gameId; ++entry)
		if (gameId.equalsIgnoreCase(entry->gameId))
			return entry;
	return nullptr;
}

bool admitBuild(const Common::FSNode &root, const ADGameDescription &description, Diagnostic &error) {
	const ADGameDescription *registered = findGameDescription(description.gameId);
	if (!registered)
		return reject(error, "unknown_game", description.gameId, "Unsupported Telltale episode");
	return Internal::admitBuild(root, registered->filesDescriptions, error);
}

bool admitBuild(const Common::FSNode &root, Diagnostic &error) {
	const ADGameDescription *chapter1 = findGameDescription("tomi101");
	return chapter1 ? admitBuild(root, *chapter1, error) :
	       reject(error, "unknown_game", "tomi101", "Chapter 1 descriptor is unavailable");
}

} // End of namespace Telltale
