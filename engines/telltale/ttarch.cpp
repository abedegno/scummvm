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

#include "telltale/ttarch.h"
#include "telltale/blowfish.h"
#include "common/multimap.h"
#include "common/compression/deflate.h"
#include "common/hash-str.h"
#include "common/memstream.h"

// The built-in inflateZlib also accepts gzip and uncompressed input.
#ifndef USE_ZLIB
#error "Telltale TTARCH requires external zlib for strict compressed input validation"
#endif

namespace Telltale {

// The admitted executable contains these 55 bytes at offset 4823384.
Blowfish *Internal::createChapterOneCipher(Diagnostic &error) {
	static const byte key[] = {
		0x8c, 0xd8, 0x9b, 0x9f, 0x89, 0xe5, 0x7c, 0xb6, 0xde, 0xcd, 0xe3, 0xc8, 0x63, 0x95,
		0x84, 0xa4, 0xd8, 0x98, 0x98, 0xdc, 0xb6, 0xbe, 0xa9, 0xdb, 0xc6, 0x8f, 0xd3, 0x86,
		0x69, 0x9d, 0xae, 0xa3, 0xcd, 0xb0, 0x97, 0xc8, 0xaa, 0xd6, 0xa5, 0xcd, 0xe3, 0xd8,
		0xa9, 0x9c, 0x68, 0x7f, 0xc1, 0xdd, 0xb0, 0xc8, 0x9f, 0x7c, 0xe3, 0xde, 0xa0
	};
	return Blowfish::create(key, sizeof(key), true, error);
}

struct Entry {
	Common::String name;
	uint32 offset, size;
};

struct CachedBlock {
	uint32 index;
	ByteBuffer bytes;
};

static bool remaining(Common::SeekableReadStream &s, uint64 count) {
	return s.pos() >= 0 && s.size() >= s.pos() && uint64(s.size() - s.pos()) >= count;
}

static bool readName(Common::SeekableReadStream &s, uint32 limit, Common::String &name) {
	if (!remaining(s, 4))
		return false;
	const uint32 size = s.readUint32LE();
	if (!size || size > limit || !remaining(s, size))
		return false;
	ByteBuffer data;
	data.resize(size);
	if (s.read(data.data(), size) != size || memchr(data.data(), 0, size))
		return false;
	name = Common::String((const char *)data.data(), size);
	return true;
}

bool Internal::isFlatResourceName(const Common::String &name) {
	return !name.empty() && name != "." && name != ".." && !name.contains('/') &&
	       !name.contains('\\') && !name.contains(':') && !name.contains('\0');
}

class ArchiveState {
public:
	Common::DisposablePtr<Common::SeekableReadStream> input;
	Common::Array<Entry> entries;
	Common::HashMap<Common::String, uint32, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> index;

	ArchiveState(Common::SeekableReadStream *stream, DisposeAfterUse::Flag dispose, const ReadLimits &limits)
		: input(stream, dispose), _limits(limits) {}

	bool parse(Diagnostic &error);
	uint32 read(uint64 offset, byte *dst, uint32 size);

private:
	ReadLimits _limits;
	Common::ScopedPtr<Blowfish> _cipher;
	uint64 _payload = 0;
	uint32 _blockSize = 0;
	Common::Array<uint64> _physical;
	Common::List<CachedBlock> _cache;
	uint32 _cacheBytes = 0;

