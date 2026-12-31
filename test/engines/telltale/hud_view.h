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
#include "test/engines/telltale/font_fixture.h"
#include "test/engines/telltale/world_mesh.h"
#include "telltale/display.h"
#include "telltale/hud_view.h"
#include "telltale/script_scheduler.h"

namespace Telltale {

struct HudViewTestAccess {
	static float lineSpacing(float leading, bool externallyPinned) {
		return HudView::lineSpacing(leading, externallyPinned);
	}
	static void collapseLabel(ScriptScheduler &scheduler) {
		uint scene, agent;
		if (!scheduler.activeAgent("label", 5, scene, agent))
			return;
		scheduler._controllers.emplace_back();
		auto &timeline = scheduler._controllers.back().timeline;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(timeline.clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(timeline.clip.resources());
		targets.emplace_back();
		targets[0].name = "label";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &channel = resources[0].channels[0];
		channel.property = 0x9808c3612c17497cULL;
		channel.keys.emplace_back();
		auto &scale = channel.keys[0].value;
		scale.type = MenuValue::kVector;
		scale.components[0] = 0;
		scale.components[1] = scale.components[2] = 1;
		timeline.bindings.push_back({0, scheduler.agentObject(scene, agent)});
	}
};

} // End of namespace Telltale

class TelltaleHudViewTestSuite : public CxxTest::TestSuite {
	using Bytes = Telltale::ByteBuffer;
	using Scheduler = Telltale::ScriptScheduler;
	using View = Telltale::HudView;
	using Diagnostic = Telltale::Diagnostic;

	struct Frame {
		Graphics::Surface surface;
		Frame() {
			using namespace Telltale;
			surface.create(kScreenWidth, kScreenHeight, Graphics::PixelFormat::createFormatRGBA32());
			clear();
		}
		~Frame() { surface.free(); }
		void clear() {
			surface.fillRect(Common::Rect(surface.w, surface.h), surface.format.RGBToColor(64, 64, 64));
		}
		byte red(int x, int y) const { return *(const byte *)surface.getBasePtr(x, y); }
	};

	static void key(Bytes &data, uint64 id) {
		TelltaleFixtures::word(data, id);
		TelltaleFixtures::word(data, id >> 32);
	}

	static void symbol(Bytes &data, const char *name) {
		key(data, Telltale::Preferences::hash(name, strlen(name)));
	}

	static void text(Bytes &data, const char *s) {
		TelltaleFixtures::word(data, strlen(s));
		data.push_back(Bytes((const byte *)s, strlen(s)));
	}

	static Bytes property(bool empty = false) {
		using namespace TelltaleFixtures;
		Bytes p((const byte *)"ERTM", 4);
		word(p, 4);
		symbol(p, "PropertySet"); word(p, 0x4a2ac9d7);
		symbol(p, "Flags"); word(p, 0x1d4adba7);
		symbol(p, "Symbol"); word(p, 0x8472f3d3);
		symbol(p, "Vector2"); word(p, 0x6dfc6c4c);
		word(p, 1); word(p, 0); word(p, 0);
		const uint block = p.size();
		if (empty) {
			word(p, 8);
			word(p, 0);
			return p;
		}
		word(p, 0);
		word(p, 4);
		symbol(p, "Vector2"); word(p, 1);
		key(p, 0x2b3f4258551c074fULL);
		word(p, 0x44800000); word(p, 0x44100000); // 1024 by 576.
		symbol(p, "Handle<Font>"); word(p, 1);
		symbol(p, "Text Font"); text(p, "test.font");
		symbol(p, "String"); word(p, 1);
		symbol(p, "Text String"); text(p, "aa a");
		symbol(p, "float"); word(p, 1);
		symbol(p, "Text Width"); word(p, 0x3db851ec); // Nine unscaled pixels.
		WRITE_LE_UINT32(p.data() + block, p.size() - block);
		return p;
	}

	static void agent(Bytes &scene, const char *name, const Bytes &data, const char *file = nullptr) {
		using namespace TelltaleFixtures;
		text(scene, name);
		word(scene, 1); word(scene, 1); word(scene, file ? 1 : 0);
		if (file)
			text(scene, file);
		word(scene, data.size() + 4);
		scene.push_back(data);
	}

