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

#include <cxxtest/TestSuite.h>

#if defined(POSIX) || defined(WIN32)

#include <cstdio>
#include <cstdlib>
#ifdef WIN32
#include <direct.h>
#else
#pragma push_macro("chdir")
#pragma push_macro("getcwd")
#pragma push_macro("getwd")
#pragma push_macro("unlink")
#undef chdir
#undef getcwd
#undef getwd
#undef unlink
#include <unistd.h>
#pragma pop_macro("unlink")
#pragma pop_macro("getwd")
#pragma pop_macro("getcwd")
#pragma pop_macro("chdir")
#endif

#include "common/file.h"
#include "common/fs.h"
#include "test/system/null_osystem.h"
#include "telltale/build_admission.h"
#include "telltale/detection_tables.h"

namespace {

const ADGameFileDescription kFixtureFiles[] = {
	{ "Pack/data.ttarch", 0, "1811ed45a571e515ed0faefc29f27026", 5001 },
	{ "Pack/voice.ttarch", 0, "1811ed45a571e515ed0faefc29f27026", 5001 },
	{ "Pack/ms.ttarch", 0, "1811ed45a571e515ed0faefc29f27026", 5001 },
	{ "Pack/tx.ttarch", 0, "1811ed45a571e515ed0faefc29f27026", 5001 },
	AD_LISTEND
};

} // End of anonymous namespace

class TelltaleAdmissionTestSuite : public CxxTest::TestSuite {
	Common::String _directory;

	Common::Path fixturePath(const char *relativePath) const {
		return Common::Path(_directory).join(relativePath);
	}

	bool writeFile(const char *name, uint size = 5001, byte first = 'A') {
		Common::DumpFile file;
		if (!file.open(fixturePath(name)))
			return false;

		byte data[5001];
		memset(data, 'A', sizeof(data));
		data[0] = first;
		data[5000] = 'Z'; // The final byte falls outside the detector digest.
		const uint written = file.write(data, size);
		file.finalize();
		return written == size && !file.err();
	}

	void removeFile(const char *name) {
		remove(fixturePath(name).toString(Common::Path::kNativeSeparator).c_str());
	}

	bool admitFixture(Telltale::Diagnostic &error) const {
		return Telltale::Internal::admitBuild(Common::FSNode(Common::Path(_directory)), kFixtureFiles, error);
	}

public:
	void setUp() override {
		Common::install_null_g_system();
		char path[] = "telltale-admission-XXXXXX";
#ifdef WIN32
		if (_mktemp_s(path, sizeof(path)) == 0 && _mkdir(path) == 0)
#else
		if (mkdtemp(path))
#endif
			_directory = path;

		TS_ASSERT(!_directory.empty());
		if (_directory.empty())
			return;

		TS_ASSERT(Common::FSNode(fixturePath("Pack")).createDirectory());
		for (const ADGameFileDescription *file = kFixtureFiles; file->fileName; ++file)
			TS_ASSERT(writeFile(file->fileName));
	}

	void tearDown() override {
		if (!_directory.empty()) {
			for (const ADGameFileDescription *file = kFixtureFiles; file->fileName; ++file)
				removeFile(file->fileName);
			removeFile("_boot.lenc");
			removeFile("Pack/_boot.LENC");
			removeFile("Variants/DATA.TTARCH");
#ifdef WIN32
			_rmdir(fixturePath("Variants/pAcK").toString(Common::Path::kNativeSeparator).c_str());
			_rmdir(fixturePath("Variants").toString(Common::Path::kNativeSeparator).c_str());
#else
			removeFile("Variants/pAcK");
			removeFile("Variants");
#endif
#ifdef WIN32
			_rmdir(fixturePath("Pack").toString(Common::Path::kNativeSeparator).c_str());
			_rmdir(_directory.c_str());
#else
			removeFile("Pack");
			remove(_directory.c_str());
#endif
			_directory.clear();
		}
		Common::uninstall_null_g_system();
	}

	void test_missing_companion() {
		for (const ADGameFileDescription *file = kFixtureFiles; file->fileName; ++file) {
			removeFile(file->fileName);
			Telltale::Diagnostic error;
			TS_ASSERT(!admitFixture(error));
			TS_ASSERT_EQUALS(error.code, "missing_archive");
			TS_ASSERT_EQUALS(error.resource, file->fileName);
			TS_ASSERT(writeFile(file->fileName));
		}
	}

	void test_wrong_size_or_digest() {
		const char *name = kFixtureFiles[0].fileName;
		Telltale::Diagnostic error;
		TS_ASSERT(writeFile(name, 5000));
		TS_ASSERT(!admitFixture(error));
		TS_ASSERT_EQUALS(error.code, "unsupported_build");
		TS_ASSERT_EQUALS(error.resource, name);

		TS_ASSERT(writeFile(name, 5001, 'B'));
		TS_ASSERT(!admitFixture(error));
		TS_ASSERT_EQUALS(error.code, "unsupported_build");
		TS_ASSERT_EQUALS(error.resource, name);
	}

