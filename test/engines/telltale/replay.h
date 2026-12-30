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
#include "common/memstream.h"
#include "telltale/replay.h"

class TelltaleReplayTestSuite : public CxxTest::TestSuite {
public:
	void testReplayRecordsOnlyValidatedGuestFilesAndClock() {
		using namespace Telltale;
		ReplayLog log;
		ScriptSaves::Names names;
		TS_ASSERT(log.saveFiles(names));
		names.push_back("101_auto.save");
		names.push_back("101_03-17-2025_09-30-57.save");
		TS_ASSERT(log.saveFiles(names));
		names.push_back("101_auto.save");
		TS_ASSERT(!log.saveFiles(names));
		names.back() = "../101_auto.save";
		TS_ASSERT(!log.saveFiles(names));
		TS_ASSERT(!log.date("00/15/2026 12:05:00"));
		TS_ASSERT(!log.date("07/15/2026 12:05:00/"));
		TS_ASSERT(log.date("07/15/2026 12:05:00"));
		TS_ASSERT(log.frame(2));
		TS_ASSERT(log.mouse(4, 2));
		Common::MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
		TS_ASSERT(log.completed().write(out));
		Common::MemoryReadStream in(out.getData(), out.size());
		ReplayLog saved;
		TS_ASSERT(saved.read(in));
		TS_ASSERT_EQUALS(saved.count(), 4u);
		TS_ASSERT_EQUALS(saved.duration(), 2.0f);
		TS_ASSERT_EQUALS(log.count(), 5u);
		ReplayLog::Event e;
		uint p = 0;
		TS_ASSERT(saved.next(p, e) && e.kind == ReplayLog::kSaveFiles && e.files.empty());
		TS_ASSERT(saved.next(p, e) && e.kind == ReplayLog::kSaveFiles && e.files.size() == 2);
		if (e.files.size() == 2)
			TS_ASSERT_EQUALS(e.files[1], names[1]);
		TS_ASSERT(saved.next(p, e) && e.kind == ReplayLog::kDate && e.date == "07/15/2026 12:05:00");
		TS_ASSERT(saved.next(p, e) && e.kind == ReplayLog::kFrame);
		TS_ASSERT(!saved.next(p, e));
	}

	void testProfileRoundtripRejectsForeignSavesAndUntrustedSettings() {
		using namespace Telltale;
		PlayerProfile profile;
		profile.settings[PlayerProfile::kMusic] = 8;
		profile.settings[PlayerProfile::kSubtitles] = 0;
		profile.saves.push_back({"101_auto.save", "12/30/2026 09:32:00", "Example", "first_tag second_tag"});
		ByteBuffer encoded;
		TS_ASSERT(profile.encode(encoded));
		PlayerProfile decoded;
		for (uint n = 0; n < encoded.size(); ++n)
			TS_ASSERT(!decoded.decode(encoded.data(), n));
		TS_ASSERT(decoded.decode(encoded.data(), encoded.size()));
		TS_ASSERT_EQUALS(decoded.settings[PlayerProfile::kMusic], 8);
		TS_ASSERT_EQUALS(decoded.settings[PlayerProfile::kSubtitles], 0);
		TS_ASSERT_EQUALS(decoded.settings[PlayerProfile::kHints], PlayerProfile::kUnset);
		ReplayLog log;
		TS_ASSERT(log.profile(profile));
		TS_ASSERT(log.frame(2));
		uint pos = 0;
		ReplayLog::Event e;
		TS_ASSERT(log.next(pos, e) && e.kind == ReplayLog::kProfile);
		TS_ASSERT_EQUALS(e.profile.saves.size(), 1u);
		if (!e.profile.saves.empty())
			TS_ASSERT_EQUALS(e.profile.saves.front().story, "first_tag second_tag");
		TS_ASSERT(log.next(pos, e) && e.kind == ReplayLog::kFrame);
		if (encoded.empty())
			return;
		encoded.back() ^= 1;
		TS_ASSERT(!decoded.decode(encoded.data(), encoded.size()));
		TS_ASSERT_EQUALS(decoded.saves.size(), 1u);
		profile.settings[PlayerProfile::kMusic] = 11;
		TS_ASSERT(!log.profile(profile));
		profile.settings[PlayerProfile::kMusic] = 5;
		profile.saves.push_back(profile.saves.front());
		TS_ASSERT(!log.profile(profile));
		profile.saves.back().name = "../../other.save";
		TS_ASSERT(!log.profile(profile));
		profile.saves.back().name = "101_11-11-2026_00-00-08.save";
		profile.saves.back().story = "Label()";
		TS_ASSERT(!log.profile(profile));
	}

