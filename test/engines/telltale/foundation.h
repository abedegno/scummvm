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

#if defined(POSIX)
#include <cstdio>
#include <cstdlib>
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
#include "common/file.h"
#include "common/formats/json.h"
#include "test/engines/telltale/fixtures.h"
#include "test/system/null_osystem.h"
#include "telltale/foundation.h"
#include "telltale/resources.h"
#include "telltale/script_scheduler.h"

class TelltaleFoundationTestSuite : public CxxTest::TestSuite {
	class Store : public Telltale::ResourceStore {
	public:
		using ResourceStore::mount;
	};
	Store _store;
	Common::String _directory;
	Telltale::ByteBuffer _fixture;

	Common::Path path(const char *name) const { return Common::Path(_directory).join(name); }

	void mount(const char *name, const Telltale::ByteBuffer &bytes = Telltale::ByteBuffer()) {
		Telltale::Diagnostic error;
		_fixture = TelltaleFixtures::fixture(name);
		if (!bytes.empty()) {
			_fixture = TelltaleFixtures::fixture(name, "Empty", 0, bytes.size());
			_fixture.resize(_fixture.size() - 3);
			_fixture.push_back(bytes);
			WRITE_LE_UINT32(_fixture.data() + 20, bytes.size());
		}
		TS_ASSERT(_store.mount("Fixture", TelltaleFixtures::open(_fixture, error), error));
	}

	void mountCoordinatorScene(const char *opened = nullptr, const char *registered = nullptr) {
		using namespace TelltaleFixtures;
		auto sceneBytes = [](const char *name) {
			Telltale::ByteBuffer scene((const byte *)"ERTM", 4);
			word(scene, 6);
			for (int i = 0; i < 72; ++i) scene.push_back(i + 1);
			scene.push_back('1');
			word(scene, strlen(name));
			scene.push_back(Telltale::ByteBuffer((const byte *)name, strlen(name)));
			word(scene, 0);
			for (int i = 0; i < 17; ++i) scene.push_back(0x80 + i);
			word(scene, 8);
			word(scene, 0);
			return scene;
		};
		const auto scene = sceneBytes("first.scene");
		const auto next = opened ? sceneBytes(opened) : Telltale::ByteBuffer();
		const auto extra = registered ? sceneBytes(registered) : Telltale::ByteBuffer();
		Telltale::ByteBuffer table;
		word(table, 0);
		word(table, registered ? 3 : opened ? 2 : 1);
		record(table, "first.scene", 0, scene.size());
		if (opened) record(table, opened, scene.size(), next.size());
		if (registered) record(table, registered, scene.size() + next.size(), extra.size());
		_fixture.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(scene.size() + next.size() + extra.size()), 0u, 0u, 1u, 1u, 1u, uint32(table.size())})
			word(_fixture, value);
		_fixture.push_back(table);
		_fixture.push_back(scene);
		if (opened) _fixture.push_back(next);
		if (registered) _fixture.push_back(extra);
		Telltale::Diagnostic error;
		TS_ASSERT(_store.mount("Fixture", TelltaleFixtures::open(_fixture, error), error));
	}

	Common::ScopedPtr<Common::JSONValue> loadReport() const {
		Common::File input;
		if (!input.open(Common::FSNode(path("report.json"))))
			return nullptr;
		Common::String value;
		for (int64 i = 0; i < input.size(); ++i)
			value += static_cast<char>(input.readByte());
		return Common::ScopedPtr<Common::JSONValue>(Common::JSON::parse(value.c_str()));
	}

	void assertMenuProbeSkipped(const char *legalSteps, const char *code) {
		mountCoordinatorScene("ui_legal.scene", "ui_menu.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			Common::String("function Legal() Yield() Sleep(.05) ") + legalSteps + " end "
			"function Menu_Init() error('must not run') end SceneOpen('ui_legal','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runMenuCallbackAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (report) {
			auto *probe = report->child("phases")->asArray()[2]->child("menu_callback_probe");
			TS_ASSERT(probe);
			if (probe) {
				TS_ASSERT_EQUALS(probe->child("skip")->child("code")->asString(), code);
				TS_ASSERT(!probe->child("activation"));
				TS_ASSERT(!probe->child("callback"));
			}
		}
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
		TS_ASSERT_EQUALS(remove(path("report.json").toString(Common::Path::kNativeSeparator).c_str()), 0);
	}

