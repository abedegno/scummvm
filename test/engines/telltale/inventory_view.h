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

#include "graphics/surface.h"
#include "test/engines/telltale/fixtures.h"
#include "telltale/display.h"
#include "telltale/inventory_view.h"
#include "telltale/script_scheduler.h"

class TelltaleInventoryViewTestSuite : public CxxTest::TestSuite {
	using Bytes = Telltale::ByteBuffer;
	using Scheduler = Telltale::ScriptScheduler;
	using View = Telltale::InventoryView;
	using Diagnostic = Telltale::Diagnostic;

	struct Frame {
		Graphics::Surface surface;

		Frame() {
			using namespace Telltale;
			surface.create(kScreenWidth, kScreenHeight, Graphics::PixelFormat::createFormatRGBA32());
			surface.fillRect(Common::Rect(surface.w, surface.h), surface.format.RGBToColor(100, 120, 140));
		}

		~Frame() { surface.free(); }

		byte red(int x, int y) const { return *(const byte *)surface.getBasePtr(x, y); }
	};

	static void key(Bytes &data, uint64 n) {
		TelltaleFixtures::word(data, n);
		TelltaleFixtures::word(data, n >> 32);
	}

	static void symbol(Bytes &data, const char *name) {
		key(data, Telltale::Preferences::hash(name, strlen(name)));
	}

	static void text(Bytes &data, const char *name) {
		TelltaleFixtures::word(data, strlen(name));
		data.push_back(Bytes((const byte *)name, strlen(name)));
	}

	static void agent(Bytes &scene, const char *name, const Bytes &fields) {
		using namespace TelltaleFixtures;
		text(scene, name);
		word(scene, 1);
		word(scene, 1);
		word(scene, 0);
		word(scene, fields.size() + 4);
		scene.push_back(fields);
	}

	// Identity camera at the origin. Both hit planes face it at Z = 10.
	static Bytes transform(uint extra, bool camera, bool button, bool tilt = false) {
		using namespace TelltaleFixtures;
		Bytes b;
		word(b, 3 + extra);
		symbol(b, "Symbol");
		word(b, 1);
		key(b, 0x990221055fe50803ULL);
		key(b, 0);
		symbol(b, "Quaternion");
		word(b, 1);
		key(b, 0x53f29be330d2d613ULL);
		word(b, 0);
		word(b, 0);
		word(b, tilt ? 0x3ec3ef15 : 0); // Z rotation by 45 degrees.
		word(b, tilt ? 0x3f6c835e : 0x3f800000);
		symbol(b, "Vector3");
		word(b, button ? 3 : 1);
		key(b, 0xa1fb3b4404d8c439ULL);
		word(b, 0);
		word(b, 0);
		word(b, camera ? 0 : 0x41200000);
		if (button) {
			for (bool upper : {false, true}) {
				symbol(b, upper ? "Extents Max" : "Extents Min");
				word(b, upper ? 0x3f800000 : 0xbf800000);
				word(b, upper ? 0x3f800000 : 0xbf800000);
				word(b, 0);
			}
		}
		return b;
	}

