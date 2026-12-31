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
#include "test/engines/telltale/fixtures.h"
#include "telltale/dialog_graph.h"
#include "telltale/preferences.h"
#include "telltale/script_scheduler.h"

class TelltaleDialogGraphTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using DialogGraph = Telltale::DialogGraph;
	using DialogPlan = Telltale::DialogPlan;

	enum Variant {
		kNormal, kConditional, kDuplicate, kRandom, kMultiple, kNoChore, kShortHeader,
		kWithChild, kNoteOnly, kJoined, kManyChildren, kClearEyes, kDisplayText, kNoteTrack, kBadMode,
		kExtraTypes, kSwappedHandles, kExchangeScript, kChatter, kStringCondition, kOneShot
	};

	struct Fixture {
		Variant variant;
		uint64 integerKey;
		uint32 propertySize = 0, mirror = 0, itemId = 0, exchangeId = 0, noteId = 0;
		uint32 lineId = 0, choreName = 0, script = 0, action = 0, ruleName = 0, lineTable = 0;
		uint32 childCount = 0;
		ByteBuffer bytes;

		void word(uint32 n) { TelltaleFixtures::word(bytes, n); }

		void symbol(uint64 n) {
			word((uint32)n);
			word((uint32)(n >> 32));
		}

		void string(const char *s) {
			word(strlen(s));
			bytes.push_back(ByteBuffer((const byte *)s, strlen(s)));
		}

		void descriptor(uint64 hash, uint32 version) {
			symbol(hash);
			word(version);
		}

		void header() {
			bytes = ByteBuffer((const byte *)"ERTM", 4);
			word(variant == kShortHeader ? 21 : 22);
			descriptor(0x2889e11388057333ULL, 0xf282d961);
			descriptor(0x21a8fc5dae03ec53ULL, 0x17c7d017);
			descriptor(0xa8dbc2eed698f1f7ULL, 0xb014c00c);
			descriptor(0x84283cb979d71641ULL, 0x1d4adba7);
			descriptor(0x642be32f4f601913ULL, 0xe11333b3);
			descriptor(0x2b7b462f08600b16ULL, 0x2f18d0de);
			descriptor(0x004f023463d89fb0ULL, 0x8472f3d3);
			descriptor(0x5549d9efe67060e1ULL, 0x9a047531);
			descriptor(0x114636e822613a22ULL, 0x74ea7e43);
			descriptor(0xb705c1a4e971420eULL, 0x5f488530);
			descriptor(0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7);
			if (variant != kShortHeader)
				descriptor(0xa5b4e0529a022754ULL, 0xe1bc3af9);
			descriptor(0x5e8e668fa8fb358aULL, 0xe9706a56);
			descriptor(0x8334108bb349af70ULL, 0xf6d56858);
			descriptor(0x611f82638f3b907eULL, 0xe7504a8f);
			descriptor(0x4bd04e27e6716ea0ULL, 0xb5de5a2f);
			descriptor(0x94f2381a8bf90242ULL, 0x572681fd);
			descriptor(0x48588668f74fed9fULL, 0xdd92e1db);
			descriptor(0x256cb1262a9a3996ULL, 0xd01a93e0);
			descriptor(0x94c4526cf9f79ac5ULL, 0x40294055);
			descriptor(0x8dfbe8814110bb35ULL, 0x8a727482);
			descriptor(0x1c60016d94ab64b0ULL, 0x9ef3e0bc);
			for (uint32 n : {1, 1, 7, 9, 12, 5, 2, 0, 2, 7, 3, 1, 5, 56})
				word(n);
			string("dialogs\\sample.dlg");
			for (uint32 n : {0, 0, 0, 2, 2, 3, 1, 3, 7})
				word(n);
		}

		void property(const char *agent, uint64 key, bool anim, bool text = false) {
			string(agent);
			word(1);
			word(0);
			word(0);
			propertySize = bytes.size();
			const char *idle = variant == kClearEyes ? "" : "idle.chore";
			word(anim ? 36 + strlen(idle) : text ? 35 : 29);
			word(1);
			symbol(anim ? 0xa5b4e0529a022754ULL : text ? 0xcd9c6e605f5af4b4ULL : 0x9004c5587575d6c0ULL);
			word(1);
			symbol(key);
			if (anim) {
				string("");
				string(idle);
			} else if (text) {
				string("Oak");
			} else {
				bytes.push_back('1');
			}
			string(agent);
			word(1);
			mirror = bytes.size();
			symbol(key);
			bytes.push_back(text ? '1' : '0');
		}

		void pairedProperties(bool handles) {
			const char *actor = handles ? "River" : "Field";
			const bool swapped = variant == kSwappedHandles;
			const uint64 first = handles ? (swapped ? 0xa4bf13ac9a8d1f4eULL : 0xcd44104758afdc7fULL) : integerKey;
			const uint64 second = handles ? (swapped ? 0xcd44104758afdc7fULL : 0xa4bf13ac9a8d1f4eULL) : 45;
			string(actor);
			word(1);
			word(0);
			word(0);
			const uint32 begin = bytes.size();
			word(0);
			word(2);
			symbol(handles ? 0x471a8a4511f0cca6ULL : 0x99d7c52ea7f0f97dULL);
			word(1);
			symbol(first);
			if (handles)
				string("bank.wbox");
			else
				word(3);
			symbol(handles ? 0x52a09151f1c3f2c7ULL : 0xcd9c6e605f5af4b4ULL);
			word(1);
			symbol(second);
			string(handles ? "water.d3dtx" : "Oak");
			WRITE_LE_UINT32(bytes.data() + begin, bytes.size() - begin);
			string(actor);
			word(2);
			symbol(second);
			bytes.push_back('0');
			symbol(first);
			bytes.push_back('0');
		}

		void node(uint32 type, uint32 uid, const char *chore = "", bool rule = false) {
			word(type);
			word(uid);
			string(chore);
			bytes.push_back('0');
			word(0);
			word(0);
			word(rule);
			if (rule) {
				word(0);
				ruleName = bytes.size();
				string(type == 1 ? "sample.dlg:" : "sample.dlg:Leaf");
				word(7);
				for (int group = 0; group < 3; ++group) {
					word(variant == kBadMode && group == 0 ? 2 : 1);
					const bool condition = group == 0 && (variant == kConditional || variant == kChatter || variant == kStringCondition);
					const bool extra = variant == kExtraTypes || variant == kSwappedHandles;
					word(group == 1 ? (extra ? 4 : 2) : (condition ? 1 : 0));
					if (condition)
						property(variant == kConditional ? "Oak" : "Game Logic", 20, false, variant == kStringCondition);
					if (group == 1) {
						if (variant == kShortHeader)
							property("Oak", 3, false);
						else
							property("Oak", variant == kClearEyes ? 0xd55f4f3330ea8c1dULL : 0x1a23907d9f49150bULL, true);
						action = bytes.size();
						property("Pine", 17, false);
						if (extra) {
							pairedProperties(false);
							pairedProperties(true);
						}
					}
					const bool nested = group == 0 && (variant == kWithChild || variant == kJoined || variant == kManyChildren);
					childCount = bytes.size();
					const int children = variant == kManyChildren ? 10 : 2;
					word(nested ? children : 0);
					if (nested) {
						for (int i = 0; i < children; ++i) {
							word(1);
							word(1);
							property(variant == kManyChildren ? "Game Logic" : "Oak", i + 60, false);
							word(0);
							word(1);
							word(1);
							const char label[] = {'0', char('0' + (i == 3 ? 5 : i)), 0};
							string(label);
						}
					}
					word(group == 0 && variant == kJoined ? 2 : 1);
					word(group == 0 ? 1 : 2);
					string("0");
				}
			}
			word(0);
		}

		void item(const char *label, uint32 id, bool first) {
			node(2, first ? 120 : 160, first ? "staged.chore" : "", first);
			if (first)
				itemId = bytes.size();
			if (variant == kMultiple || variant == kChatter) {
				word(first ? 2 : 0);
				if (first) {
					word(8);
					word(9);
				}
			} else {
				word(1);
				word(id);
			}
			string(label);
			word(variant == kDisplayText && first ? 123 : 0xffffffff);
			word(first ? (variant == kRandom || variant == kChatter ? 3 : variant == kOneShot ? 2 : 1) : 0);
			if (first)
				script = bytes.size();
			string(first ? "Start()" : "");
			string(first ? "Finish()" : "");
			word(0);
			word(0);
			bytes.push_back('1');
			bytes.push_back('0');
			word(0);
			bytes.push_back('0');
			bytes.push_back('1');
			bytes.push_back(variant == kDisplayText && first ? '1' : '0');
			word(0);
			symbol(variant == kNoChore && first ? 0x2f7d5be8e9d3494aULL : 0);
		}

		void exchange(bool first) {
			const bool noteOnly = variant == kNoteOnly || variant == kNoteTrack;
			node(1, first ? 210 : 230, "", noteOnly && !first);
			if (first && noteOnly) {
				for (uint32 n : {3, 10, 1, 11, 1, 12, 1})
					word(n);
			} else if (noteOnly) {
				for (uint32 n : {1, 1, 2})
					word(n);
			} else if (first) {
				for (uint32 n : {1, 11, 1})
					word(n);
			} else {
				lineId = bytes.size() + 4;
				for (uint32 n : {3, 12, 1, 1, 2, 10, 1})
					word(n);
			}
			word(0);
			string("");
			string(variant == kExchangeScript && !first ? "Advance()" : "");
			word(variant == kDisplayText && !first ? 124 : 0xffffffff);
			word(0);
			choreName = bytes.size();
			string(first ? "other.chore" : (variant == kNoChore || variant == kNoteOnly ? "" : "path.chore"));
			word(0);
			word(first ? 1 : 2);
			word(first ? 0 : 1);
			if (!first) {
				noteId = bytes.size() + 4;
				for (uint32 n : {20, 1, 0, 1, 1})
					word(n);
				string("Writer");
				for (byte n : {12, 13, 11, 7, 0, 109, 3, 6, 0, 1})
					bytes.push_back(n);
				string("Tag");
				string("decoy.chore");
			}
		}

		void conversation(bool mixed = false, bool once = false) {
			// A separate greeting, an ordered pair of choices and a sign-off.
			ByteBuffer source = bytes;
			bytes.resize(8);
			for (int index : {0, -1, 2, 3, -2, 1, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17, 18, 19, 20}) {
				if (index == -1)
					descriptor(0x15872bfc583bb75dULL, 0x374093c3);
				else if (index == -2)
					descriptor(0xa109b32c60da96d0ULL, 0xc00d8f3b);
				else
					bytes.push_back(ByteBuffer(source.data() + 8 + 12 * index, 12));
			}
			if (mixed) {
				bytes.push_back(ByteBuffer(source.data() + 8 + 12 * 21, 12));
				WRITE_LE_UINT32(bytes.data() + 4, 23);
			}
			for (uint32 n : {1, 4, 7, 9, 12, 5, 2, 1, 1})
				word(n);
			word(mixed);
			if (mixed)
				word(5);
			word(mixed);
			if (mixed)
				word(5);
			word(56);
			string("dialogs\\sample.dlg");
			for (uint32 n : {15, 1, 2, mixed ? 5 : 4, 2, 3, mixed ? 1 : 0})
				word(n);
			word(1);
			node(4, 101, "rest.chore");
			string("Talk");
			word(2);
			childCount = bytes.size();
			word(4); word(2);
			word(2); word(4);
			node(3, 102, "talk.chore");
			string("Topics");
			word(2); word(6);
			itemId = bytes.size();
			word(3);
			word(0); word(0); word(0);
			word(1); word(7);
			string("Start()"); string("End()");
			bytes.push_back('1');
			node(3, 103);
			string("Start");
			word(0); word(0); word(0);
			word(1); word(1);
			word(0); word(0); word(0);
			bytes.push_back('1');
			for (uint32 n : {1, 3, 5, 6, 7})
				if (mixed || n != 5)
					word(n);
			for (uint32 n : {1, 3, 5, 6, 7}) {
				if (!mixed && n == 5)
					continue;
				node(2, 104 + n);
				const bool exchange = n == 1 || n == (mixed ? 5u : 7u);
				word(exchange);
				if (exchange)
					word(n == 1 ? 8 : 9);
				string(n == 1 ? "Enter" : n == 5 ? "Look" : "");
				word(n == 3 || n == 6 ? 500 + n : 0xffffffff);
				word(once && (n == 1 || n == 6) ? 2 : 0); word(0); word(0);
				word(n == 1 || n == 5 ? 0 : 2);
				string(n == 1 ? "Topics" : "");
				bytes.push_back('1'); bytes.push_back('0');
				word(0);
				bytes.push_back('0'); bytes.push_back('1'); bytes.push_back('0');
				word(0); symbol(0);
			}
			word(8); word(9);
			exchange(true);
			exchange(false);
			for (uint32 n : {10, 11, 12})
				word(n);
			for (uint32 n : {330, 350, 370}) {
				node(0xfeedface, n);
				word(n + 3);
			}
			if (mixed) {
				word(5);
				node(5, 450);
				string("Tree");
				word(501);
			}
		}

		explicit Fixture(Variant v = kNormal, uint64 key = 44) : variant(v), integerKey(key) {
			header();
			item("Leaf", 9, true);
			item(variant == kDuplicate || variant == kChatter ? "LEAF" : "Stone", 8, false);
			exchangeId = bytes.size();
			word(8);
			word(9);
			exchange(true);
			exchange(false);
			lineTable = bytes.size();
			for (uint32 n : {10, 11, 12})
				word(n);
			for (uint32 n : {330, 350, 370}) {
				node(0xfeedface, n);
				word(n + 3);
			}
			word(5);
			node(5, 450);
			string("Tree");
			word(501);
		}
	};