	bool parseTable(ByteBuffer &table, uint64 capacity, Diagnostic &error);
	bool loadBlock(uint32 block, ByteBuffer &buffer);
};

bool ArchiveState::parse(Diagnostic &error) {
	if (!input || !input->seek(0) || !remaining(*input, 20))
		return false;
	const uint32 version = input->readUint32LE();
	const uint32 encrypted = input->readUint32LE();
	const uint32 kind = input->readUint32LE();
	const uint32 mode = input->readUint32LE();
	const uint32 count = input->readUint32LE();
	if ((version != 7 && version != 8) || encrypted > 1 || kind != 2 || (mode != 1 && mode != 2)) {
		error.code = "unsupported_archive";
		error.detail = "Unsupported archive version, encryption or file mode";
		return false;
	}
	const bool version8 = version == 8;
	if (((mode == 2) != (count != 0)) ||
	    (count && (uint64(count) + 1) * sizeof(uint64) > _limits.maxDecodedTableBytes) ||
	    !remaining(*input, uint64(count) * 4 + (version8 ? 29 : 28)))
		return false;
	if (encrypted) {
		_cipher.reset(Internal::createChapterOneCipher(error));
		if (!_cipher)
			return false;
	}

	if (count)
		_physical.reserve(count + 1);
	uint64 sum = 0;
	for (uint32 i = 0; i < count; ++i) {
		uint32 size = input->readUint32LE();
		if (!size || size > _limits.maxBlockBytes)
			return false;
		_physical.push_back(sum);
		sum += size;
	}
	const uint32 payloadSize = input->readUint32LE();
	if (count && sum != payloadSize)
		return false;
	if (count)
		_physical.push_back(sum);
	input->readUint32LE(); // priority
	input->readUint32LE(); // secondary priority
	const uint32 expectedFlag = version8 ? 0 : 1;
	if (input->readUint32LE() != expectedFlag || input->readUint32LE() != expectedFlag)
		return false;
	const uint32 blockKB = input->readUint32LE();
	if (!blockKB || (version8 && blockKB != 64) || uint64(blockKB) * 1024 > _limits.maxBlockBytes)
		return false;
	_blockSize = blockKB * 1024;
	if (version8 && input->readByte() != 0)
		return false;
	const uint32 decoded = input->readUint32LE();
	if (count && !remaining(*input, 4))
		return false;
	const uint32 stored = count ? input->readUint32LE() : decoded;
	if (decoded < 8 || decoded > _limits.maxDecodedTableBytes || !stored || stored > _limits.maxDecodedTableBytes ||
	    !remaining(*input, uint64(stored) + payloadSize) || input->err())
		return false;
	ByteBuffer table;
	table.resize(stored);
	if (input->read(table.data(), stored) != stored)
		return false;
	if (count) {
		ByteBuffer output;
		output.resize(decoded);
		unsigned long size = decoded;
		if (!Common::inflateZlib(output.data(), &size, table.data(), stored) || size != decoded)
			return false;
		table = Common::move(output);
	}
	if (_cipher && !_cipher->decrypt(table.data(), decoded, error))
		return false;
	_payload = input->pos();
	return parseTable(table, count ? uint64(count) * _blockSize : payloadSize, error);
}

bool ArchiveState::parseTable(ByteBuffer &table, uint64 capacity, Diagnostic &error) {
	Common::MemoryReadStream s(table.data(), table.size());
	const uint32 dirs = s.readUint32LE();
	if (dirs > _limits.maxMembers || uint64(dirs) * 5 + 4 > uint64(s.size() - s.pos())) {
		error.code = "invalid_archive_table";
		error.detail = "Invalid directory count";
		return false;
	}
	for (uint32 i = 0; i < dirs; ++i) {
		Common::String directory;
		if (!readName(s, _limits.maxNameBytes, directory))
			return false;
	}
	if (!remaining(s, 4))
		return false;
	const uint32 count = s.readUint32LE();
	if (count > _limits.maxMembers || !remaining(s, uint64(count) * 17))
		return false;
	Common::MultiMap<uint32, uint32> spans;
	for (uint32 i = 0; i < count; ++i) {
		Entry e;
		if (!readName(s, _limits.maxNameBytes, e.name) || !Internal::isFlatResourceName(e.name) ||
		    !remaining(s, 12) || s.readUint32LE() != 0 || index.contains(e.name))
			return false;
		e.offset = s.readUint32LE();
		e.size = s.readUint32LE();
		if (e.size > _limits.maxMemberBytes || uint64(e.offset) + e.size > capacity)
			return false;
		index[e.name] = entries.size();
		entries.push_back(e);
		if (e.size)
			spans.insert(Common::Pair<uint32, uint32>(e.offset, e.size));
	}
	uint64 end = 0;
	for (const auto &span : spans) {
		if (span.first < end)
			return false;
		end = uint64(span.first) + span.second;
	}
	return s.pos() == s.size();
}

bool ArchiveState::loadBlock(uint32 block, ByteBuffer &buffer) {
	const uint32 size = _physical[block + 1] - _physical[block];
	ByteBuffer packed;
	packed.resize(size);
	if (!input->seek(_payload + _physical[block]) || input->read(packed.data(), size) != size)
		return false;
	Diagnostic error;
	if (_cipher && !_cipher->decrypt(packed.data(), size, error))
		return false;
	buffer.resize(_blockSize);
	unsigned long output = _blockSize;
	if (!Common::inflateZlib(buffer.data(), &output, packed.data(), size) || !output ||
	    (block + 2 != _physical.size() && output != _blockSize))
		return false;
	buffer.resize(output);
	return true;
}

uint32 ArchiveState::read(uint64 offset, byte *dst, uint32 size) {
	if (_physical.empty())
		return input->seek(_payload + offset) ? input->read(dst, size) : 0;
	uint32 copied = 0;
	while (copied < size) {
		const uint32 block = offset / _blockSize;
		const uint32 local = offset % _blockSize;
		CachedBlock current;
		auto it = _cache.begin();
		while (it != _cache.end() && it->index != block)
			++it;
		if (it != _cache.end()) {
			current = Common::move(*it);
			_cache.erase(it);
			_cacheBytes -= _blockSize;
		} else {
			current.index = block;
			if (!loadBlock(block, current.bytes))
				break;
		}
		if (local >= current.bytes.size())
			break;
		const uint32 n = MIN(size - copied, current.bytes.size() - local);
		memcpy(dst + copied, current.bytes.data() + local, n);
		copied += n;
		offset += n;
		if (_blockSize <= _limits.maxCacheBytes) {
			while (_cacheBytes > _limits.maxCacheBytes - _blockSize) {
				_cache.pop_back();
				_cacheBytes -= _blockSize;
			}
			_cache.push_front(Common::move(current));
			_cacheBytes += _blockSize;
		}
	}
	return copied;
}

class MemberStream : public Common::SeekableReadStream {
public:
	MemberStream(const Common::SharedPtr<ArchiveState> &state, const Entry &entry)
		: _state(state), _entry(entry) {}
	int64 pos() const override { return _pos; }
	int64 size() const override { return _entry.size; }
	bool eos() const override { return _eos; }
	bool err() const override { return _err; }
	void clearErr() override { _err = _eos = false; }
	bool seek(int64 delta, int whence) override {
		int64 base = 0;
		switch (whence) {
		case SEEK_SET: break;
		case SEEK_CUR: base = _pos; break;
		case SEEK_END: base = size(); break;
		default: return false;
		}
		if (delta < -base || delta > size() - base)
			return false;
		_pos = base + delta;
		_eos = false;
		return true;
	}
	uint32 read(void *dst, uint32 n) override {
		const uint32 available = _entry.size - _pos;
		if (n > available) {
			n = available;
			_eos = true;
		}
		if (!n)
			return 0;
		uint32 count = _state->read(uint64(_entry.offset) + _pos, (byte *)dst, n);
		_pos += count;
		if (count != n)
			_err = true;
		return count;
	}

private:
	Common::SharedPtr<ArchiveState> _state;
	Entry _entry;
	uint32 _pos = 0;
	bool _eos = false, _err = false;
};

TtarchArchive *TtarchArchive::open(Common::SeekableReadStream *s, DisposeAfterUse::Flag dispose, const ReadLimits &limits, Diagnostic &error) {
	error.clear();
	Common::SharedPtr<ArchiveState> state(new ArchiveState(s, dispose, limits));
	if (!state->parse(error)) {
		if (error.code.empty()) {
			error.code = "invalid_archive";
			error.detail = "Invalid TTARCH header or member table";
		}
		return nullptr;
	}
	TtarchArchive *archive = new TtarchArchive();
	archive->_state = state;
	return archive;
}

bool TtarchArchive::hasFile(const Common::Path &path) const {
	return _state->index.contains(path.toString());
}

int TtarchArchive::listMembers(Common::ArchiveMemberList &list) const {
	for (const Entry &entry : _state->entries)
		list.push_back(Common::ArchiveMemberPtr(new Common::GenericArchiveMember(entry.name, *this)));
	return _state->entries.size();
}

const Common::ArchiveMemberPtr TtarchArchive::getMember(const Common::Path &path) const {
	auto it = _state->index.find(path.toString());
	if (it == _state->index.end())
		return Common::ArchiveMemberPtr();
	return Common::ArchiveMemberPtr(new Common::GenericArchiveMember(_state->entries[it->_value].name, *this));
}

Common::SeekableReadStream *TtarchArchive::createReadStreamForMember(const Common::Path &path) const {
	auto it = _state->index.find(path.toString());
	return it == _state->index.end() ? nullptr : new MemberStream(_state, _state->entries[it->_value]);
}

} // End of namespace Telltale
