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

#include "common/memstream.h"
#include "telltale/skeleton.h"

namespace Telltale {
namespace {

const uint64 kRootParent = 0x7dc5f26128ec8012ULL;
const uint32 kMaxJoints = 256;
const uint32 kMaxGroups = 32;
const uint32 kMaxGroupName = 255;

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

bool readHeader(Common::MemoryReadStream &stream) {
	static const struct {
		uint64 type;
		uint32 version;
	} descriptors[] = {
		{0x26d936f7ff759d39ULL, 0x5811e27b},
		{0xe9fa4a9e9d453359ULL, 0xd0e5f6fc},
		{0x004f023463d89fb0ULL, 0x8472f3d3},
		{0x634167ee598932b9ULL, 0x4538b540},
		{0x84283cb979d71641ULL, 0x1d4adba7}
	};
	if (stream.readUint32BE() != MKTAG('E', 'R', 'T', 'M') || stream.readUint32LE() != ARRAYSIZE(descriptors))
		return false;
	for (const auto &desc : descriptors) {
		if (stream.readUint64LE() != desc.type || stream.readUint32LE() != desc.version)
			return false;
	}
	return true;
}

bool readComponent(Common::MemoryReadStream &stream, float &value) {
	if (stream.size() - stream.pos() < 4)
		return false;
	const uint32 bits = stream.readUint32LE();
	if ((bits & 0x7f800000) == 0x7f800000)
		return false;
	memcpy(&value, &bits, sizeof(bits));
	return true;
}

bool readGroup(Common::MemoryReadStream &stream, SkeletonGroup &group) {
	if (stream.size() - stream.pos() < 4)
		return false;
	const uint32 length = stream.readUint32LE();
	char name[kMaxGroupName];
	if (!length || length > sizeof(name) || stream.read(name, length) != length || memchr(name, 0, length))
		return false;
	if (stream.size() - stream.pos() < 4)
		return false;
	// Check [0, 1] before conversion so negative subnormals cannot be
	// flushed to zero. Both encodings of zero are valid.
	const uint32 bits = stream.readUint32LE();
	if (bits > 0x3f800000u && bits != 0x80000000u)
		return false;
	group.name = Common::String(name, length);
	memcpy(&group.weight, &bits, sizeof(bits));
	return true;
}

} // End of anonymous namespace

bool SkeletonReader::parse(const ByteBuffer &bytes, Skeleton &result, Diagnostic &error) {
	error.clear();
	if (bytes.size() < 72 || bytes.size() > 256 * 1024)
		return fail(error, "skeleton_size", "Invalid skeleton size");
	Common::MemoryReadStream stream(bytes.data(), bytes.size());
	if (!readHeader(stream))
		return fail(error, "skeleton_header", "Unsupported skeleton type table");

	const uint32 count = stream.readUint32LE();
	const uint32 minJointBytes = 20 + 23 * 4 + 8;
	if (!count || count > kMaxJoints || count > (stream.size() - stream.pos()) / minJointBytes)
		return fail(error, "skeleton_count", "Invalid joint count");
	Skeleton staged;
	for (uint32 i = 0; i < count; ++i) {
		if (stream.size() - stream.pos() < minJointBytes)
			return fail(error, "skeleton_size", "Truncated joint");
		SkeletonJoint joint;
		joint.name = stream.readUint64LE();
		joint.parent = stream.readUint64LE();
		joint.parentIndex = stream.readSint32LE();
		if (!joint.name || (i == 0 ? joint.parentIndex != -1 || joint.parent != kRootParent :
		    (uint32)joint.parentIndex >= i || staged.joints[joint.parentIndex].name != joint.parent))
			return fail(error, "skeleton_link", "Invalid joint name or parent link");
		for (const auto &previous : staged.joints) {
			if (previous.name == joint.name)
				return fail(error, "skeleton_link", "Duplicate joint name");
		}
		for (float &component : joint.components) {
			if (!readComponent(stream, component))
				return fail(error, "skeleton_value", "Invalid joint component");
		}
		const uint32 groups = stream.readUint32LE();
		if (groups > kMaxGroups || groups > (stream.size() - stream.pos() - 4) / 9)
			return fail(error, "skeleton_count", "Invalid joint group count");
		for (uint32 j = 0; j < groups; ++j) {
			SkeletonGroup group;
			if (!readGroup(stream, group))
				return fail(error, "skeleton_value", "Invalid joint group");
			for (const auto &previous : joint.groups) {
				if (previous.name == group.name)
					return fail(error, "skeleton_value", "Duplicate joint group");
			}
			joint.groups.push_back(group);
		}
		if (stream.size() - stream.pos() < 4 || stream.readUint32LE() != 0)
			return fail(error, "skeleton_value", "Invalid joint trailer");
		staged.joints.push_back(Common::move(joint));
	}
	if (stream.pos() != stream.size())
		return fail(error, "skeleton_trailing", "Unexpected bytes after skeleton");
	result = Common::move(staged);
	return true;
}

} // End of namespace Telltale