public:
	void test_loaded_dialog_handles_resolve_items_without_an_agent_property() {
		class Store : public Telltale::ResourceStore {
		public:
			using Telltale::ResourceStore::mount;
		};
		const Fixture f;
		auto bytes = TelltaleFixtures::fixture("sample.dlg", "empty", 0, f.bytes.size());
		bytes.resize(bytes.size() - 3);
		bytes.push_back(f.bytes);
		WRITE_LE_UINT32(bytes.data() + 20, f.bytes.size());
		Diagnostic error;
		Store store;
		TS_ASSERT(store.mount("test", TelltaleFixtures::open(bytes, error), error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		uint32 id;
		const auto result = scheduler.startAuthored(R"lua(
			local d = Load("sample.dlg")
			assert(ResourceGetName(d)=="sample.dlg")
			assert(DialogExists(d,"Leaf",true))
			assert(not DialogExists(d,"absent",true))
			assert(DialogExists("Sample.dlg","Leaf",true))
			assert(not DialogExists("sample","absent",true))
			assert(DialogGetSoloItemUserdata("sample.dlg","Leaf")==DialogGetSoloItemUserdata(d,"Leaf"))
			assert(not pcall(DialogExists,"../sample.dlg","Leaf",true))
			assert(not pcall(DialogExists,"sample.dlg"..string.char(0),"Leaf",true))
			assert(not pcall(DialogExists,"","Leaf",true))
			assert(not pcall(DialogRun,"sample.dlg","Leaf"))
			assert(not pcall(Load,"absent.dlg"))
			assert(not pcall(Load,"../sample.dlg"))
			assert(not pcall(DialogExists,{},"Leaf",true))
			GarbageCollect()
			assert(DialogExists(d,"Leaf",true))
		)lua", "loaded dialogue", 2000, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
	}

	void test_conversations_validate_the_full_link_graph() {
		Fixture f;
		f.conversation();
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		for (uint offset : {f.childCount, f.itemId, 24u}) {
			ByteBuffer invalid = f.bytes;
			WRITE_LE_UINT32(invalid.data() + offset, 0);
			TS_ASSERT(!graph.parse(invalid, "sample.dlg", error));
		}
		TS_ASSERT_EQUALS(graph.items().size(), 4u);
		TS_ASSERT(!graph.exists("Enter"));
	}

	void test_scene_can_mix_independent_items_text_and_conversations() {
		Fixture f;
		f.conversation(true);
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		TS_ASSERT(graph.exists("Look"));
		TS_ASSERT(!graph.exists("Enter"));
		uint32 language = 0;
		TS_ASSERT(graph.textId("Tree", language));
		TS_ASSERT_EQUALS(language, 501u);
		Telltale::ConversationState state;
		TS_ASSERT(graph.startConversation("Talk", "Start", state, error));
		Telltale::DialogPlan plan;
		TS_ASSERT(graph.select("Look", Telltale::PropertySet(), 0, 0, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 9u);
		TS_ASSERT(!graph.select("Enter", Telltale::PropertySet(), 0, 0, plan, error));
		// Editor placeholders consume a record but have no translatable text.
		WRITE_LE_UINT32(f.bytes.data() + f.bytes.size() - 4, 0xffffffff);
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		TS_ASSERT(!graph.textId("Tree", language));
		WRITE_LE_UINT32(f.bytes.data() + f.bytes.size() - 4, 0);
		TS_ASSERT(!graph.parse(f.bytes, "sample.dlg", error));
		WRITE_LE_UINT32(f.bytes.data() + f.bytes.size() - 4, 501);
		// Conversation indices cannot claim an independent item.
		WRITE_LE_UINT32(f.bytes.data() + f.itemId, 5);
		TS_ASSERT(!graph.parse(f.bytes, "sample.dlg", error));
	}

	void test_once_only_greeting_and_answer_are_exhausted_independently() {
		Fixture f;
		f.conversation(false, true);
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		Telltale::ConversationState state;
		DialogPlan plan;
		Common::HashMap<uint32, uint32> previous;
		auto step = [&](uint answer = 0) {
			return graph.advance(state, answer, Telltale::PropertySet(), 0, previous, plan, error);
		};
		TS_ASSERT(graph.startConversation("Talk", "", state, error));
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(plan.exchangeId, 8u);
		TS_ASSERT(step());
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(state.choices.size(), 2u);
		TS_ASSERT(step(1));
		TS_ASSERT_EQUALS(plan.itemId, 6u);
		TS_ASSERT(graph.startConversation("Talk", "Topics", state, error));
		TS_ASSERT(step());
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(state.choices.size(), 1u);
		if (!state.choices.empty())
			TS_ASSERT_EQUALS(state.choices[0].itemId, 3u);
		TS_ASSERT(graph.startConversation("Talk", "", state, error));
		TS_ASSERT(step());
		TS_ASSERT(state.phase == Telltale::ConversationState::kFinished);
	}

	void test_conversation_plays_entry_choice_and_exit_in_presentation_order() {
		Fixture f;
		f.conversation();
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		Telltale::PropertySet logic;
		Telltale::ConversationState state;
		DialogPlan plan;
		Common::HashMap<uint32, uint32> previous;
		auto step = [&](uint answer = 0) { return graph.advance(state, answer, logic, 0, previous, plan, error); };
		TS_ASSERT(!graph.startConversation("Other", "", state, error));
		TS_ASSERT(!graph.startConversation("Talk", "Unknown", state, error));
		TS_ASSERT(graph.startConversation("talk", "", state, error));
		TS_ASSERT_EQUALS(graph.idleChore(state), "rest.chore");
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(plan.chore, "other.chore");
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(plan.beginScript, "Start()");
		TS_ASSERT_EQUALS(graph.idleChore(state), "talk.chore");
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(state.choices.size(), 2u);
		if (state.choices.size() != 2)
			return;
		TS_ASSERT_EQUALS(state.choices[0].displayId, 506u);
		TS_ASSERT_EQUALS(state.choices[1].displayId, 503u);
		TS_ASSERT(!step(3));
		TS_ASSERT(!step());
		TS_ASSERT(step(2));
		TS_ASSERT_EQUALS(plan.itemId, 3u);
		TS_ASSERT(state.choices.empty());
		TS_ASSERT(!step(1));
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(plan.chore, "path.chore");
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(plan.endScript, "End()");
		TS_ASSERT(step());
		TS_ASSERT(state.phase == Telltale::ConversationState::kFinished);
		TS_ASSERT(graph.startConversation("Talk", "topics", state, error));
		TS_ASSERT(step());
		TS_ASSERT_EQUALS(plan.beginScript, "Start()");
	}

	void test_dock_intro_repairs_only_the_known_music_call_for_playback() {
		const char *dock = "env_flotsamtowndock.dlg";
		Telltale::DialogItem item;
		item.id = 182;
		item.name = "cs_introToAct2";
		const Common::String cue = "town-pox-jungle";
		const Common::String damaged = "Game_SetMusic( \"" + cue + ", nil, 2.5, false );";
		const Common::String fixed = "Game_SetMusic( \"" + cue + "\", nil, 2.5, false );";
		item.endScript = damaged;
		TS_ASSERT_EQUALS(item.playbackEndScript(dock), fixed);
		TS_ASSERT_EQUALS(item.playbackEndScript("ENV_FLOTSAMTOWNDOCK.DLG"), fixed);
		TS_ASSERT_EQUALS(item.endScript, damaged);
		TS_ASSERT_EQUALS(item.playbackEndScript("other.dlg"), damaged);
		item.id++;
		TS_ASSERT_EQUALS(item.playbackEndScript(dock), damaged);
		item.id--;
		item.endScript = fixed;
		TS_ASSERT_EQUALS(item.playbackEndScript(dock), fixed);
		item.endScript = damaged;
		item.endScript.setChar('3', item.endScript.find('2'));
		TS_ASSERT_EQUALS(item.playbackEndScript(dock), item.endScript);
	}

	void test_follows_item_and_line_ids_and_keeps_scripts_and_typed_actions() {
		Diagnostic error;
		DialogGraph graph;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture().bytes, "SamPle.DLG", error));
		TS_ASSERT(graph.exists("leAF"));
		TS_ASSERT(graph.plan("leaf", plan, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(plan.itemId, 3U);
		TS_ASSERT_EQUALS(plan.exchangeId, 9U);
		TS_ASSERT_EQUALS(plan.backgroundChore, "staged.chore");
		TS_ASSERT_EQUALS(plan.chore, "path.chore");
		TS_ASSERT_EQUALS(plan.beginScript, "Start()");
		TS_ASSERT_EQUALS(plan.endScript, "Finish()");
		TS_ASSERT_EQUALS(plan.actions.size(), 2U);
		if (plan.actions.size() == 2) {
			TS_ASSERT_EQUALS(plan.actions[0].agent, "Oak");
			TS_ASSERT_EQUALS(plan.actions[0].key, 0x1a23907d9f49150bULL);
			TS_ASSERT_EQUALS(plan.actions[0].value.type, Telltale::PropertyValue::kAnimOrChore);
			TS_ASSERT_EQUALS(plan.actions[0].value.secondary, "idle.chore");
			TS_ASSERT_EQUALS(plan.actions[1].agent, "Pine");
			TS_ASSERT_EQUALS(plan.actions[1].key, 17U);
			TS_ASSERT_EQUALS(plan.actions[1].value.type, Telltale::PropertyValue::kBool);
			TS_ASSERT_EQUALS(plan.actions[1].value.integer, 1);
		}
		TS_ASSERT_EQUALS(plan.languageIds.size(), 2U);
		if (plan.languageIds.size() == 2) {
			TS_ASSERT_EQUALS(plan.languageIds[0], 373U);
			TS_ASSERT_EQUALS(plan.languageIds[1], 333U);
		}
	}

	void test_distinguishes_text_labels_from_solo_items_and_preserves_results_on_miss() {
		Diagnostic error;
		DialogGraph graph;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture().bytes, "sample.dlg", error));
		TS_ASSERT(!graph.exists("Tree"));
		uint32 id = 0;
		TS_ASSERT(graph.textId("tReE", id));
		TS_ASSERT(!graph.textId("Stone", id));
		TS_ASSERT_EQUALS(id, 501U);
		TS_ASSERT(graph.plan("Stone", plan, error));
		TS_ASSERT(!graph.plan("Absent", plan, error));
		TS_ASSERT(!error.code.empty());
		TS_ASSERT_EQUALS(error.resource, "sample.dlg");
		TS_ASSERT_EQUALS(plan.chore, "other.chore");
	}

	void test_rejects_ambiguous_or_unsupported_plans_without_losing_candidate_data() {
		for (Variant v : {kConditional, kWithChild, kDuplicate, kRandom, kMultiple, kNoChore, kExchangeScript}) {
			Diagnostic error;
			DialogGraph graph;
			DialogPlan plan;
			plan.itemId = 44;
			TS_ASSERT(graph.parse(Fixture(v).bytes, "sample.dlg", error));
			TS_ASSERT(graph.exists("Leaf"));
			TS_ASSERT(!graph.plan("Leaf", plan, error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT_EQUALS(plan.itemId, 44U);
		}
	}

	void testSequentialSelectionAdvancesOncePerUseAndHoldsTheLastExchange() {
		DialogGraph graph;
		Diagnostic error;
		Telltale::PropertySet logic;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture(kMultiple).bytes, "sample.dlg", error));
		TS_ASSERT(graph.select("Leaf", logic, 1, 0, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 8u);
		TS_ASSERT(graph.select("leaf", logic, 0, plan.exchangeId, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 9u);
		TS_ASSERT(graph.select("Leaf", logic, 0, plan.exchangeId, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 9u);
		TS_ASSERT(graph.select("Leaf", logic, 1, 37, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 8u);
	}

	void testConsumedOneShotIsUnavailableWhenHistoryIsProvided() {
		DialogGraph graph;
		Diagnostic error;
		Telltale::PropertySet logic;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture(kOneShot).bytes, "sample.dlg", error));
		TS_ASSERT(graph.select("Leaf", logic, 0, 0, plan, error));
		const uint32 consumed = plan.exchangeId;
		TS_ASSERT(consumed != 0);
		TS_ASSERT(!graph.select("Leaf", logic, 0, consumed, plan, error));
		TS_ASSERT_EQUALS(error.code, "dialog_unavailable");
	}

	void testExchangeCanHaveItsOwnScriptOrLeavePlaybackToItsItem() {
		DialogGraph graph;
		Diagnostic error;
		Telltale::PropertySet logic;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture(kExchangeScript).bytes, "sample.dlg", error));
		TS_ASSERT(graph.select("Leaf", logic, 0, 0, plan, error));
		TS_ASSERT_EQUALS(plan.endScript, "Finish()");
		TS_ASSERT_EQUALS(plan.exchangeEnd, "Advance()");
		TS_ASSERT(graph.parse(Fixture(kNoChore).bytes, "sample.dlg", error));
		TS_ASSERT(graph.select("Leaf", logic, 0, 0, plan, error));
		TS_ASSERT(plan.chore.empty());
		TS_ASSERT_EQUALS(plan.symbol, Telltale::Preferences::hash("success", 7));
		TS_ASSERT(plan.exchangeEnd.empty());
		TS_ASSERT_EQUALS(plan.beginScript, "Start()");
	}

	void testNegatedStringConditionComparesTheStoredReply() {
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(Fixture(kStringCondition).bytes, "sample.dlg", error));
		DialogPlan plan;
		Telltale::PropertySet logic;
		logic.entries[20].type = Telltale::PropertyValue::kString;
		logic.entries[20].string = "Pine";
		TS_ASSERT(graph.select("Leaf", logic, 0, 0, plan, error));
		logic.entries[20].string = "Oak";
		TS_ASSERT(!graph.select("Leaf", logic, 0, 0, plan, error));
		TS_ASSERT_EQUALS(error.code, "dialog_unavailable");
		logic.entries[20].type = Telltale::PropertyValue::kBool;
		TS_ASSERT(!graph.select("Leaf", logic, 0, 0, plan, error));
		TS_ASSERT_EQUALS(error.code, "dialog_condition");
	}

	void testConditionalSelectionUsesEligibleExchangesAndPreservesOutputOnFailure() {
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(Fixture(kChatter).bytes, "sample.dlg", error));
		DialogPlan plan;
		Telltale::PropertySet logic;
		TS_ASSERT(!graph.select("Leaf", logic, 0, 0, plan, error));
		TS_ASSERT_EQUALS(error.code, "dialog_condition");
		logic.entries[20].integer = 1;
		TS_ASSERT(graph.select("leaf", logic, 0, 0, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 8u);
		TS_ASSERT(graph.select("Leaf", logic, 0, plan.exchangeId, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 9u);
		TS_ASSERT_EQUALS(plan.actions.size(), 2u);
		TS_ASSERT(graph.select("Leaf", logic, 1, 0, plan, error));
		TS_ASSERT_EQUALS(plan.exchangeId, 9u);
		logic.entries[20].integer = 0;
		TS_ASSERT(!graph.select("Leaf", logic, 1, 0, plan, error));
		TS_ASSERT_EQUALS(error.code, "dialog_unavailable");
		TS_ASSERT_EQUALS(plan.exchangeId, 9u);
		logic.entries[20].type = Telltale::PropertyValue::kFloat;
		TS_ASSERT(!graph.select("Leaf", logic, 0, 0, plan, error));
		TS_ASSERT_EQUALS(error.code, "dialog_condition");
	}

	void test_preserves_presentation_order_and_grouped_conditions_for_branching() {
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(Fixture(kWithChild).bytes, "sample.dlg", error));
		const auto &items = graph.items();
		TS_ASSERT_EQUALS(items.size(), 2U);
		if (items.size() != 2)
			return;
		TS_ASSERT_EQUALS(items[0].name, "Stone");
		TS_ASSERT_EQUALS(items[1].name, "Leaf");
		const auto &children = items[1].conditions.children;
		TS_ASSERT_EQUALS(children.size(), 2U);
		if (children.size() == 2) {
			TS_ASSERT_EQUALS(children[1].properties.size(), 1U);
			if (!children[1].properties.empty())
				TS_ASSERT_EQUALS(children[1].properties[0].key, 61U);
		}
		TS_ASSERT(!graph.exchange(3));
		const auto *exchange = graph.exchange(9);
		TS_ASSERT(exchange);
		if (exchange)
			TS_ASSERT_EQUALS(exchange->chore, "path.chore");
	}

	void test_groups_apply_all_conditions_even_when_the_editor_reuses_child_labels() {
		Diagnostic error;
		DialogGraph graph;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture(kManyChildren).bytes, "sample.dlg", error));
		Telltale::PropertySet logic;
		for (uint key = 60; key < 70; ++key)
			logic.entries[key].integer = 1;
		TS_ASSERT(graph.select("Leaf", logic, 0, 0, plan, error));
		logic.entries[63].integer = 0;
		TS_ASSERT(!graph.select("Leaf", logic, 0, 0, plan, error));
	}

	void test_independent_display_text_and_empty_eye_override() {
		Diagnostic error;
		DialogGraph graph;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture(kDisplayText).bytes, "sample.dlg", error));
		TS_ASSERT(graph.select("Leaf", Telltale::PropertySet(), 0, 0, plan, error));
		TS_ASSERT_EQUALS(plan.displayId, 123u);
		TS_ASSERT(graph.parse(Fixture(kClearEyes).bytes, "sample.dlg", error));
		TS_ASSERT(graph.select("Leaf", Telltale::PropertySet(), 0, 0, plan, error));
		if (!plan.actions.empty()) {
			TS_ASSERT_EQUALS(plan.actions[0].key, 0xd55f4f3330ea8c1dULL);
			TS_ASSERT(plan.actions[0].value.secondary.empty());
		}
	}

	void test_keeps_note_only_rules_separate_from_playable_exchanges() {
		Diagnostic error;
		DialogGraph graph;
		DialogPlan plan;
		TS_ASSERT(graph.parse(Fixture(kNoteOnly).bytes, "sample.dlg", error));
		TS_ASSERT(graph.exists("Leaf"));
		TS_ASSERT(!graph.plan("Leaf", plan, error));
		TS_ASSERT(graph.parse(Fixture(kNoteTrack).bytes, "sample.dlg", error));
		TS_ASSERT(graph.exchange(9) && graph.exchange(9)->chore == "path.chore");
		TS_ASSERT(!graph.parse(Fixture(kBadMode).bytes, "sample.dlg", error));
		TS_ASSERT(graph.parse(Fixture(kJoined).bytes, "sample.dlg", error));
		TS_ASSERT(!graph.plan("Leaf", plan, error));
	}

	void test_loads_a_member_without_the_optional_anim_descriptor() {
		class Store : public Telltale::ResourceStore {
		public:
			bool add(const ByteBuffer &archive, Diagnostic &error) {
				return mount("Fixture", TelltaleFixtures::open(archive, error), error);
			}
		};
		Diagnostic error;
		DialogGraph graph;
		DialogPlan plan;
		ByteBuffer archive, table;
		Store store;
		const ByteBuffer bytes = Fixture(kShortHeader).bytes;
		TelltaleFixtures::word(table, 0);
		TelltaleFixtures::word(table, 1);
		TelltaleFixtures::record(table, "Sample.dlg", 0, bytes.size());
		for (uint32 n : {7u, 0u, 2u, 1u, 0u, bytes.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
			TelltaleFixtures::word(archive, n);
		archive.push_back(table);
		archive.push_back(bytes);
		TS_ASSERT(store.add(archive, error));
		TS_ASSERT(graph.load(store, "sample.dlg", error));
		TS_ASSERT(graph.plan("Leaf", plan, error));
		TS_ASSERT_EQUALS(plan.actions.size(), 2U);
		TS_ASSERT(!graph.load(store, "absent.dlg", error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT(graph.exists("Stone"));
	}

	void test_rejects_inconsistent_graph_indices_lengths_types_and_names_atomically() {
		Fixture f;
		Diagnostic error;
		DialogGraph graph;
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		for (uint32 offset : {0u, 4u, 8u, 16u, 272u, 304u, 308u, 312u, f.itemId, f.itemId + 4,
		                      f.lineTable, f.childCount, f.mirror, f.noteId, f.lineId, f.lineId + 4,
		                      f.exchangeId, f.propertySize, f.action + 20, f.script, f.ruleName}) {
			ByteBuffer bytes = f.bytes;
			WRITE_LE_UINT32(bytes.data() + offset, 0xffffffffU);
			TS_ASSERT(!graph.parse(bytes, "sample.dlg", error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT_EQUALS(error.resource, "sample.dlg");
			TS_ASSERT(graph.exists("Leaf"));
		}
		for (uint32 offset : {f.choreName + 4, f.script + 4, f.ruleName + 4, f.mirror + 8}) {
			ByteBuffer bytes = f.bytes;
			bytes[offset] = 0;
			TS_ASSERT(!graph.parse(bytes, "sample.dlg", error));
		}
		for (const char *filename : {"../sample.dlg", "sample", ".dlg", "other.dlg", "sa\\mple.dlg", "s\xa9mple.dlg"})
			TS_ASSERT(!graph.parse(f.bytes, filename, error));
		TS_ASSERT(!graph.exists(Common::String("Leaf\0suffix", 11)));
		TS_ASSERT(!graph.exists("L\xe9" "af"));
		TS_ASSERT(graph.exists("Leaf"));
	}

	void test_matches_mixed_property_groups_by_key_and_rejects_wrong_action_types() {
		DialogGraph graph;
		DialogPlan plan;
		Diagnostic error;
		TS_ASSERT(graph.parse(Fixture(kExtraTypes).bytes, "sample.dlg", error));
		TS_ASSERT(graph.plan("Leaf", plan, error));
		TS_ASSERT_EQUALS(plan.actions.size(), 6U);
		if (plan.actions.size() == 6) {
			TS_ASSERT_EQUALS(plan.actions[2].value.type, Telltale::PropertyValue::kInt);
			TS_ASSERT_EQUALS(plan.actions[2].value.integer, 3);
			TS_ASSERT_EQUALS(plan.actions[3].value.type, Telltale::PropertyValue::kString);
			TS_ASSERT_EQUALS(plan.actions[3].value.string, "Oak");
			TS_ASSERT_EQUALS(plan.actions[4].value.type, Telltale::PropertyValue::kWalkBoxesHandle);
			TS_ASSERT_EQUALS(plan.actions[4].value.string, "bank.wbox");
			TS_ASSERT_EQUALS(plan.actions[5].value.type, Telltale::PropertyValue::kTextureHandle);
			TS_ASSERT_EQUALS(plan.actions[5].value.string, "water.d3dtx");
		}
		for (uint64 key : {0x9c3c5c9dcb9e790eULL, 0xaab30d105f8b30beULL, 0x11a1b37ee961fe9eULL,
		                   0x2bf0c60f5ea97cb3ULL, 0xcd44104758afdc7fULL, 0xa4bf13ac9a8d1f4eULL})
			TS_ASSERT(!graph.parse(Fixture(kExtraTypes, key).bytes, "sample.dlg", error));
	}

	void test_rejects_swapped_handle_keys_without_replacing_the_loaded_graph() {
		DialogGraph graph;
		DialogPlan plan;
		Diagnostic error;
		TS_ASSERT(graph.parse(Fixture().bytes, "sample.dlg", error));
		TS_ASSERT(!graph.parse(Fixture(kSwappedHandles).bytes, "sample.dlg", error));
		TS_ASSERT_EQUALS(error.code, "dialog_item");
		TS_ASSERT(graph.plan("Leaf", plan, error));
		TS_ASSERT_EQUALS(plan.actions.size(), 2U);
	}

	void test_rejects_duplicate_or_orphaned_references_and_preserves_repeated_language_ids() {
		Fixture f;
		DialogGraph graph;
		Diagnostic error;
		DialogPlan plan;
		const uint32 firstLanguage = f.lineTable + 12 + 29;
		WRITE_LE_UINT32(f.bytes.data() + firstLanguage, 373);
		TS_ASSERT(graph.parse(f.bytes, "sample.dlg", error));
		TS_ASSERT(graph.plan("Leaf", plan, error));
		TS_ASSERT_EQUALS(plan.languageIds.size(), 2U);
		if (plan.languageIds.size() == 2)
			TS_ASSERT_EQUALS(plan.languageIds[0], plan.languageIds[1]);

		const uint32 changes[][2] = {
			{312, 7}, {f.itemId + 4, 8}, {f.itemId + 4, 6}, {f.exchangeId, 9},
			{f.lineId, 11}, {f.lineId, 8}, {f.lineTable, 11}, {f.lineTable + 16, 210},
			{firstLanguage, 0}, {firstLanguage, 0xffffffff}, {f.noteId, 2},
			{f.propertySize, 28}, {f.propertySize, 30}, {f.mirror, 16}
		};
		for (const auto &change : changes) {
			ByteBuffer bytes = f.bytes;
			WRITE_LE_UINT32(bytes.data() + change[0], change[1]);
			TS_ASSERT(!graph.parse(bytes, "sample.dlg", error));
		}
	}

	void test_rejects_every_truncation_and_trailing_data() {
		Fixture f;
		Diagnostic error;
		DialogGraph graph;
		for (uint32 i = 0; i < f.bytes.size(); ++i) {
			TS_ASSERT(!graph.parse(ByteBuffer(f.bytes.data(), i), "sample.dlg", error));
			if (error.code.empty()) {
				TS_FAIL("Missing truncation diagnostic");
				break;
			}
		}
		f.bytes.push_back(0);
		TS_ASSERT(!graph.parse(f.bytes, "sample.dlg", error));
		TS_ASSERT(!error.code.empty());
	}

	void test_rejects_invalid_chore_references_and_oversized_members() {
		Fixture f;
		Diagnostic error;
		DialogGraph graph;
		for (char c : {'?', '*', ' ', '|', '/', '\\', '.', '\x80'}) {
			f.bytes[f.choreName + 4] = c;
			TS_ASSERT(!graph.parse(f.bytes, "sample.dlg", error));
			TS_ASSERT_EQUALS(error.code, "dialog_exchange");
		}
		f.bytes.resize(512 * 1024 + 1);
		TS_ASSERT(!graph.parse(f.bytes, "sample.dlg", error));
		TS_ASSERT_EQUALS(error.code, "dialog_size");
	}
};
