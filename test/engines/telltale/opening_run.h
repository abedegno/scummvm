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
#include "telltale/opening_run.h"

class TelltaleOpeningRunTestSuite : public CxxTest::TestSuite {
	static bool read(Telltale::OpeningRoute &route, const char *commands) {
		Common::MemoryReadStream input((const byte *)commands, strlen(commands));
		return route.read(input);
	}

public:
	void testTimedRouteContainsOnlyPhysicalInputAndObservations() {
		Telltale::OpeningRoute route;
		TS_ASSERT(read(route, "1 down a\n3 up a\n5 move 42 10\n6 press 42 10\n8 release 42 10\n9 inspect first\n"));
		TS_ASSERT_EQUALS(route.steps().size(), 6u);
		if (route.steps().size() != 6)
			return;
		const auto &steps = route.steps();
		TS_ASSERT_EQUALS(steps[0].event.type, Common::EVENT_KEYDOWN);
		TS_ASSERT_EQUALS(steps[1].event.kbd.keycode, Common::KEYCODE_a);
		TS_ASSERT_EQUALS(steps[2].event.type, Common::EVENT_MOUSEMOVE);
		TS_ASSERT_EQUALS(steps[3].event.type, Common::EVENT_LBUTTONDOWN);
		TS_ASSERT_EQUALS(steps[4].event.mouse.y, 10);
		TS_ASSERT_EQUALS(steps[5].frame, 9u);
		TS_ASSERT_EQUALS(steps[5].snapshot, "first");
	}

	void testRightButtonUsesThePhysicalMenuEvents() {
		Telltale::OpeningRoute route;
		TS_ASSERT(read(route, "3 right-press 462 285\n4 right-release 462 285\n5 inspect confirm"));
		if (route.steps().size() == 3) {
			TS_ASSERT_EQUALS(route.steps()[0].event.type, Common::EVENT_RBUTTONDOWN);
			TS_ASSERT_EQUALS(route.steps()[1].event.type, Common::EVENT_RBUTTONUP);
			TS_ASSERT_EQUALS(route.steps()[1].event.mouse.x, 462);
		}
	}

	void testRecordedEscapeUsesTheNormalMenuBinding() {
		Telltale::OpeningRoute route;
		TS_ASSERT(read(route, "3 down escape\n4 up escape\n180 inspect pause"));
		if (route.steps().size() == 3) {
			TS_ASSERT_EQUALS(route.steps()[0].event.kbd.keycode, Common::KEYCODE_ESCAPE);
			TS_ASSERT_EQUALS(route.steps()[1].event.type, Common::EVENT_KEYUP);
		}
	}

	void testLongRouteFitsAnHourOfInputAtSixtyHertz() {
		Telltale::OpeningRoute route;
		TS_ASSERT(read(route, "1 down w\n3 up w\n216000 inspect arrived"));
		TS_ASSERT(!read(route, "216001 inspect late"));
	}

	void testUIObservationNamesVisibleScenesWithoutInventingPlayerState() {
		Common::Array<Common::String> scenes;
		scenes.push_back("ui_main");
		scenes.push_back("ui_overlay");
		scenes.push_back("ui_subtitle");
		scenes.push_back("ui_credits");
		scenes.push_back("ui_creditsText");
		Common::JSONValue observed = Telltale::OpeningRun::makeUIObservation(scenes, true);
		TS_ASSERT_EQUALS(observed.child("mode")->asString(), "ui");
		TS_ASSERT_EQUALS(observed.child("ui_label")->asString(), "credits");
		TS_ASSERT(observed.child("cursor_visible")->asBool());
		TS_ASSERT_EQUALS(observed.child("ui_scenes")->asArray().size(), 5u);
		TS_ASSERT_EQUALS(observed.child("ui_scenes")->asArray()[3]->asString(), "ui_credits");
		TS_ASSERT(!observed.hasChild("act"));
		TS_ASSERT(!observed.hasChild("position"));

		scenes.clear();
		scenes.push_back("ui_main");
		scenes.push_back("ui_overlay");
		scenes.push_back("ui_subtitle");
		scenes.push_back("ui_menu");
		Common::JSONValue menu = Telltale::OpeningRun::makeUIObservation(scenes, false);
		TS_ASSERT_EQUALS(menu.child("ui_label")->asString(), "menu");
		TS_ASSERT_EQUALS(menu.child("ui_scenes")->asArray().size(), 4u);
		TS_ASSERT(!menu.child("cursor_visible")->asBool());
	}

	void testPausedWorldRemainsAGameplayObservation() {
		Common::Array<Telltale::ScriptScheduler::SceneRegistration> scenes;
		Telltale::ScriptScheduler::SceneRegistration world;
		world.active = true;
		world.hidden = true;
		world.world = true;
		scenes.push_back(world);
		TS_ASSERT(Telltale::OpeningRun::hasActiveWorld(scenes));

		scenes.clear();
		world.active = false;
		scenes.push_back(world);
		TS_ASSERT(!Telltale::OpeningRun::hasActiveWorld(scenes));
	}

	void testVisibleUiMapIsReportedEvenWhenItsSceneIsAWorld() {
		Common::Array<Telltale::ScriptScheduler::SceneRegistration> scenes;
		Telltale::ScriptScheduler::SceneRegistration map;
		map.name = "ui_map";
		map.active = true;
		map.world = true;
		scenes.push_back(map);
		Telltale::ScriptScheduler::SceneRegistration menu;
		menu.name = "ui_menu";
		menu.active = true;
		scenes.push_back(menu);
		Telltale::ScriptScheduler::SceneRegistration hidden;
		hidden.name = "ui_dialog";
		hidden.active = true;
		hidden.hidden = true;
		scenes.push_back(hidden);
		Telltale::ScriptScheduler::SceneRegistration inactive;
		inactive.name = "ui_subtitle";
		scenes.push_back(inactive);

		const auto visible = Telltale::OpeningRun::visibleUIScenes(scenes);
		TS_ASSERT_EQUALS(visible.size(), 2u);
		if (visible.size() == 2) {
			TS_ASSERT_EQUALS(visible[0], "ui_map");
			TS_ASSERT_EQUALS(visible[1], "ui_menu");
		}
	}

	void testInvalidRouteKeepsPreviousCommands() {
		Telltale::OpeningRoute route;
		TS_ASSERT(read(route, "1 down tab\n2 up tab\n3 inspect inventory"));
		for (const char *text : {"", "1 inspect", "1 down f1\n2 inspect x", "1 press 1 0 object\n2 inspect x",
		                         "1 move 1024 10\n2 inspect x", "1 move 15 768\n2 inspect x",
		                         "1 move -1 33\n2 inspect x", "1 up a", "1 inspect x\n1 inspect y",
		                         "2 down d\n1 inspect y", "9999999999999999 inspect x", "abc inspect x"}) {
			TS_ASSERT(!read(route, text));
			TS_ASSERT_EQUALS(route.steps().size(), 3u);
		}
	}
};