public:
	void test_callback_registration_does_not_change_startup_dispatch() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 task = 0;
		const char *source =
			"SceneAdd('first','First') SceneAdd('second','Second') "
			"late=0 second=0 "
			"function First(...) assert(arg.n==0) for i=1,200 do SceneAdd('late'..i,'Late') end end "
			"function Second(...) assert(arg.n==0) second=second+1 end "
			"function Late() late=late+1 end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, task).status == Telltale::ScriptStatus::Complete);
		for (const auto &scene : scheduler.scenes())
			TS_ASSERT(scheduler.activateScene(scene.name, error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		TS_ASSERT_EQUALS(callbacks.size(), 2U);
		if (callbacks.size() == 2) {
			TS_ASSERT_EQUALS(callbacks[0]->child("scene")->asString(), "first");
			TS_ASSERT_EQUALS(callbacks[0]->child("name")->asString(), "First");
			TS_ASSERT_EQUALS(callbacks[1]->child("scene")->asString(), "second");
			TS_ASSERT_EQUALS(callbacks[1]->child("name")->asString(), "Second");
			TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Complete");
			TS_ASSERT_EQUALS(callbacks[1]->child("result")->child("status")->asString(), "Complete");
		}
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 202U);
		float second = 0, late = 0;
		TS_ASSERT(scheduler.readNumber("second", second));
		TS_ASSERT(scheduler.readNumber("late", late));
		TS_ASSERT_EQUALS(second, 1);
		TS_ASSERT_EQUALS(late, 0);
		Telltale::ScriptResult tick{Telltale::ScriptStatus::RuntimeError, {}};
		TS_ASSERT(!Telltale::Internal::dispatchOneStartupTick(scheduler, callbackTask, tick));
		TS_ASSERT(tick.status == Telltale::ScriptStatus::RuntimeError);
	}

	void test_one_startup_tick_resumes_yielded_callback_once() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 rootTask = 0;
		const char *source =
			"SceneAdd('first','First') calls=0 "
			"function First() calls=calls+1 Yield() calls=calls+1 end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, rootTask).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(scheduler.activateScene("first", error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		TS_ASSERT_EQUALS(callbacks.size(), 1U);
		TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT(scheduler.isRunning(callbackTask));
		Telltale::ScriptResult tick{Telltale::ScriptStatus::RuntimeError, {}};
		TS_ASSERT(Telltale::Internal::dispatchOneStartupTick(scheduler, callbackTask, tick));
		TS_ASSERT(tick.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(!scheduler.isRunning(callbackTask));
		float calls = 0;
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 2);
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 1U);
		TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT(!Telltale::Internal::dispatchOneStartupTick(scheduler, callbackTask, tick));
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 2);
	}

	void test_one_startup_tick_reports_resumed_error() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 rootTask = 0;
		const char *source = "SceneAdd('first','First') function First() Yield() error('post-yield boom') end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, rootTask).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(scheduler.activateScene("first", error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		TS_ASSERT_EQUALS(callbacks.size(), 1U);
		TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Yielded");
		Telltale::ScriptResult tick{Telltale::ScriptStatus::Complete, {}};
		TS_ASSERT(Telltale::Internal::dispatchOneStartupTick(scheduler, callbackTask, tick));
		TS_ASSERT(tick.status == Telltale::ScriptStatus::RuntimeError);
		TS_ASSERT(tick.error.detail.contains("post-yield boom"));
		TS_ASSERT(!scheduler.isRunning(callbackTask));
	}

	void test_deferred_startup_completes_on_second_tick() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 rootTask = 0;
		const char *source = "SceneAdd('first','First') calls=0 function First() Yield() Sleep(.01) calls=calls+1 end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, rootTask).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(scheduler.activateScene("first", error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Yielded");
		Common::JSONArray ticks;
		Telltale::ScriptResult first{Telltale::ScriptStatus::RuntimeError, {}};
		TS_ASSERT_EQUALS(Telltale::Internal::dispatchStartupTicks(scheduler, callbackTask, 60, ticks, first), 2U);
		TS_ASSERT(first.status == Telltale::ScriptStatus::Yielded);
		TS_ASSERT_EQUALS(ticks.size(), 2U);
		TS_ASSERT_EQUALS(ticks[0]->child("tick")->asIntegerNumber(), 1);
		TS_ASSERT_EQUALS(ticks[1]->child("tick")->asIntegerNumber(), 2);
		TS_ASSERT_EQUALS(ticks[0]->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT_EQUALS(ticks[1]->child("result")->child("status")->asString(), "Complete");
		TS_ASSERT(ticks[0]->child("callback_running_after")->asBool());
		TS_ASSERT(!ticks[1]->child("callback_running_after")->asBool());
		TS_ASSERT(ticks[0]->child("game_time_seconds")->asNumber() < ticks[1]->child("game_time_seconds")->asNumber());
		float calls = 0;
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 1);
		TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Yielded");
	}

	void test_deferred_startup_stops_on_second_tick_error() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 rootTask = 0;
		const char *source = "SceneAdd('first','First') function First() Yield() Sleep(.01) error('tick two boom') end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, rootTask).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(scheduler.activateScene("first", error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		Common::JSONArray ticks;
		Telltale::ScriptResult first{Telltale::ScriptStatus::Complete, {}};
		TS_ASSERT_EQUALS(Telltale::Internal::dispatchStartupTicks(scheduler, callbackTask, 60, ticks, first), 2U);
		TS_ASSERT(first.status == Telltale::ScriptStatus::Yielded);
		TS_ASSERT_EQUALS(ticks.size(), 2U);
		TS_ASSERT_EQUALS(ticks[1]->child("result")->child("status")->asString(), "RuntimeError");
		TS_ASSERT(ticks[1]->child("result")->child("detail")->asString().contains("tick two boom"));
		TS_ASSERT(!scheduler.isRunning(callbackTask));
	}

	void test_deferred_startup_stops_at_cap() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 rootTask = 0;
		const char *source = "SceneAdd('first','First') calls=0 function First() while true do calls=calls+1 Yield() end end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, rootTask).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(scheduler.activateScene("first", error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		Common::JSONArray ticks;
		Telltale::ScriptResult first{Telltale::ScriptStatus::Complete, {}};
		TS_ASSERT_EQUALS(Telltale::Internal::dispatchStartupTicks(scheduler, callbackTask, 60, ticks, first), 60U);
		TS_ASSERT_EQUALS(ticks.size(), 60U);
		TS_ASSERT_EQUALS(ticks[59]->child("tick")->asIntegerNumber(), 60);
		TS_ASSERT_EQUALS(ticks[59]->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT(scheduler.isRunning(callbackTask));
		float calls = 0;
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 61);
	}

	void test_deferred_startup_skips_completed_callback() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 rootTask = 0;
		const char *source = "SceneAdd('first','First') calls=0 function First() calls=calls+1 end";
		TS_ASSERT(scheduler.startAuthored(source, "startup", 10000, rootTask).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(scheduler.activateScene("first", error));
		Common::JSONArray callbacks;
		uint32 callbackTask = 0;
		Telltale::Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
		Common::JSONArray ticks;
		Telltale::ScriptResult first{Telltale::ScriptStatus::RuntimeError, {}};
		TS_ASSERT_EQUALS(Telltale::Internal::dispatchStartupTicks(scheduler, callbackTask, 60, ticks, first), 0U);
		TS_ASSERT(ticks.empty());
		TS_ASSERT(first.status == Telltale::ScriptStatus::RuntimeError);
		float calls = 0;
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 1);
	}

	void test_boot_phase_dispatches_callbacks_after_entry() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 task = 0;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('first','First') order=0 function First() assert(order==1) order=2 end",
			"system", 1000, task).status == Telltale::ScriptStatus::Complete);
		auto entry = scheduler.startAuthored("assert(order==0) order=1", "entry", 1000, task);
		Common::JSONArray activations, callbacks;
		uint32 callbackTask = 0;
		TS_ASSERT(Telltale::Internal::dispatchEntryCallbacks(scheduler, entry, activations, callbacks, callbackTask));
		TS_ASSERT_EQUALS(activations.size(), 1U);
		TS_ASSERT_EQUALS(callbacks.size(), 1U);
		if (callbacks.size() == 1)
			TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Complete");
		float order = 0;
		TS_ASSERT(scheduler.readNumber("order", order));
		TS_ASSERT_EQUALS(order, 2);
	}

	void test_boot_phase_skips_callbacks_after_entry_error() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 task = 0;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('first','First') called=0 function First() called=called+1 end",
			"system", 1000, task).status == Telltale::ScriptStatus::Complete);
		auto entry = scheduler.startAuthored("error('entry boom')", "entry", 1000, task);
		Common::JSONArray activations, callbacks;
		uint32 callbackTask = 0;
		TS_ASSERT(!Telltale::Internal::dispatchEntryCallbacks(scheduler, entry, activations, callbacks, callbackTask));
		TS_ASSERT(activations.empty());
		TS_ASSERT(callbacks.empty());
		float called = -1;
		TS_ASSERT(scheduler.readNumber("called", called));
		TS_ASSERT_EQUALS(called, 0);
	}

	void test_boot_phase_can_transition_with_yielded_callback() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 task = 0;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('first','First') called=0 function First() called=called+1 Yield() called=called+1 end",
			"system", 1000, task).status == Telltale::ScriptStatus::Complete);
		auto entry = scheduler.startAuthored("entryDone=true", "entry", 1000, task);
		Common::JSONArray activations, callbacks;
		uint32 callbackTask = 0;
		TS_ASSERT(Telltale::Internal::dispatchEntryCallbacks(scheduler, entry, activations, callbacks, callbackTask));
		TS_ASSERT_EQUALS(callbacks.size(), 1U);
		if (callbacks.size() == 1)
			TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT(scheduler.isRunning(callbackTask));
		float called = 0;
		TS_ASSERT(scheduler.readNumber("called", called));
		TS_ASSERT_EQUALS(called, 1);
		scheduler.reset();
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.startAuthored("assert(called==nil and entryDone==nil)", "next system", 1000, task).status == Telltale::ScriptStatus::Complete);
	}

	void test_boot_phase_stops_after_callback_error() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 task = 0;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('first','First') called=0 function First() called=called+1 error('callback boom') end",
			"system", 1000, task).status == Telltale::ScriptStatus::Complete);
		auto entry = scheduler.startAuthored("entryDone=true", "entry", 1000, task);
		Common::JSONArray activations, callbacks;
		uint32 callbackTask = 0;
		TS_ASSERT(!Telltale::Internal::dispatchEntryCallbacks(scheduler, entry, activations, callbacks, callbackTask));
		TS_ASSERT_EQUALS(activations.size(), 1U);
		TS_ASSERT_EQUALS(callbacks.size(), 1U);
		if (callbacks.size() == 1)
			TS_ASSERT_EQUALS(callbacks[0]->child("result")->child("status")->asString(), "RuntimeError");
		float called = 0;
		TS_ASSERT(scheduler.readNumber("called", called));
		TS_ASSERT_EQUALS(called, 1);
	}

	void test_boot_phase_copies_loadscript_request_before_reset() {
		mount("Alpha");
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &_store));
		uint32 task = 0;
		TS_ASSERT(scheduler.startAuthored("assert(Legal==nil) LoadScript('Legal.lua') assert(Legal==nil)",
			"_boot", 1000, task).status == Telltale::ScriptStatus::Complete);
		TS_ASSERT_EQUALS(scheduler.scriptRequests().size(), 1U);
		const Common::String queued = scheduler.scriptRequests()[0];
		scheduler.reset();
		TS_ASSERT(scheduler.initialize(error, &_store));
		TS_ASSERT_EQUALS(queued, "Legal.lua");
		TS_ASSERT(scheduler.scriptRequests().empty());
		TS_ASSERT(scheduler.startAuthored("assert(Legal==nil) Legal=function() end", queued,
			1000, task).status == Telltale::ScriptStatus::Complete);
	}

	void test_queued_boot_coordinator_stops_after_entry_error_and_closes_archive() {
		mountCoordinatorScene();
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() end",
			"error('project failed')",
			"LoadScript('Legal.lua')",
			"error('Legal should not run')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report)
			return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 1U);
		if (phases.size() == 1) {
			TS_ASSERT_EQUALS(phases[0]->child("name")->asString(), "_project");
			TS_ASSERT_EQUALS(phases[0]->child("entry")->child("status")->asString(), "RuntimeError");
			TS_ASSERT(phases[0]->child("callbacks")->asArray().empty());
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_coordinator_stops_after_callback_error() {
		mountCoordinatorScene();
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() error('callback failed') end",
			"projectDone=true",
			"LoadScript('Legal.lua')",
			"error('Legal should not run')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report)
			return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 1U);
		if (phases.size() == 1) {
			TS_ASSERT_EQUALS(phases[0]->child("entry")->child("status")->asString(), "Complete");
			TS_ASSERT(!phases[0]->child("callbacks_succeeded")->asBool());
			TS_ASSERT_EQUALS(phases[0]->child("callbacks")->asArray()[0]->child("result")->child("status")->asString(), "RuntimeError");
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_coordinator_transfers_request_and_resets_environment() {
		mountCoordinatorScene();
		const Common::String authored[4] = {
			"assert(marker==nil) SceneAdd('first','First') function First() Yield() end",
			"marker='project'",
			"assert(marker==nil) LoadScript('Legal.lua')",
			"assert(marker==nil) error('legal boundary')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report)
			return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT_EQUALS(phases[0]->child("name")->asString(), "_project");
			TS_ASSERT(phases[0]->child("callback_running_at_stop")->asBool());
			TS_ASSERT_EQUALS(phases[1]->child("name")->asString(), "_boot");
			TS_ASSERT_EQUALS(phases[1]->child("queued_requests")->asArray()[0]->asString(), "Legal.lua");
			TS_ASSERT_EQUALS(phases[2]->child("name")->asString(), "Legal.lua");
			TS_ASSERT_EQUALS(phases[2]->child("entry")->child("status")->asString(), "RuntimeError");
		}
		TS_ASSERT_EQUALS(report->child("queued_entry")->asString(), "Legal.lua");
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_realizes_open_scene_then_starts_legal_after_yielded_startup() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() firstStarted=(firstStarted or 0)+1 Yield() end",
			"projectDone=true",
			"LoadScript('Legal.lua')",
			"function Legal() assert(firstStarted==1 and SceneFind('opened')~=nil) Yield() end "
			"SceneOpen('opened','Legal') assert(firstStarted==nil)"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			const auto &legal = phases[2];
			TS_ASSERT_EQUALS(legal->child("entry")->child("status")->asString(), "Complete");
			TS_ASSERT(legal->child("scene_open_requests"));
			TS_ASSERT(legal->child("scene_open_results"));
			TS_ASSERT(legal->child("opened_callbacks"));
			if (!legal->child("scene_open_requests") || !legal->child("scene_open_results") || !legal->child("opened_callbacks")) return;
			TS_ASSERT_EQUALS(legal->child("scene_open_requests")->asArray().size(), 1U);
			TS_ASSERT_EQUALS(legal->child("scene_open_results")->asArray().size(), 1U);
			TS_ASSERT(legal->child("scene_open_results")->asArray()[0]->child("succeeded")->asBool());
			TS_ASSERT_EQUALS(legal->child("callbacks")->asArray()[0]->child("result")->child("status")->asString(), "Yielded");
			TS_ASSERT(legal->child("callback_running_at_stop")->asBool());
			TS_ASSERT_EQUALS(legal->child("opened_callbacks")->asArray()[0]->child("result")->child("status")->asString(), "Yielded");
			TS_ASSERT(legal->child("opened_callbacks")->asArray()[0]->child("running_at_stop")->asBool());
			TS_ASSERT(legal->child("callbacks_succeeded")->asBool());
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_stops_when_open_scene_resource_is_missing() {
		mountCoordinatorScene();
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() end", "projectDone=true",
			"LoadScript('Legal.lua')", "function Legal() error('must not run') end SceneOpen('absent','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			const auto &legal = phases[2];
			TS_ASSERT_EQUALS(legal->child("entry")->child("status")->asString(), "Complete");
			TS_ASSERT(legal->child("scene_open_results"));
			TS_ASSERT(legal->child("opened_callbacks"));
			if (!legal->child("scene_open_results") || !legal->child("opened_callbacks")) return;
			TS_ASSERT(!legal->child("scene_open_results")->asArray()[0]->child("succeeded")->asBool());
			TS_ASSERT(legal->child("callbacks")->asArray().empty());
			TS_ASSERT(legal->child("opened_callbacks")->asArray().empty());
			TS_ASSERT(!legal->child("callbacks_succeeded")->asBool());
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_stops_when_opened_callback_is_missing() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true",
			"LoadScript('Legal.lua')", "SceneOpen('opened','MissingCallback')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			const auto &legal = phases[2];
			TS_ASSERT_EQUALS(legal->child("scene_open_results")->asArray()[0]->child("succeeded")->asBool(), true);
			TS_ASSERT_EQUALS(legal->child("opened_callbacks")->asArray()[0]->child("result")->child("status")->asString(), "RuntimeError");
			TS_ASSERT(!legal->child("callbacks_succeeded")->asBool());
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_stops_after_opened_callback_error() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true",
			"LoadScript('Legal.lua')", "function Legal() error('legal callback failed') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			const auto &legal = phases[2];
			TS_ASSERT(legal->child("opened_callbacks"));
			if (!legal->child("opened_callbacks")) return;
			TS_ASSERT_EQUALS(legal->child("opened_callbacks")->asArray()[0]->child("result")->child("status")->asString(), "RuntimeError");
			TS_ASSERT(!legal->child("callbacks_succeeded")->asBool());
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_post_yield_ticks_both_callbacks_once_without_changing_queued_report() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() firstResumed=true end",
			"projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() assert(firstResumed) end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[0]->child("post_legal_tick"));
			TS_ASSERT(!phases[1]->child("post_legal_tick"));
			TS_ASSERT(!phases[2]->child("post_scene_remove"));
			auto *tick = phases[2]->child("post_legal_tick");
			TS_ASSERT(tick);
			if (tick) {
				TS_ASSERT_EQUALS(tick->child("result")->child("status")->asString(), "Complete");
				TS_ASSERT(!tick->child("subtitle_running_at_stop")->asBool());
				TS_ASSERT(!tick->child("legal_running_at_stop")->asBool());
				TS_ASSERT(!phases[2]->child("callbacks")->asArray()[0]->child("running_at_stop")->asBool());
				TS_ASSERT(!phases[2]->child("opened_callbacks")->asArray()[0]->child("running_at_stop")->asBool());
			}
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_post_yield_reports_failure_and_skips_early_failures() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() error('post legal') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			auto *tick = phases[2]->child("post_legal_tick");
			TS_ASSERT(tick);
			if (tick) TS_ASSERT_EQUALS(tick->child("result")->child("status")->asString(), "RuntimeError");
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_post_yield_dispatches_only_one_tick() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Yield() error('second tick') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			auto *tick = phases[2]->child("post_legal_tick");
			TS_ASSERT(tick);
			if (tick) {
				TS_ASSERT_EQUALS(tick->child("result")->child("status")->asString(), "Yielded");
				TS_ASSERT(tick->child("legal_running_at_stop")->asBool());
				TS_ASSERT_DELTA(tick->child("game_time_seconds")->asNumber(), double(1.0f / 60.0f), .0001);
			}
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_post_yield_skips_tick_on_early_entry_failure() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"error('entry failed')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT_EQUALS(phases[2]->child("entry")->child("status")->asString(), "RuntimeError");
			TS_ASSERT(!phases[2]->child("post_legal_tick"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_post_yield_skips_tick_on_scene_failure() {
		mountCoordinatorScene();
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() end SceneOpen('absent','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[2]->child("scene_open_results")->asArray()[0]->child("succeeded")->asBool());
			TS_ASSERT(!phases[2]->child("post_legal_tick"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_post_yield_skips_tick_on_initial_callback_failure() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() error('before yield') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT_EQUALS(phases[2]->child("opened_callbacks")->asArray()[0]->child("result")->child("status")->asString(), "RuntimeError");
			TS_ASSERT(!phases[2]->child("post_legal_tick"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_queued_boot_report_stays_without_post_legal_tick() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runQueuedBootAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		for (auto *phase : report->child("phases")->asArray())
			TS_ASSERT(!phase->child("post_legal_tick"));
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_chore_wait_uses_live_deadline_and_one_completion_tick() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) error('boundary') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalChoreWaitAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[0]->child("post_legal_tick"));
			TS_ASSERT(!phases[1]->child("post_legal_tick"));
			auto *first = phases[2]->child("post_legal_tick");
			auto *second = phases[2]->child("post_chore_wait_tick");
			TS_ASSERT(first && second);
			if (first && second) {
				TS_ASSERT_EQUALS(first->child("result")->child("status")->asString(), "Yielded");
				TS_ASSERT(first->child("legal_running_at_stop")->asBool());
				TS_ASSERT_DELTA(second->child("legal_deadline_seconds")->asNumber(), double(1.0f / 60.0f + .05f), .0001);
				TS_ASSERT_DELTA(second->child("game_time_seconds")->asNumber(), second->child("legal_deadline_seconds")->asNumber() + .001, .0001);
				TS_ASSERT_EQUALS(second->child("result")->child("status")->asString(), "RuntimeError");
				TS_ASSERT(!second->child("legal_running_at_stop")->asBool());
			}
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_chore_wait_skips_both_ticks_after_entry_failure() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')", "error('entry failed')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalChoreWaitAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[2]->child("post_legal_tick"));
			TS_ASSERT(!phases[2]->child("post_chore_wait_tick"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void test_legal_chore_wait_dispatches_no_third_tick() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) Sleep(.05) error('third tick') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalChoreWaitAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &legal = report->child("phases")->asArray()[2];
		TS_ASSERT_EQUALS(legal->child("post_legal_tick")->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT_EQUALS(legal->child("post_chore_wait_tick")->child("result")->child("status")->asString(), "Yielded");
		TS_ASSERT(legal->child("post_chore_wait_tick")->child("legal_running_at_stop")->asBool());
		TS_ASSERT(!legal->child("post_chore_wait_skip"));
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void test_legal_chore_wait_skips_both_ticks_after_scene_failure() {
		mountCoordinatorScene();
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) end SceneOpen('absent','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalChoreWaitAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[2]->child("scene_open_results")->asArray()[0]->child("succeeded")->asBool());
			TS_ASSERT(!phases[2]->child("post_legal_tick"));
			TS_ASSERT(!phases[2]->child("post_chore_wait_tick"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void test_legal_chore_wait_does_not_change_one_tick_shape() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalPostYieldAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		for (auto *phase : report->child("phases")->asArray()) {
			TS_ASSERT(!phase->child("post_chore_wait_tick"));
			if (phase->child("post_legal_tick")) {
				TS_ASSERT(!phase->child("post_legal_tick")->child("legal_deadline_seconds"));
				TS_ASSERT_EQUALS(phase->child("post_legal_tick")->asObject().size(), 4U);
			}
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void test_legal_chore_wait_reports_absent_future_deadline() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Yield() error('must not resume') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalChoreWaitAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &legal = report->child("phases")->asArray()[2];
		TS_ASSERT(legal->child("post_legal_tick"));
		TS_ASSERT(!legal->child("post_chore_wait_tick"));
		TS_ASSERT(legal->child("post_chore_wait_skip"));
		if (legal->child("post_chore_wait_skip"))
			TS_ASSERT_EQUALS(legal->child("post_chore_wait_skip")->child("code")->asString(), "scheduler.deadline_unavailable");
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void test_legal_after_remove_captures_deferred_state_before_apply() {
		mountCoordinatorScene("opened.scene", "menu.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) SceneRemove('opened') SceneAdd('menu') error('after remove') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalAfterRemoveAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[0]->child("post_scene_remove"));
			TS_ASSERT(!phases[1]->child("post_scene_remove"));
			auto *legal = phases[2];
			TS_ASSERT_EQUALS(legal->child("post_chore_wait_tick")->child("result")->child("status")->asString(), "RuntimeError");
			auto *remove = legal->child("post_scene_remove");
			TS_ASSERT(remove);
			if (remove) {
				TS_ASSERT_EQUALS(remove->child("pending_requests")->asArray().size(), 1U);
				TS_ASSERT_EQUALS(remove->child("pending_requests")->asArray()[0]->asString(), "opened");
				TS_ASSERT_EQUALS(remove->child("new_registrations")->asArray().size(), 1U);
				TS_ASSERT_EQUALS(remove->child("new_registrations")->asArray()[0]->child("name")->asString(), "menu");
				TS_ASSERT(remove->child("scenes_before_apply")->asArray()[1]->child("active")->asBool());
				TS_ASSERT(remove->child("apply_succeeded")->asBool());
				TS_ASSERT(!remove->child("scenes_after_apply")->asArray()[1]->child("active")->asBool());
				TS_ASSERT_EQUALS(remove->child("pending_requests_after_apply")->asArray().size(), 0U);
			}
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_after_remove_skips_apply_on_early_failure() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) SceneRemove('opened') end SceneOpen('absent','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalAfterRemoveAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT(!phases[2]->child("post_legal_tick"));
			TS_ASSERT(!phases[2]->child("post_scene_remove"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_legal_after_remove_skips_apply_after_callback_failure() {
		mountCoordinatorScene("opened.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() error('before tick') end SceneOpen('opened','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalAfterRemoveAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phases = report->child("phases")->asArray();
		TS_ASSERT_EQUALS(phases.size(), 3U);
		if (phases.size() == 3) {
			TS_ASSERT_EQUALS(phases[2]->child("opened_callbacks")->asArray()[0]->child("result")->child("status")->asString(), "RuntimeError");
			TS_ASSERT(!phases[2]->child("post_scene_remove"));
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void test_menu_probe_activates_registered_menu_and_runs_callback_once() {
		mountCoordinatorScene("ui_legal.scene", "ui_menu.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) SceneRemove('ui_legal') SceneAdd('ui_menu','Menu_Init') end "
			"function Menu_Init() SceneHide('ui_menu',invoked==true) assert(not invoked) "
			"invoked=true end SceneOpen('ui_legal','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runMenuCallbackAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		const auto &phase = report->child("phases")->asArray()[2];
		auto *probe = phase->child("menu_callback_probe");
		TS_ASSERT(probe);
		if (!probe) return;
		TS_ASSERT_EQUALS(probe->child("activation")->child("status")->asString(), "Complete");
		TS_ASSERT_EQUALS(probe->child("callback")->child("status")->asString(), "Complete");
		TS_ASSERT(!probe->child("callback_running_at_stop")->asBool());
		const auto &before = phase->child("post_scene_remove")->child("scenes_after_apply")->asArray();
		const auto &after = probe->child("scenes_after_callback")->asArray();
		TS_ASSERT_EQUALS(before.size(), 3U);
		TS_ASSERT_EQUALS(after.size(), 3U);
		if (before.size() == 3 && after.size() == 3) {
			TS_ASSERT_EQUALS(before[2]->child("name")->asString(), "ui_menu");
			TS_ASSERT(!before[2]->child("active")->asBool());
			TS_ASSERT(before[2]->child("hidden")->asBool());
			TS_ASSERT(!before[1]->child("active")->asBool());
			TS_ASSERT(after[2]->child("active")->asBool());
			TS_ASSERT(!after[2]->child("hidden")->asBool());
		}
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
		TS_ASSERT_EQUALS(_store.archiveCount(), 0U);
	}

	void test_menu_probe_refuses_incomplete_legal_or_missing_removal() {
		const char *const legalSteps[] = {
			"SceneRemove('ui_legal') SceneAdd('ui_menu','Menu_Init') error('Legal stopped')",
			"SceneRemove('ui_legal') SceneAdd('ui_menu','Menu_Init') Yield()",
			"SceneAdd('ui_menu','Menu_Init')"
		};
		const char *const codes[] = {"menu.legal_incomplete", "menu.legal_incomplete", "menu.legal_removal_missing"};
		for (uint i = 0; i < ARRAYSIZE(legalSteps); ++i)
			assertMenuProbeSkipped(legalSteps[i], codes[i]);
	}

	void test_menu_probe_refuses_missing_or_wrong_registration() {
		assertMenuProbeSkipped("SceneRemove('ui_legal')", "menu.registration");
		assertMenuProbeSkipped("SceneRemove('ui_legal') SceneAdd('ui_menu','Other')", "menu.registration");
	}

	void test_legal_after_remove_keeps_menu_inactive() {
		mountCoordinatorScene("ui_legal.scene", "ui_menu.scene");
		const Common::String authored[4] = {
			"SceneAdd('first','First') function First() Yield() end", "projectDone=true", "LoadScript('Legal.lua')",
			"function Legal() Yield() Sleep(.05) SceneRemove('ui_legal') SceneAdd('ui_menu','Menu_Init') end "
			"function Menu_Init() error('must not run') end SceneOpen('ui_legal','Legal')"
		};
		TS_ASSERT_EQUALS(Telltale::Internal::runLegalAfterRemoveAuthored(_store, path("report.json"), authored).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report) return;
		auto *phase = report->child("phases")->asArray()[2];
		TS_ASSERT(!phase->child("menu_callback_probe"));
		const auto &scenes = phase->child("post_scene_remove")->child("scenes_after_apply")->asArray();
		TS_ASSERT_EQUALS(scenes.size(), 3U);
		if (scenes.size() == 3) {
			TS_ASSERT_EQUALS(scenes[2]->child("name")->asString(), "ui_menu");
			TS_ASSERT(!scenes[2]->child("active")->asBool());
		}
	}

	void test_project_phase_reuses_completed_system_environment() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 systemTask = 0;
		const auto system = scheduler.startAuthored("phase=1", "_system", 1000, systemTask);
		TS_ASSERT(system.status == Telltale::ScriptStatus::Complete);
		uint32 projectTask = 0;
		const auto project = Telltale::Internal::startProjectAfterSystem(scheduler, system,
			TelltaleFixtures::guestChunk(), projectTask);
		TS_ASSERT(project.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(projectTask != 0);
		uint32 checkTask = 0;
		TS_ASSERT(scheduler.startAuthored("assert(phase==1 and _G['x'..string.char(0)..'y']==42)",
			"project state", 1000, checkTask).status == Telltale::ScriptStatus::Complete);
	}

	void test_project_phase_skips_failed_system() {
		Telltale::ScriptScheduler scheduler;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		uint32 systemTask = 0;
		const auto system = scheduler.startAuthored("error('system stopped')", "_system", 1000, systemTask);
		TS_ASSERT(system.status == Telltale::ScriptStatus::RuntimeError);
		uint32 projectTask = 99;
		const auto project = Telltale::Internal::startProjectAfterSystem(scheduler, system,
			TelltaleFixtures::guestChunk(), projectTask);
		TS_ASSERT(project.status == Telltale::ScriptStatus::RuntimeError);
		TS_ASSERT_EQUALS(project.error.code, "project.not_started");
		TS_ASSERT_EQUALS(projectTask, 0U);
	}

	void test_project_phase_reports_open_failure_and_closes_store() {
		const auto status = Telltale::runProjectPhase(Common::FSNode(Common::Path(_directory)), path("report.json"));
		TS_ASSERT_EQUALS(status.getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report)
			return;
		TS_ASSERT_EQUALS(report->child("system")->child("status")->asString(), "RuntimeError");
		TS_ASSERT_EQUALS(report->child("project")->child("code")->asString(), "project.not_started");
		TS_ASSERT_EQUALS(report->child("system_archive")->asString(), "");
		TS_ASSERT_EQUALS(report->child("project_archive")->asString(), "");
		TS_ASSERT(!report->child("project_running_at_stop")->asBool());
		TS_ASSERT_EQUALS(report->child("archives_after_close")->asIntegerNumber(), 0);
	}

	void setUp() override {
		Common::install_null_g_system();
		char dir[] = "telltale-foundation-XXXXXX";
		if (mkdtemp(dir))
			_directory = dir;
		TS_ASSERT(!_directory.empty());
	}

	void tearDown() override {
		_store.close();
		remove(path("report.json").toString(Common::Path::kNativeSeparator).c_str());
		remove(path("report.json.tmp").toString(Common::Path::kNativeSeparator).c_str());
		remove(path("absent.json").toString(Common::Path::kNativeSeparator).c_str());
		remove(_directory.c_str());
		_directory.clear();
		Common::uninstall_null_g_system();
	}

	void test_report_from_authored_archive() {
		mount("Alpha");
		TS_ASSERT_DIFFERS(Telltale::Internal::auditMounted(_store, path("report.json")).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (!report)
			return;
		TS_ASSERT_EQUALS(report->child("schema_version")->asIntegerNumber(), 1);
		TS_ASSERT_EQUALS(report->child("cleanup")->asString(), "complete");
		TS_ASSERT_EQUALS(report->child("archives")->child("Fixture")->child("Alpha")->child("md5")->asString(),
		                 "900150983cd24fb0d6963f7d28e17f72");
		TS_ASSERT_EQUALS(report->child("boot")->child("status")->asString(), "Failed");
	}

	void test_valid_authored_boot() {
		// Authored guest GETGLOBAL, CALL and RETURN for IsToolBuild().
		// Encrypted independently with the Chapter 1 cipher.
		const byte ciphertext[] = {
			0x55, 0x68, 0xd5, 0x12, 0x9f, 0x35, 0xee, 0xd5, 0x36, 0xc5, 0x9f, 0x2b,
			0xf2, 0x0d, 0x2f, 0x06, 0x6b, 0xcf, 0x4f, 0x30, 0x0c, 0x00, 0x42, 0xca,
			0x8e, 0xe2, 0xb9, 0xe3, 0x9b, 0x0e, 0xb0, 0x8b, 0x0d, 0xa3, 0x95, 0x68,
			0xdc, 0x87, 0x86, 0xbc, 0x51, 0x3e, 0xdf, 0xf0, 0xf6, 0x42, 0x5f, 0x3c,
			0x6f, 0x1d, 0xd6, 0x43, 0xc1, 0x56, 0x3e, 0xf4, 0x94, 0xf3, 0x5e, 0x72,
			0xdf, 0xb4, 0xae, 0x8a, 0x2c, 0xe0, 0xa3, 0xb1, 0x3f, 0xb1, 0x19, 0x4c,
			0xf0, 0x35, 0x9c, 0x74, 0xa6, 0x58, 0xff, 0x1b, 0x80, 0x00, 0x00,
		};
		mount("_boot.lenc", Telltale::ByteBuffer(ciphertext, sizeof(ciphertext)));
		TS_ASSERT_EQUALS(Telltale::Internal::auditMounted(_store, path("report.json")).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (report) {
			auto *boot = report->child("boot");
			TS_ASSERT_EQUALS(boot->child("status")->asString(), "MissingDependency");
			TS_ASSERT_EQUALS(boot->child("prototype")->asIntegerNumber(), 0);
			TS_ASSERT_EQUALS(boot->child("pc")->asIntegerNumber(), 1);
			TS_ASSERT(report->child("scripts")->child("_boot.lenc")->child("valid")->asBool());
		}
	}

	void test_malformed_script_and_cleanup() {
		mount("_boot.lenc");
		TS_ASSERT_DIFFERS(Telltale::Internal::auditMounted(_store, path("report.json")).getCode(), Common::kNoError);
		auto report = loadReport();
		TS_ASSERT(report);
		if (report) {
			TS_ASSERT_EQUALS(report->child("boot")->child("code")->asString(), "unsupported_chunk");
			TS_ASSERT(!report->child("scripts")->child("_boot.lenc")->child("valid")->asBool());
		}
		// A fresh mount with the same logical member proves it was released.
		mount("_boot.lenc");
	}

	void test_preserves_existing_staging_sibling() {
		mount("Alpha");
		const auto sentinel = path("report.json.tmp");
		Common::DumpFile existing;
		TS_ASSERT(existing.open(sentinel));
		existing.writeByte(42);
		existing.close();

		Telltale::Internal::auditMounted(_store, path("report.json"));
		TS_ASSERT(loadReport());
		Common::File input;
		const bool opened = input.open(Common::FSNode(sentinel));
		TS_ASSERT(opened);
		if (opened) {
			TS_ASSERT_EQUALS(input.size(), 1);
			TS_ASSERT_EQUALS(input.readByte(), 42);
		}
	}

	void test_refuses_dangling_destination_link() {
		mount("Alpha");
		const auto reportPath = path("report.json");
		const Common::String link = reportPath.toString(Common::Path::kNativeSeparator);
		const int created = symlink("absent.json", link.c_str());
		TS_ASSERT_EQUALS(created, 0);
		if (created != 0)
			return;

		TS_ASSERT_EQUALS(Telltale::Internal::auditMounted(_store, reportPath).getCode(), Common::kWritingFailed);
		char target[32];
		const int length = readlink(link.c_str(), target, sizeof(target));
		TS_ASSERT_EQUALS(length, 11);
		if (length == 11)
			TS_ASSERT_SAME_DATA(target, "absent.json", length);
		TS_ASSERT(!Common::FSNode(path("absent.json")).exists());
	}

	void test_missing_parent_and_existing_output() {
		mount("Alpha");
		TS_ASSERT_EQUALS(Telltale::Internal::auditMounted(_store, path("missing/report.json")).getCode(), Common::kWritingFailed);
		mount("Alpha");
		const auto reportPath = path("report.json");
		Common::DumpFile existing;
		TS_ASSERT(existing.open(reportPath));
		existing.writeByte(42);
		existing.close();
		TS_ASSERT_EQUALS(Telltale::Internal::auditMounted(_store, reportPath).getCode(), Common::kWritingFailed);
		Common::File input;
		const bool opened = input.open(Common::FSNode(reportPath));
		TS_ASSERT(opened);
		if (!opened)
			return;
		TS_ASSERT_EQUALS(input.size(), 1);
		TS_ASSERT_EQUALS(input.readByte(), 42);
	}
};
#endif
