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
#include "telltale/chores.h"

namespace Telltale {
namespace {

const uint32 kMaxChoreBytes = 1024 * 1024;
const uint32 kMaxDescriptors = 64;
const uint32 kMaxNameBytes = 255;
const uint32 kDescriptorTableOffset = 8;
const uint32 kDescriptorSize = 12;
const uint64 kChoreTypeHash = 0x72b05ee52ab65857ULL;
const uint32 kChoreFingerprint = 0xe7dd4b2e;

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

bool validChoreName(const Common::String &name) {
	const uint suffixLength = 6;
	return name.size() > suffixLength && name.size() <= kMaxNameBytes &&
	       Internal::isFlatResourceName(name) && name.hasSuffixIgnoreCase(".chore") &&
	       Internal::isFlatResourceName(name.substr(0, name.size() - suffixLength));
}

bool readEnvelopeName(const ByteBuffer &bytes, Common::String &filename, Diagnostic &error) {
	if (bytes.size() > kMaxChoreBytes)
		return fail(error, "chore_size", "Chore exceeds read limit");
	if (bytes.size() < 4 || memcmp(bytes.data(), "ERTM", 4) != 0)
		return fail(error, "unsupported_chore", "Expected ERTM Chore header");
	if (bytes.size() < kDescriptorTableOffset)
		return fail(error, "truncated_chore", "Missing descriptor count");

	const uint32 count = READ_LE_UINT32(bytes.data() + 4);
	if (!count || count > kMaxDescriptors || count > (bytes.size() - kDescriptorTableOffset) / kDescriptorSize)
		return fail(error, "chore_descriptor_count", "Invalid or truncated descriptor table");

	const byte *first = bytes.data() + kDescriptorTableOffset;
	if (READ_LE_UINT64(first) != kChoreTypeHash || READ_LE_UINT32(first + 8) != kChoreFingerprint)
		return fail(error, "unsupported_chore", "Expected top-level Chore descriptor");

	const uint32 nameLengthOffset = kDescriptorTableOffset + count * kDescriptorSize;
	if (bytes.size() - nameLengthOffset < 4)
		return fail(error, "truncated_chore", "Missing internal filename length");

	const uint32 nameLength = READ_LE_UINT32(bytes.data() + nameLengthOffset);
	const uint32 nameOffset = nameLengthOffset + 4;
	if (nameLength > bytes.size() - nameOffset)
		return fail(error, "truncated_chore", "Truncated internal filename");
	if (!nameLength || nameLength > kMaxNameBytes)
		return fail(error, "invalid_chore_name", "Invalid internal filename length");

	const Common::String name((const char *)bytes.data() + nameOffset, nameLength);
	if (!validChoreName(name))
		return fail(error, "invalid_chore_name", "Expected a flat internal .chore filename");

	filename = name;
	return true;
}

} // End of anonymous namespace

bool ChoreReader::parse(const ByteBuffer &bytes, ChoreDefinition &result, Diagnostic &error) {
	error.clear();
	Common::String filename;
	if (!readEnvelopeName(bytes, filename, error))
		return false;

	result = ChoreDefinition{filename, bytes};
	return true;
}

bool ChoreReader::load(const ResourceStore &resources, const Common::String &name,
                       ChoreDefinition &result, Diagnostic &error) {
	if (!validChoreName(name)) {
		error.clear();
		error.resource = name;
		return fail(error, "invalid_chore_name", "Expected a flat .chore filename");
	}

	ChoreDefinition parsed;
	Common::String archive;
	if (!resources.read(Common::Path(name), parsed.bytes, archive, error, kMaxChoreBytes))
		return false;
	if (!readEnvelopeName(parsed.bytes, parsed.filename, error)) {
		error.resource = name;
		return false;
	}
	if (!parsed.filename.equalsIgnoreCase(name)) {
		error.resource = name;
		return fail(error, "chore_name_mismatch", "Internal filename differs from requested member");
	}

	result = Common::move(parsed);
	return true;
}

bool ChoreReader::playbackLength(const ChoreDefinition &chore, float &result, Diagnostic &error) {
	error.clear();
	Common::String filename;
	if (!readEnvelopeName(chore.bytes, filename, error))
		return false;
	if (!filename.equalsIgnoreCase(chore.filename))
		return fail(error, "chore_name_mismatch", "Chore definition name differs from its member");
	struct Descriptor { uint64 hash; uint32 fingerprint; };
	static const Descriptor dialogDescriptors[] = {
		{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
		{0x84283cb979d71641ULL, 0x1d4adba7}, {0x4f023463d89fb0ULL, 0x8472f3d3},
		{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
		{0xcd9b448f1003e791ULL, 0x87b9d52b}, {0xca874e09192e2598ULL, 0x303ea0ee},
		{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xc16762f7763d62abULL, 0xbda12e25},
		{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
		{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4}
	};
	static const Descriptor legalDescriptors[] = {
		{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
		{0x84283cb979d71641ULL, 0x1d4adba7}, {0x4f023463d89fb0ULL, 0x8472f3d3},
		{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
		{0x6b070125830ef084ULL, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
		{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
		{0x2e6fe36f92e0e957ULL, 0xb25d00a7}, {0xd713bf2f0eef6fe0ULL, 0x34f09fe2},
		{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
		{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
		{0x849bd029b8fb3c04ULL, 0x973dc2c4}
	};
	static const Descriptor menuTextDescriptors[] = {
		{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
		{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
		{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
		{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
		{0x849bd029b8fb3c04ULL, 0x973dc2c4}
	};
	const ByteBuffer &bytes = chore.bytes;
	const uint32 descriptorCount = READ_LE_UINT32(bytes.data() + 4);
	const bool legal = descriptorCount == ARRAYSIZE(legalDescriptors) && filename.equalsIgnoreCase("ui_legal.chore");
	const bool menuText = descriptorCount == ARRAYSIZE(menuTextDescriptors) &&
		(filename.equalsIgnoreCase("ui_menu_text_select.chore") ||
		 filename.equalsIgnoreCase("ui_menu_text_deselect.chore"));
	const Descriptor *descriptors = legal ? legalDescriptors : menuText ? menuTextDescriptors : dialogDescriptors;
	const uint32 expectedCount = legal ? ARRAYSIZE(legalDescriptors) :
		menuText ? ARRAYSIZE(menuTextDescriptors) : ARRAYSIZE(dialogDescriptors);
	if (descriptorCount != expectedCount)
		return fail(error, "unsupported_chore_playback", "Unsupported playback descriptor count");
	for (uint i = 0; i < expectedCount; ++i) {
		const byte *entry = bytes.data() + kDescriptorTableOffset + i * kDescriptorSize;
		if (READ_LE_UINT64(entry) != descriptors[i].hash ||
		    READ_LE_UINT32(entry + 8) != descriptors[i].fingerprint)
			return fail(error, "unsupported_chore_playback", "Unsupported playback descriptor layout");
	}
	const uint32 nameLengthOffset = kDescriptorTableOffset + expectedCount * kDescriptorSize;
	const uint32 nameLength = READ_LE_UINT32(bytes.data() + nameLengthOffset);
	const uint32 bodyOffset = nameLengthOffset + 4 + nameLength;
	// The observed Chore layout stores a byte of flags before mLength.
	// The remaining body stays opaque for the later animation evaluator.
	if (bodyOffset > bytes.size() || bytes.size() - bodyOffset != (legal ? 722U : menuText ? 301U : 360U))
		return fail(error, "unsupported_chore_playback", "Unsupported playback body size");
	if (bytes[bodyOffset] != 0x30)
		return fail(error, "unsupported_chore_playback", "Unsupported playback flags");
	for (uint i = 0; i < 3; ++i)
		if (READ_LE_UINT32(bytes.data() + bodyOffset + 5 + i * 4) != (legal && i < 2 ? 2U : 1U))
			return fail(error, "unsupported_chore_playback", "Unsupported playback scalar prefix");
	const uint32 bits = READ_LE_UINT32(bytes.data() + bodyOffset + 1);
	if ((bits & 0x7f800000) == 0x7f800000)
		return fail(error, "chore_length", "Nonfinite playback length");
	const float length = READ_LE_FLOAT32(bytes.data() + bodyOffset + 1);
	if (length < 0)
		return fail(error, "chore_length", "Negative playback length");
	if (legal && length > 24 * 60 * 60)
		return fail(error, "chore_length", "Legal playback length exceeds read limit");
	result = length;
	return true;
}

} // End of namespace Telltale