	void testRolloverPreservesTheUnderlyingSelection() {
		using namespace Telltale;
		ReplayLog log;
		TS_ASSERT(log.rollover("arrow", "setting"));
		TS_ASSERT(log.rollover("text"));
		TS_ASSERT(!log.rollover("text", Common::String(256, 'a')));
		uint pos = 0;
		ReplayLog::Event e;
		TS_ASSERT(log.next(pos, e) && e.kind == ReplayLog::kRollover);
		TS_ASSERT_EQUALS(e.input.agent, "arrow");
		TS_ASSERT_EQUALS(e.input.hiddenAgent, "setting");
		TS_ASSERT(log.next(pos, e) && e.kind == ReplayLog::kRollover);
		TS_ASSERT_EQUALS(e.input.agent, "text");
		TS_ASSERT(e.input.hiddenAgent.empty());
	}

	void testInputIncludesHiddenHitUnderVisibleBlocker() {
		using Telltale::ReplayLog;
		Telltale::InputEvent input;
		input.code = 768;
		input.agent = "blocker";
		input.hiddenAgent = "slot";
		ReplayLog log;
		TS_ASSERT(log.input(input));
		input.hiddenAgent.clear();
		TS_ASSERT(log.input(input));
		input.hiddenAgent = Common::String("a\0b", 3);
		TS_ASSERT(!log.input(input));
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(log.write(output));
		Common::MemoryReadStream stream(output.getData(), output.size());
		ReplayLog read;
		TS_ASSERT(read.read(stream));
		ReplayLog::Event event;
		uint pos = 0;
		TS_ASSERT(read.next(pos, event) && event.kind == ReplayLog::kInput);
		TS_ASSERT_EQUALS(event.input.agent, "blocker");
		TS_ASSERT_EQUALS(event.input.hiddenAgent, "slot");
		TS_ASSERT(read.next(pos, event) && event.input.hiddenAgent.empty());
		TS_ASSERT(!read.next(pos, event));
	}

	void testRewindStopsBeforeInputQueuedForTheNextFrame() {
		using namespace Telltale;
		ReplayLog log;
		InputEvent input;
		input.code = 768;
		TS_ASSERT(log.mouse(10, 20));
		TS_ASSERT_EQUALS(log.frameEnd(0), 0u);
		TS_ASSERT(log.frame(.5f));
		const uint before = log.frameEnd(.5f);
		TS_ASSERT(before > 0);
		TS_ASSERT(log.mouse(30, 40));
		TS_ASSERT(log.rollover("deck"));
		TS_ASSERT(log.input(input));
		TS_ASSERT_EQUALS(log.frameEnd(.5f), before);
		TS_ASSERT(log.frame(1.f));
		const uint pressed = log.frameEnd(1.f);
		input.phase = 1;
		TS_ASSERT(log.input(input));
		TS_ASSERT(log.frame(1.f));
		TS_ASSERT_EQUALS(log.frameEnd(.25f), 0u);
		TS_ASSERT_EQUALS(log.frameEnd(.5f), before);
		TS_ASSERT_EQUALS(log.frameEnd(.75f), before);
		TS_ASSERT(pressed > before);
		TS_ASSERT(log.frameEnd(1.f) > pressed);

		uint pos = before;
		ReplayLog::Event event;
		TS_ASSERT(log.next(pos, event) && event.kind == ReplayLog::kMouse);
		TS_ASSERT_EQUALS(event.mouseY, 40);
		pos = log.frameEnd(1.f);
		TS_ASSERT(!log.next(pos, event));
	}