	struct Store : Telltale::ResourceStore {
		bool setup(Scheduler &scheduler, Diagnostic &error, uint32 fov = 0x42700000, bool tilt = false) {
			using namespace TelltaleFixtures;
			const char *name = "ui_inventory.scene";
			Bytes scene((const byte *)"ERTM", 4);
			word(scene, 6);
			for (uint i = 0; i < 72; ++i)
				scene.push_back(i + 1);
			scene.push_back('0');
			text(scene, name);
			word(scene, 0);
			scene.resize(scene.size() + 17, 0);
			uint body = scene.size();
			word(scene, 0);
			word(scene, 4);

			Bytes cam = transform(1, true, false);
			symbol(cam, "float");
			word(cam, 1);
			symbol(cam, "Field of View");
			word(cam, fov);
			agent(scene, "cam_ui_inventory", cam);

			Bytes bg = transform(3, false, false);
			symbol(bg, "bool");
			word(bg, 1);
			symbol(bg, "Text Background");
			bg.push_back('1');
			symbol(bg, "Color");
			word(bg, 1);
			symbol(bg, "Text Background Color");
			for (uint i = 0; i < 3; ++i)
				word(bg, 0);
			word(bg, 0x3f000000); // 50% black.
			symbol(bg, "int");
			word(bg, 1);
			symbol(bg, "Text Render Layer");
			word(bg, 0xffffffff);
			agent(scene, "shade", bg);

			for (bool front : {false, true}) {
				Bytes hit = transform(1, false, true, front && tilt);
				symbol(hit, "bool");
				word(hit, 1);
				symbol(hit, "Game Selectable");
				hit.push_back('1');
				agent(scene, front ? "ui_inventory_item_test" : "back", hit);
			}

			WRITE_LE_UINT32(scene.data() + body, scene.size() - body);
			Bytes table, archive;
			word(table, 0);
			word(table, 1);
			record(table, name, 0, scene.size());
			for (uint32 v : {7u, 0u, 2u, 1u, 0u, scene.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				word(archive, v);
			archive.push_back(table);
			archive.push_back(scene);
			uint32 id = 0;
			return mount("synthetic", TelltaleFixtures::open(archive, error), error) &&
			       scheduler.initialize(error, this) &&
			       scheduler.startAuthored("SceneAdd('ui_inventory')", "test", 500, id).status == ScriptStatus::Complete &&
			       scheduler.activateScene("ui_inventory", error);
		}
	};

public:
	void test_requires_loaded_view_active_scene_and_valid_surface() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(!view.load(store, scheduler, 0, error));
		TS_ASSERT(!view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
		TS_ASSERT_EQUALS(frame.red(512, 384), 100);
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(!view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.load(store, scheduler, 0, error));
		Graphics::Surface empty;
		TS_ASSERT(!view.draw(scheduler, empty, error));
		TS_ASSERT_EQUALS(error.code, "inventory_view");
		TS_ASSERT(!view.load(store, scheduler, 1, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		scheduler.reset();
		TS_ASSERT(!view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_composites_in_viewport_and_picks_live_extents() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, 0, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(0, 95), 100);
		TS_ASSERT_EQUALS(frame.red(0, 96), 50);
		TS_ASSERT_EQUALS(frame.red(1023, 671), 50);
		TS_ASSERT_EQUALS(frame.red(1023, 672), 100);
		TS_ASSERT_EQUALS(view.pick(512, 384), "ui_inventory_item_test");
		TS_ASSERT(view.hiddenItemAt(512, 384).empty());
		TS_ASSERT_EQUALS(view.pick(581, 453), "ui_inventory_item_test");
		TS_ASSERT(view.pick(582, 384).empty());
		TS_ASSERT(view.pick(-1, 384).empty());
		TS_ASSERT(view.pick(66048, 384).empty());
		uint32 id;
		auto result = scheduler.startAuthored("AgentHide(AgentFind('ui_inventory_item_test'), true)", "hide", 500, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "back");
		TS_ASSERT_EQUALS(view.hiddenItemAt(512, 384), "ui_inventory_item_test");
		TS_ASSERT(view.hiddenItemAt(582, 384).empty());
		result = scheduler.startAuthored("SceneHide(SceneFind('ui_inventory'), true)", "hide", 500, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(0, 96), 25);
		TS_ASSERT(view.hiddenItemAt(512, 384).empty());
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_rotated_slot_and_runtime_selectability() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error, 0x42700000, true));
		TS_ASSERT(view.load(store, scheduler, 0, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(600, 384), "ui_inventory_item_test");
		TS_ASSERT_EQUALS(view.pick(580, 452), "back");
		uint32 id;
		auto result = scheduler.startAuthored("AgentSetSelectable('ui_inventory_item_test', false)", "disable", 500, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "back");
		TS_ASSERT(view.pick(600, 384).empty());
		TS_ASSERT(view.hiddenItemAt(512, 384).empty());
	}

	void test_rejects_invalid_camera() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		TS_ASSERT(store.setup(scheduler, error, 0));
		TS_ASSERT(!view.load(store, scheduler, 0, error));
		TS_ASSERT_EQUALS(error.code, "inventory_view");
	}
};