	// Identity camera at the origin looking along +Z at two planar targets.
	static Bytes pose(bool camera, bool target = false, bool rotated = false) {
		using namespace TelltaleFixtures;
		Bytes data;
		word(data, 4);
		symbol(data, "Symbol"); word(data, 1);
		key(data, 0x990221055fe50803ULL); key(data, 0);
		symbol(data, "Quaternion"); word(data, 1);
		key(data, 0x53f29be330d2d613ULL);
		word(data, 0); word(data, 0);
		word(data, rotated ? 0x3ec3ef15 : 0);
		word(data, rotated ? 0x3f6c835e : 0x3f800000);
		symbol(data, "Vector3"); word(data, target ? 3 : 1);
		key(data, 0xa1fb3b4404d8c439ULL);
		word(data, 0); word(data, 0); word(data, camera ? 0 : 0x41200000);
		if (target) {
			for (bool upper : {false, true}) {
				symbol(data, upper ? "Extents Max" : "Extents Min");
				word(data, upper ? 0x3f800000 : 0xbf800000);
				word(data, upper ? 0x3f800000 : 0xbf800000);
				word(data, 0);
			}
		}
		return data;
	}

	// A single white BC3 block. Its left half is transparent.
	static Bytes ramp() {
		using namespace TelltaleFixtures;
		Bytes data((const byte *)"ERTM", 4);
		word(data, 2);
		key(data, 0x3e249e7e6f38cce2ULL); word(data, 0xf2c065b5);
		key(data, 0x84283cb979d71641ULL); word(data, 0x1d4adba7);
		text(data, "Bark.d3dtx");
		const uint header = data.size();
		data.resize(header + 73 + 128 + 16, 0);
		byte *w = data.data() + header;
		memcpy(w + 4, "111110", 6);
		w[10] = 10;
		memcpy(w + 14, "DXT5", 4);
		w[18] = w[22] = 4;
		w[34] = w[59] = w[60] = '0';
		w[39] = w[51] = w[55] = w[65] = 1;
		w[69] = 144;
		byte *dds = w + 73;
		memcpy(dds, "DDS ", 4);
		dds[4] = 124;
		WRITE_LE_UINT32(dds + 8, 0x1007);
		dds[12] = dds[16] = dds[80] = 4;
		dds[76] = 32;
		memcpy(dds + 84, "DXT5", 4);
		WRITE_LE_UINT32(dds + 108, 0x1000);
		WRITE_LE_UINT64(dds + 128, 0x00900900900900ffULL);
		WRITE_LE_UINT16(dds + 136, 0xffff);
		return data;
	}

	struct Store : Telltale::ResourceStore {
		Bytes archive;

