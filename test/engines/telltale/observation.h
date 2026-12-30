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
#include "telltale/observation.h"
#include "telltale/script_scheduler.h"

class TelltaleObservationTestSuite : public CxxTest::TestSuite {
	static const char *fixture() {
		return "function Game_GetScene() return 8 end "
		       "function Game_GetPlayer() return 'Jo' end "
		       "function AgentGetName(n) return n end "
		       "function AgentGetProperties(n) return {['Items - Jo']={'leaf', 'stone'}} end "
		       "function ContainerGetNumElements(t) return table.getn(t) end "
		       "function ContainerGetElement(t,i) return t[i+1] end "
		       "function Game_GetMode() return 'Inspect' end "
		       "function Game_GetLastScript() return 'Hills' end "
		       "function SceneGetSceneAgent(s) return 'valley.scene' end "
		       "function SceneGetCamera(s) return 'tree' end "
		       "function Inventory_IsOpen() return true end "
		       "function Inventory_IsEnabled() return false end "
		       "function LogicGet(k) if k=='nAct' then return 3 end return k=='bEnteredDock' end "
		       "function ResourceGetName(s) return s end "
		       "function Game_GetSceneDialog() return 'conversation.dlg' end "
		       "function AgentGetProperty(a,k) return k=='Sound - Last Music' and 'pace' or 'birds' end";
	}

public:
	void testReadFromRunningEnvironmentWithoutChangingSequence() {
		using namespace Telltale;
		ScriptScheduler scheduler;
		Diagnostic error;
		GameObservation out;
		TS_ASSERT(!scheduler.observe(out, error));
		TS_ASSERT(scheduler.initialize(error));
		uint32 before = 0, after = 0;
		TS_ASSERT(scheduler.startAuthored(fixture(), "observer-test", 10000, before).status == ScriptStatus::Complete);
		TS_ASSERT(scheduler.observe(out, error));
		TS_ASSERT_EQUALS(out.mode, "Inspect");
		TS_ASSERT_EQUALS(out.script, "Hills");
		TS_ASSERT_EQUALS(out.scene, "valley");
		TS_ASSERT_EQUALS(out.camera, "tree");
		TS_ASSERT_EQUALS(out.inventory.size(), 2u);
		if (out.inventory.size() == 2) {
			TS_ASSERT_EQUALS(out.inventory[0], "leaf");
			TS_ASSERT_EQUALS(out.inventory[1], "stone");
		}
		TS_ASSERT_EQUALS(out.act, 3);
		TS_ASSERT(!out.enteredPrologue && !out.enteredBeach && out.enteredDock);
		TS_ASSERT(out.inventoryOpen && !out.inventoryEnabled);
		TS_ASSERT_EQUALS(out.sceneDialog, "conversation.dlg");
		TS_ASSERT_EQUALS(out.music, "pace");
		TS_ASSERT_EQUALS(out.ambient, "birds");
		TS_ASSERT(scheduler.startAuthored("function Inventory_IsOpen() return 1 end", "bad-flag", 500, after).status == ScriptStatus::Complete);
		TS_ASSERT_EQUALS(after, before + 1);
		TS_ASSERT(!scheduler.observe(out, error));
		TS_ASSERT_EQUALS(out.scene, "valley");
		TS_ASSERT(scheduler.startAuthored("function Game_GetMode() while true do end end", "hang", 500, after).status == ScriptStatus::Complete);
		TS_ASSERT(!scheduler.observe(out, error));
		TS_ASSERT(!error.code.empty());
		TS_ASSERT(scheduler.startAuthored("marker = 1", "live", 100, after).status == ScriptStatus::Complete);
	}
};
