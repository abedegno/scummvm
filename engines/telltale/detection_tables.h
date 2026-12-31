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

#ifndef TELLTALE_DETECTION_TABLES_H
#define TELLTALE_DETECTION_TABLES_H

#include "engines/advancedDetector.h"

namespace Telltale {

constexpr uint32 kBuildMD5Bytes = 5000;

constexpr PlainGameDescriptor kGames[] = {
	{ "tomi101", "Tales of Monkey Island: Chapter 1" },
	{ "tomi102", "Tales of Monkey Island: Chapter 2 - The Siege of Spinner Cay" },
	{ nullptr, nullptr }
};

constexpr ADGameDescription kGameDescriptions[] = {
	{
		"tomi101",
		nullptr,
		AD_ENTRY4s(
			"Pack/1_MonkeyIsland101_pc_data.ttarch",  "64244470dfc9bcb14510c2814685efc7", 25891853,
			"Pack/2_MonkeyIsland101_pc_voice.ttarch", "8c845b97d466e716bee76255cdb4c633", 32191594,
			"Pack/3_MonkeyIsland101_pc_ms.ttarch",    "2b4d2edb453bdd2a9ea9b7c27eea6e20", 36285685,
			"Pack/4_MonkeyIsland101_pc_tx.ttarch",    "9a1505a00ae26b23904409822c20d597", 78806795
		),
		Common::EN_ANY,
		Common::kPlatformWindows,
		ADGF_UNSTABLE,
		GUIO0()
	},
	{
		"tomi102",
		"Archive diagnostics only",
		AD_ENTRY4s(
			"Pack/1_MonkeyIsland102_pc_data.ttarch",  "bc5ae76dddd693c743dd0d81295343a7", 118155043,
			"Pack/2_MonkeyIsland102_pc_voice.ttarch", "0eb42823e162074a94daa430cd84086d", 45189529,
			"Pack/3_MonkeyIsland102_pc_ms.ttarch",    "18cbd297d4d543f701d394f74877234e", 18005800,
			"Pack/4_MonkeyIsland102_pc_tx.ttarch",    "c8a253b401663f428ab2d4b16ada613b", 68591782
		),
		Common::EN_ANY,
		Common::kPlatformWindows,
		ADGF_UNSTABLE,
		GUIO0()
	},
	AD_TABLE_END_MARKER
};

} // End of namespace Telltale

#endif