		bool overlay(Scheduler &scheduler, Diagnostic &error, bool examine = false) {
			using namespace TelltaleFixtures;
			Bytes scene((const byte *)"ERTM", 4);
			word(scene, 6);
			scene.resize(scene.size() + 72, 1);
			scene.push_back('0');
			const char *filename = examine ? "ui_examine.scene" : "fx_overlay.scene";
			const char *properties = examine ? "module_skeleton.prop" : "tile.prop";
			text(scene, filename);
			word(scene, 0);
			scene.resize(scene.size() + 17, 0);
			const uint body = scene.size();
			word(scene, 0); word(scene, 3);

			Bytes camera = pose(true);
			symbol(camera, "float"); word(camera, 1);
			symbol(camera, "Field of View"); word(camera, 0x42700000);
			agent(scene, "camera", camera, examine ? "cam_ui.prop" : nullptr);
			Bytes light = pose(false);
			WRITE_LE_UINT32(light.data(), 7);
			key(light, 0x2fd428e74998c3f7ULL); word(light, 1);
			key(light, 0x430f07ce012c7fdaULL); word(light, 1); text(light, "edge");
			key(light, 0xe00cb3bd8bd8ace7ULL); word(light, 1);
			symbol(light, "Light Type"); word(light, 2);
			symbol(light, "Color"); word(light, 1);
			symbol(light, "Light Color");
			for (uint i = 0; i < 4; ++i)
				word(light, 0x3f800000);
			symbol(light, "float"); word(light, 1);
			symbol(light, "Light Intensity"); word(light, 0x3e800000);
			agent(scene, "lamp", light);

			Bytes tile = pose(false);
			WRITE_LE_UINT32(tile.data(), 7);
			WRITE_LE_FLOAT32(tile.data() + tile.size() - 8, 3.f);
			symbol(tile, "Handle<D3DMesh>"); word(tile, 1);
			symbol(tile, "D3D Mesh"); text(tile, "Square.d3dmesh");
			symbol(tile, "bool"); word(tile, 1);
			symbol(tile, "Camera Facing"); tile.push_back('1');
			symbol(tile, "float"); word(tile, 2);
			symbol(tile, "Render Constant Alpha"); word(tile, 0x3f000000);
			symbol(tile, "Render Global Scale"); word(tile, 0x3f800000);
			key(tile, 0x4f1b64d81fc60325ULL); word(tile, 1);
			key(tile, 0x75b067212f5922a9ULL); word(tile, 1);
			text(tile, "Bark.d3dtx"); text(tile, "edge");
			agent(scene, "tile", tile, properties);
			WRITE_LE_UINT32(scene.data() + body, scene.size() - body);

			const Bytes mesh = examine ? TelltaleWorldMeshTestSuite::displayQuad() : TelltaleWorldMeshTestSuite::vignette();
			const Bytes image = ramp();
			Bytes props((const byte *)"ERTM", 4);
			word(props, 2);
			symbol(props, "PropertySet"); word(props, 0x4a2ac9d7);
			symbol(props, "Flags"); word(props, 0x1d4adba7);
			for (uint32 n : {1u, 0u, 0u, 8u, 0u})
				word(props, n);
			Bytes table;
			word(table, 0); word(table, examine ? 5 : 4);
			record(table, filename, 0, scene.size());
			record(table, "Square.d3dmesh", scene.size(), mesh.size());
			record(table, "Bark.d3dtx", scene.size() + mesh.size(), image.size());
			record(table, properties, scene.size() + mesh.size() + image.size(), props.size());
			uint32 length = scene.size() + mesh.size() + image.size() + props.size();
			if (examine) {
				record(table, "cam_ui.prop", length, props.size());
				length += props.size();
			}
			for (uint32 n : {7u, 0u, 2u, 1u, 0u, length, 0u, 0u, 1u, 1u, 1u, table.size()})
				word(archive, n);
			archive.push_back(table);
			archive.push_back(scene);
			archive.push_back(mesh);
			archive.push_back(image);
			archive.push_back(props);
			if (examine)
				archive.push_back(props);
			return mount("test", TelltaleFixtures::open(archive, error), error) && scheduler.initialize(error, this);
		}

		bool setup(Scheduler &scheduler, Diagnostic &error, uint32 fov = 0x42700000, bool malformed = false,
		           bool joystick = false, bool examine = false, bool modal = false,
		           const char *sceneFilename = nullptr) {
			using namespace TelltaleFixtures;
			Bytes scene((const byte *)"ERTM", 4);
			word(scene, 6);
			scene.resize(scene.size() + 72, 1);
			scene.push_back('0');
			const char *filename = sceneFilename ? sceneFilename : modal ? "ui_dialogbox.scene" :
			                       examine ? "ui_examine.scene" : joystick ? "ui_joymouse.scene" : "ui_main.scene";
			text(scene, filename);
			word(scene, 0);
			scene.resize(scene.size() + 17, 0);
			const uint body = scene.size();
			word(scene, 0); word(scene, examine ? 5 : 4);

			Bytes camera = pose(true);
			symbol(camera, "float"); word(camera, joystick ? 2 : 1);
			symbol(camera, "Field of View"); word(camera, fov);
			if (joystick) {
				symbol(camera, "Clip Plane - Near"); word(camera, 0x446d8000); // 950
			}
			agent(scene, joystick ? "cam_joymouse" : "cam_ui_main", camera, examine ? "cam_ui.prop" : nullptr);
			if (examine) {
				WRITE_LE_UINT32(camera.data() + camera.size() - 4, 0x41700000); // 15 degree close-up.
				agent(scene, "alternate", camera, "cam_ui.prop");
			}
			for (bool clickable : {false, true}) {
				Bytes hit = pose(false, true, clickable);
				if (malformed && !clickable)
					WRITE_LE_UINT32(hit.data() + hit.size() - 4, 0x3f800000); // Nonplanar trigger.
				symbol(hit, "bool"); word(hit, 1);
				symbol(hit, "Game Selectable"); hit.push_back(clickable ? '1' : '0');
				agent(scene, clickable ? "button" : "ui_main_inventoryTrigger", hit);
			}
			Bytes label = pose(false);
			symbol(label, "TextAlignmentType"); word(label, 1);
			symbol(label, "Text Alignment Horizontal"); word(label, 1);
			agent(scene, "label", label, "label.prop");
			WRITE_LE_UINT32(scene.data() + body, scene.size() - body);

			Bytes font = testFont();
			byte *space = font.data() + 92 + ' ' * 20;
			WRITE_LE_UINT32(space + 4, 0x3f000000);
			WRITE_LE_UINT32(space + 8, 0x3f800000);
			const Bytes props = property();
			Bytes table;
			word(table, 0); word(table, examine ? 4 : 3);
			record(table, filename, 0, scene.size());
			record(table, "label.prop", scene.size(), props.size());
			record(table, "test.font", scene.size() + props.size(), font.size());
			const Bytes camProps = examine ? property(true) : Bytes();
			if (examine)
				record(table, "cam_ui.prop", scene.size() + props.size() + font.size(), camProps.size());
			const uint32 length = scene.size() + props.size() + font.size() + camProps.size();
			for (uint32 n : {7u, 0u, 2u, 1u, 0u, length, 0u, 0u, 1u, 1u, 1u, table.size()})
				word(archive, n);
			archive.push_back(table);
			archive.push_back(scene);
			archive.push_back(props);
			archive.push_back(font);
			archive.push_back(camProps);
			return mount("test", TelltaleFixtures::open(archive, error), error) && scheduler.initialize(error, this);
		}
	};