	void test_loose_override() {
		Telltale::Diagnostic error;
		TS_ASSERT(writeFile("_boot.lenc", 1));
		TS_ASSERT(!admitFixture(error));
		TS_ASSERT_EQUALS(error.code, "loose_override");
		TS_ASSERT_EQUALS(error.resource, "_boot.lenc");
		removeFile("_boot.lenc");

		TS_ASSERT(writeFile("Pack/_boot.LENC", 1));
		TS_ASSERT(!admitFixture(error));
		TS_ASSERT_EQUALS(error.code, "loose_override");
		TS_ASSERT_EQUALS(error.resource, "Pack/_boot.LENC");
	}

	void test_admitted_build_clears_diagnostic() {
		Telltale::Diagnostic error;
		error.code = "old error";
		error.resource = "old resource";
		error.detail = "old detail";
		error.prototype = 1;
		error.pc = 2;
		TS_ASSERT(admitFixture(error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(error.resource.empty());
		TS_ASSERT(error.detail.empty());
		TS_ASSERT_EQUALS(error.prototype, 0xffffffffu);
		TS_ASSERT_EQUALS(error.pc, 0xffffffffu);
	}

	void test_admits_unique_case_variants() {
		// Rename through a distinct intermediate name on case-insensitive volumes.
		const Common::String original = fixturePath("Pack").toString(Common::Path::kNativeSeparator);
		const Common::String intermediate = fixturePath("Staging").toString(Common::Path::kNativeSeparator);
		const Common::String variant = fixturePath("pAcK").toString(Common::Path::kNativeSeparator);
		const bool moved = rename(original.c_str(), intermediate.c_str()) == 0;
		TS_ASSERT(moved);
		if (!moved)
			return;
		const bool renamed = rename(intermediate.c_str(), variant.c_str()) == 0;
		TS_ASSERT(renamed);
		if (!renamed) {
			TS_ASSERT_EQUALS(rename(intermediate.c_str(), original.c_str()), 0);
			return;
		}

		removeFile("pAcK/data.ttarch");
		TS_ASSERT(writeFile("pAcK/DATA.TTARCH"));
		Telltale::Diagnostic error;
		TS_ASSERT(admitFixture(error));
		removeFile("pAcK/DATA.TTARCH");
		TS_ASSERT_EQUALS(rename(variant.c_str(), intermediate.c_str()), 0);
		TS_ASSERT_EQUALS(rename(intermediate.c_str(), original.c_str()), 0);
	}

	void test_resolves_unique_case_variant() {
		Common::FSList children;
		TS_ASSERT(Common::FSNode(fixturePath("Variants")).createDirectory());
		TS_ASSERT(writeFile("Variants/DATA.TTARCH"));
		TS_ASSERT(Common::FSNode(fixturePath("Variants")).getChildren(children, Common::FSNode::kListAll));

		Common::FSNode match;
		Telltale::Diagnostic error;
		error.code = "old error";
		TS_ASSERT(Telltale::Internal::findUniqueChild(children, "data.ttarch", "Pack/data.ttarch", false, match, error));
		if (match.exists())
			TS_ASSERT_EQUALS(match.getName(), "DATA.TTARCH");
		TS_ASSERT(error.code.empty());
	}

	void test_rejects_case_collisions() {
		// Combine two directory listings to model case-sensitive enumeration on any host.
		TS_ASSERT(Common::FSNode(fixturePath("Variants")).createDirectory());
		TS_ASSERT(Common::FSNode(fixturePath("Variants/pAcK")).createDirectory());
		TS_ASSERT(writeFile("Variants/DATA.TTARCH"));
		Common::FSList names;
		TS_ASSERT(Common::FSNode(fixturePath("Variants")).getChildren(names, Common::FSNode::kListAll));
		names.push_back(Common::FSNode(fixturePath("Pack")));
		names.push_back(Common::FSNode(fixturePath("Pack/data.ttarch")));

		Common::FSNode match;
		Telltale::Diagnostic error;
		TS_ASSERT(!Telltale::Internal::findUniqueChild(names, "Pack", "Pack", true, match, error));
		TS_ASSERT_EQUALS(error.code, "ambiguous_archive");
		TS_ASSERT_EQUALS(error.resource, "Pack");
		error.clear();

		TS_ASSERT(!Telltale::Internal::findUniqueChild(names, "data.ttarch", "Pack/data.ttarch", false, match, error));
		TS_ASSERT_EQUALS(error.code, "ambiguous_archive");
		TS_ASSERT_EQUALS(error.resource, "Pack/data.ttarch");
	}

	void test_production_metadata() {
		const ADGameFileDescription expected[] = {
			{ "Pack/1_MonkeyIsland101_pc_data.ttarch", 0, "64244470dfc9bcb14510c2814685efc7", 25891853 },
			{ "Pack/2_MonkeyIsland101_pc_voice.ttarch", 0, "8c845b97d466e716bee76255cdb4c633", 32191594 },
			{ "Pack/3_MonkeyIsland101_pc_ms.ttarch", 0, "2b4d2edb453bdd2a9ea9b7c27eea6e20", 36285685 },
			{ "Pack/4_MonkeyIsland101_pc_tx.ttarch", 0, "9a1505a00ae26b23904409822c20d597", 78806795 },
		};

		TS_ASSERT_EQUALS(Telltale::kBuildMD5Bytes, 5000u);
		const ADGameFileDescription *files = Telltale::kGameDescriptions[0].filesDescriptions;
		for (uint i = 0; i < ARRAYSIZE(expected); ++i) {
			TS_ASSERT_EQUALS(Common::String(files[i].fileName), expected[i].fileName);
			TS_ASSERT_EQUALS(Common::String(files[i].md5), expected[i].md5);
			TS_ASSERT_EQUALS(files[i].fileSize, expected[i].fileSize);
		}
		TS_ASSERT(!files[ARRAYSIZE(expected)].fileName);
	}

	void test_episode_descriptors_are_distinct_and_audit_only() {
		const ADGameDescription *chapter1 = Telltale::findGameDescription("tomi101");
		const ADGameDescription *chapter2 = Telltale::findGameDescription("TOMI102");
		TS_ASSERT(chapter1 != nullptr);
		TS_ASSERT(chapter2 != nullptr);
		if (!chapter1 || !chapter2)
			return;

		TS_ASSERT_EQUALS(Common::String(chapter1->gameId), "tomi101");
		TS_ASSERT_EQUALS(Common::String(chapter2->gameId), "tomi102");
		TS_ASSERT_EQUALS(Common::String(chapter1->extra ? chapter1->extra : ""), "");
		TS_ASSERT_EQUALS(Common::String(chapter2->extra ? chapter2->extra : ""), "Archive diagnostics only");
		TS_ASSERT(chapter1->flags & ADGF_UNSTABLE);
		TS_ASSERT(chapter2->flags & ADGF_UNSTABLE);

		const ADGameFileDescription *chapter1Files = chapter1->filesDescriptions;
		const ADGameFileDescription *chapter2Files = chapter2->filesDescriptions;
		for (uint i = 0; i < 4; ++i) {
			TS_ASSERT(chapter1Files[i].fileName != nullptr);
			TS_ASSERT(chapter2Files[i].fileName != nullptr);
			TS_ASSERT(!Common::String(chapter1Files[i].fileName).equalsIgnoreCase(chapter2Files[i].fileName));
		}
		TS_ASSERT(!chapter1Files[4].fileName);
		TS_ASSERT(!chapter2Files[4].fileName);

		const ADGameFileDescription expectedChapter2[] = {
			{ "Pack/1_MonkeyIsland102_pc_data.ttarch", 0, "bc5ae76dddd693c743dd0d81295343a7", 118155043 },
			{ "Pack/2_MonkeyIsland102_pc_voice.ttarch", 0, "0eb42823e162074a94daa430cd84086d", 45189529 },
			{ "Pack/3_MonkeyIsland102_pc_ms.ttarch", 0, "18cbd297d4d543f701d394f74877234e", 18005800 },
			{ "Pack/4_MonkeyIsland102_pc_tx.ttarch", 0, "c8a253b401663f428ab2d4b16ada613b", 68591782 }
		};
		for (uint i = 0; i < ARRAYSIZE(expectedChapter2); ++i) {
			TS_ASSERT_EQUALS(Common::String(chapter2Files[i].fileName), expectedChapter2[i].fileName);
			TS_ASSERT_EQUALS(Common::String(chapter2Files[i].md5), expectedChapter2[i].md5);
			TS_ASSERT_EQUALS(chapter2Files[i].fileSize, expectedChapter2[i].fileSize);
		}
	}

	void test_episode_two_admission_does_not_fall_back_to_chapter_one() {
		const ADGameDescription *chapter2 = Telltale::findGameDescription("tomi102");
		TS_ASSERT(chapter2 != nullptr);
		if (!chapter2)
			return;

		Telltale::Diagnostic error;
		TS_ASSERT(admitFixture(error));
		TS_ASSERT(!Telltale::admitBuild(Common::FSNode(Common::Path(_directory)), *chapter2, error));
		TS_ASSERT_EQUALS(error.code, "missing_archive");
		TS_ASSERT_EQUALS(error.resource, "Pack/1_MonkeyIsland102_pc_data.ttarch");
	}
};

#endif