	void testSerializedReplayPreservesInputOrderAndExactFrameClock() {
		using namespace Telltale;
		ReplayLog log;
		TS_ASSERT(log.mouse(31, 98));
		TS_ASSERT(log.frame(0.12345f));
		TS_ASSERT(log.rollover("actor"));
		InputEvent event;
		event.code = 768;
		event.phase = 1;
		event.agent = "actor";
		event.x = 0.75f;
		event.y = 0.125f;
		TS_ASSERT(log.input(event));
		TS_ASSERT(log.frame(1.5f));
		Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
		TS_ASSERT(log.write(stream));
		Common::MemoryReadStream in(stream.getData(), stream.size());
		ReplayLog replay;
		TS_ASSERT(replay.read(in));
		TS_ASSERT_EQUALS(replay.duration(), 1.5f);
		TS_ASSERT_EQUALS(replay.count(), 5U);
		uint pos = 0;
		ReplayLog::Event e;
		TS_ASSERT(replay.next(pos, e) && e.kind == ReplayLog::kMouse);
		TS_ASSERT_EQUALS(e.mouseX, 31);
		TS_ASSERT_EQUALS(e.mouseY, 98);
		TS_ASSERT(replay.next(pos, e) && e.kind == ReplayLog::kFrame);
		TS_ASSERT_EQUALS(e.time, 0.12345f);
		TS_ASSERT(replay.next(pos, e) && e.kind == ReplayLog::kRollover);
		TS_ASSERT_EQUALS(e.input.agent, "actor");
		TS_ASSERT(replay.next(pos, e) && e.kind == ReplayLog::kInput);
		TS_ASSERT_EQUALS(e.input.code, 768U);
		TS_ASSERT_EQUALS(e.input.phase, 1U);
		TS_ASSERT_EQUALS(e.input.agent, "actor");
		TS_ASSERT_EQUALS(e.input.x, 0.75f);
		TS_ASSERT_EQUALS(e.input.y, 0.125f);
		TS_ASSERT(replay.next(pos, e) && e.kind == ReplayLog::kFrame);
		TS_ASSERT_EQUALS(e.time, 1.5f);
		TS_ASSERT(!replay.next(pos, e));
	}

	void testSaveSlotLeavesScummVMMetadataOutsideTheReplay() {
		using namespace Telltale;
		ReplayLog log, loaded;
		TS_ASSERT(log.frame(12.25f));
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(log.write(output));
		const uint32 end = output.pos();
		output.write("SVMCR", 6);
		output.writeUint32LE(end);
		Common::MemoryReadStream raw(output.getData(), output.size());
		TS_ASSERT(!loaded.read(raw));
		Common::MemoryReadStream slot(output.getData(), output.size());
		TS_ASSERT(loaded.readSlot(slot));
		TS_ASSERT_EQUALS(slot.pos(), end);
		TS_ASSERT_EQUALS(loaded.duration(), 12.25f);
		output.getData()[end - 1] ^= 1;
		Common::MemoryReadStream damaged(output.getData(), output.size());
		TS_ASSERT(!loaded.readSlot(damaged));
		TS_ASSERT_EQUALS(loaded.duration(), 12.25f);
	}

	void testDamagedOrUnorderedReplaysCannotReplaceACheckpoint() {
		using namespace Telltale;
		ReplayLog log;
		TS_ASSERT(log.frame(0));
		TS_ASSERT(log.frame(1));
		TS_ASSERT(!log.frame(0.5f));
		TS_ASSERT(!log.rollover(Common::String("a\0b", 3)));
		TS_ASSERT(!log.mouse(40000, 0));
		TS_ASSERT_EQUALS(log.count(), 2U);
		Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
		TS_ASSERT(log.write(stream));
		ReplayLog saved;
		TS_ASSERT(saved.frame(2));
		for (int i = 0; i < stream.size(); ++i) {
			Common::MemoryReadStream shortRead(stream.getData(), i);
			TS_ASSERT(!saved.read(shortRead));
			stream.getData()[i] ^= 1;
			Common::MemoryReadStream corrupt(stream.getData(), stream.size());
			TS_ASSERT(!saved.read(corrupt));
			stream.getData()[i] ^= 1;
			TS_ASSERT_EQUALS(saved.duration(), 2);
		}
	}
};