	static bool run(Scheduler &scheduler, const char *code) {
		uint32 id;
		return scheduler.startAuthored(code, "test", 1000, id).status == Telltale::ScriptStatus::Complete;
	}

	static bool activate(Scheduler &scheduler, Diagnostic &error) {
		return run(scheduler, "SceneAdd('ui_main')") && scheduler.activateScene("ui_main", error);
	}

public:
	void test_modal_controls_are_picked_only_until_their_scene_closes() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error, 0x42700000, false, false, false, true));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(view.drawMenu(scheduler, frame.surface, error));
		TS_ASSERT(!view.modal());
		TS_ASSERT(run(scheduler, "SceneAdd('ui_dialogBox')"));
		TS_ASSERT(scheduler.activateScene("ui_dialogBox", error));
		TS_ASSERT(view.drawMenu(scheduler, frame.surface, error));
		TS_ASSERT(view.modal());
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
		TS_ASSERT(run(scheduler, "SceneRemove('ui_dialogBox')"));
		TS_ASSERT(scheduler.applySceneRemovals(error));
		TS_ASSERT(view.drawMenu(scheduler, frame.surface, error));
		TS_ASSERT(!view.modal());
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_examine_scene_uses_default_camera_and_releases_hits_on_close() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error, 0x42700000, false, false, true));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(run(scheduler, "SceneAdd('ui_examine')"));
		TS_ASSERT(scheduler.activateScene("ui_examine", error));
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
		TS_ASSERT(view.pick(675, 384).empty());
		TS_ASSERT(run(scheduler, "CameraPush('alternate')"));
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(675, 384), "button");
		TS_ASSERT(run(scheduler, "CameraPop('alternate')"));
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(675, 384).empty());
		TS_ASSERT(run(scheduler, "SceneRemove('ui_examine')"));
		TS_ASSERT(scheduler.applySceneRemovals(error));
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_animated_examine_scene_composites_mesh_without_erasing_world() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.overlay(scheduler, error, true));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(run(scheduler, "SceneAdd('ui_examine')"));
		TS_ASSERT(scheduler.activateScene("ui_examine", error));
		TS_ASSERT(scheduler.scenes()[0].animatedOverlay);
		TS_ASSERT(run(scheduler, "CameraPush('camera')"));
		TSM_ASSERT(error.detail.c_str(), view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(4, 4), 64);
		uint changed = 0;
		for (int y = 96; y < 672; y += 8)
			for (int x = 0; x < 1024; x += 8)
				if (frame.red(x, y) != 64)
					++changed;
		TS_ASSERT(changed > 0);
		TS_ASSERT(changed < 1024 * 576 / 64);
		TS_ASSERT(run(scheduler, "SceneRemove('ui_examine')"));
		TS_ASSERT(scheduler.applySceneRemovals(error));
		frame.clear();
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(512, 384), 64);
	}

	void test_camera_facing_mask_precedes_inventory_and_tracks_live_alpha() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.overlay(scheduler, error));
		TS_ASSERT(run(scheduler, "SceneAdd('fx_overlay')"));
		TS_ASSERT(scheduler.activateScene("fx_overlay", error));
		TS_ASSERT(view.load(store, scheduler, error));
		frame.surface.fillRect(Common::Rect(512, 96, 660, 176), frame.surface.format.ARGBToColor(200, 64, 12, 128));
		TS_ASSERT(view.drawTitles(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(620, 95), 64);
		TS_ASSERT_EQUALS(frame.red(620, 96), 32);
		const byte *pixel = (const byte *)frame.surface.getBasePtr(620, 96);
		TS_ASSERT_EQUALS(pixel[1], 0);
		TS_ASSERT_EQUALS(pixel[2], 96);
		TS_ASSERT_EQUALS(pixel[3], 200);
		TS_ASSERT_EQUALS(frame.red(540, 135), 64);
		TS_ASSERT_EQUALS(frame.red(620, 135), 32);
		TS_ASSERT_EQUALS(frame.red(512, 384), 64);
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(620, 135), 32);
		frame.clear();
		TS_ASSERT(run(scheduler, "AgentFind('tile').mProps['Render Constant Alpha']=0.25"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(620, 135), 48);
		frame.clear();
		TS_ASSERT(run(scheduler, "AgentFind('tile').mProps['Render Global Scale']=0.5"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(620, 135), 64);
		TS_ASSERT_EQUALS(frame.red(565, 135), 48);
		frame.clear();
		TS_ASSERT(run(scheduler, "AgentSetPos('tile',{x=1,y=3,z=10})"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(565, 135), 64);
		TS_ASSERT_EQUALS(frame.red(496, 135), 48);
		frame.clear();
		TS_ASSERT(run(scheduler, "AgentHide(AgentFind('tile'), true)"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(496, 135), 64);
	}

	void test_scene_lifetime_hover_and_rotated_click_planes() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(!view.draw(scheduler, frame.surface, error));
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
		TS_ASSERT_EQUALS(view.triggerAt(512, 384), "ui_main_inventoryTrigger");
		TS_ASSERT_EQUALS(view.pick(600, 384), "button");
		TS_ASSERT(view.triggerAt(600, 384).empty());
		TS_ASSERT(view.pick(580, 452).empty());
		TS_ASSERT_EQUALS(view.triggerAt(580, 452), "ui_main_inventoryTrigger");
		TS_ASSERT(view.pick(66048, 384).empty());
		TS_ASSERT(run(scheduler, "AgentSetSelectable('button', false)"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
		TS_ASSERT(run(scheduler, "SceneHide(SceneFind('ui_main'), true)"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.triggerAt(512, 384).empty());
		scheduler.reset();
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_active_drag_overlay_uses_its_own_one_degree_camera() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error, 0x3f800000, false, true));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(run(scheduler, "SceneAdd('ui_joymouse')"));
		TS_ASSERT(scheduler.activateScene("ui_joymouse", error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
		TS_ASSERT(run(scheduler, "SceneHide('ui_joymouse',true)"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_wrapped_left_aligned_text_and_dynamic_visibility() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(view.drawTitles(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 381), 64);
		TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 381), 255);
		TS_ASSERT_EQUALS(frame.red(518, 381), 255);
		TS_ASSERT_EQUALS(frame.red(514, 385), 255);
		TS_ASSERT_EQUALS(frame.red(518, 385), 64);
		TS_ASSERT_EQUALS(frame.red(511, 381), 64);
		frame.clear();
		TS_ASSERT(run(scheduler, "AgentFind('label').mProps['Text String']='a'"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 384), 255);
		TS_ASSERT_EQUALS(frame.red(518, 384), 64);
		frame.clear();
		TS_ASSERT(run(scheduler, "AgentHide(AgentFind('label'), true)"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 384), 64);
	}

	void test_externalPinnedTextKeepsAFullLineForScrollingCredits() {
		TS_ASSERT_DELTA(Telltale::HudViewTestAccess::lineSpacing(.5f, true), 1, .0001f);
		TS_ASSERT_DELTA(Telltale::HudViewTestAccess::lineSpacing(1.25f, true), 1.25f, .0001f);
		TS_ASSERT_DELTA(Telltale::HudViewTestAccess::lineSpacing(.5f, false), .5f, .0001f);
	}

	void test_credit_scenes_render_without_a_world_camera_stack() {
		for (const char *sceneName : {"ui_credits", "ui_creditsText"}) {
			Store store;
			Scheduler scheduler;
			View view;
			Diagnostic error;
			Frame frame;
			const Common::String filename = Common::String(sceneName) + ".scene";
			TS_ASSERT(store.setup(scheduler, error, 0x42700000, false, false, false, false, filename.c_str()));
			TS_ASSERT(run(scheduler, Common::String::format("SceneAdd('%s')", sceneName).c_str()));
			TS_ASSERT(scheduler.activateScene(sceneName, error));
			TS_ASSERT(!scheduler.scenes()[0].world);
			TS_ASSERT(view.hasVisibleScene(scheduler));
			TS_ASSERT(view.load(store, scheduler, error));
			TS_ASSERT(view.drawTitles(scheduler, frame.surface, error));
			TS_ASSERT_EQUALS(frame.red(514, 384), 64);
			TS_ASSERT(view.drawOverlay(scheduler, frame.surface, error));
			TS_ASSERT_EQUALS(frame.red(514, 384), 255);
		}
	}

	void test_collapsed_label_leaves_the_button_clickable() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 381), 255);
		Telltale::HudViewTestAccess::collapseLabel(scheduler);
		frame.clear();
		TSM_ASSERT(error.detail.c_str(), view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 381), 64);
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
	}

	void test_script_created_display_is_clipped_and_removed() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(run(scheduler, "AgentCreate('dynamic','label',{x=-1,y=4.1421356,z=10},nil,'ui_main')"));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(582, 95), 64);
		TS_ASSERT_EQUALS(frame.red(582, 97), 255);
		TS_ASSERT(run(scheduler, "SceneRemove('ui_main')"));
		TS_ASSERT(scheduler.applySceneRemovals(error));
		frame.clear();
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(582, 97), 64);
		TS_ASSERT(view.triggerAt(512, 384).empty());
		TS_ASSERT(view.pick(512, 384).empty());
	}

	void test_bad_glyph_invalidates_all_hits_and_text_recovers() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
		TS_ASSERT(run(scheduler, "AgentFind('label').mProps['Text String']='b'"));
		TS_ASSERT(!view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(error.code, "hud_view");
		TS_ASSERT_EQUALS(error.resource, "label");
		TS_ASSERT(view.triggerAt(512, 384).empty());
		TS_ASSERT(view.pick(512, 384).empty());
		TS_ASSERT(run(scheduler, "AgentFind('label').mProps['Text String']='a\\r\\na'"));
		frame.clear();
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(frame.red(514, 381), 255);
		TS_ASSERT_EQUALS(frame.red(514, 385), 255);
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
	}

	void test_invalid_trigger_is_rejected() {
		Store store;
		Scheduler scheduler;
		View view;
		Diagnostic error;
		TS_ASSERT(store.setup(scheduler, error, 0x42700000, true));
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(!view.load(store, scheduler, error));
		TS_ASSERT_EQUALS(error.code, "hud_view");
		TS_ASSERT_EQUALS(error.resource, "ui_main_inventoryTrigger");
	}

	void test_invalid_camera_reload_and_surface_invalidation() {
		Store store, invalid;
		Scheduler scheduler, broken;
		View view;
		Diagnostic error;
		Frame frame;
		TS_ASSERT(store.setup(scheduler, error));
		TS_ASSERT(activate(scheduler, error));
		TS_ASSERT(view.load(store, scheduler, error));
		TS_ASSERT(invalid.setup(broken, error, 0));
		TS_ASSERT(activate(broken, error));
		TS_ASSERT(!view.load(invalid, broken, error));
		TS_ASSERT_EQUALS(error.code, "hud_view");
		TS_ASSERT(view.draw(scheduler, frame.surface, error));
		TS_ASSERT_EQUALS(view.pick(512, 384), "button");
		Graphics::Surface empty;
		TS_ASSERT(!view.draw(scheduler, empty, error));
		TS_ASSERT(view.pick(512, 384).empty());
		TS_ASSERT(view.triggerAt(512, 384).empty());
	}
};
