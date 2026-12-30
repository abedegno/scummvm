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
#include "telltale/agent_pose.h"
#include "telltale/display.h"
#include "telltale/menu_view.h"
#include "telltale/script_scheduler.h"

class TelltaleMenuViewTestSuite : public CxxTest::TestSuite {
	using Bytes = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using Scheduler = Telltale::ScriptScheduler;
	using View = Telltale::MenuView;

	enum Effect { kFlame, kGlow, kSpark, kHighlight };

	struct Writer {
		Bytes data;

		void word(uint32 value, uint n = 1) {
			for (uint i = 0; i < n; ++i)
				TelltaleFixtures::word(data, value);
		}

		void number(float value) {
			data.resize(data.size() + 4);
			WRITE_LE_FLOAT32(data.data() + data.size() - 4, value);
		}

		void id(uint64 value) {
			word((uint32)value);
			word(value >> 32);
		}

		void symbol(const char *name) { id(Telltale::Preferences::hash(name, strlen(name))); }
		void type(uint64 value, uint32 n) { id(value); word(n); }
		void group(const char *name) { symbol(name); word(1); }
		void tags(const char *s) { data.push_back(Bytes((const byte *)s, strlen(s))); }
		void text(const char *s) { word(strlen(s)); tags(s); }
		void header(uint n) { tags("ERTM"); word(n); }
		void end(uint start) { WRITE_LE_UINT32(data.data() + start, data.size() - start); }
		void key(float t, uint mode) { number(t); tags("1"); word(mode); }
	};

	static const char *idleName(Effect kind) {
		const char *names[] = {"fx_candleflamenowick_idle.chore", "ui_menu_content_idle_candleglow.chore",
		                       "ui_menu_candlespark_idle2.chore", "ui_menu_content_idlecandlelight.chore"};
		return names[kind];
	}

	static const char *actorName(Effect kind) {
		if (kind == kSpark)
			return "custom_control.prop"; // Component type, independent of asset naming.
		return kind == kFlame ? "fx_candleflamenowick.prop" : "ui_menu_content_backgroundhilight_candleglow.prop";
	}

	static Bytes scene(Effect kind, const char *owner, float rate, const char *animation) {
		Writer w;
		w.header(6);
		w.word(1, 18);
		w.tags("0");
		w.text("ui_menu.scene");
		w.word(0);
		w.data.resize(w.data.size() + 17, 0);
		const uint start = w.data.size();
		w.word(0);
		const uint count = kind == kFlame ? 4 : 3;
		w.word(count);
		for (uint i = 0; i < count; ++i) {
			const bool inlineIdle = i == 2 && (kind != kFlame || animation);
			w.text(i == 0 ? "cam_menu" : i == 1 ? "parent" : i == 2 ? owner : "second");
			w.word(1, 2);
			w.word(i >= 2);
			if (i >= 2)
				w.text(actorName(kind));
			const uint block = w.data.size();
			w.word(0);
			w.word(i == 0 ? 4 : i == 1 ? 3 : inlineIdle ? 6 : 5);
			w.group("Symbol");
			w.id(0x990221055fe50803ULL);
			if (i >= 2)
				w.symbol("parent");
			else
				w.id(0);
			w.group("Quaternion");
			w.id(0x53f29be330d2d613ULL);
			w.word(0, 3);
			w.number(1);
			w.group("Vector3");
			w.id(0xa1fb3b4404d8c439ULL);
			w.number(i == 0 ? 0 : i == 1 ? 1 : i == 2 ? 1.75f : .25f);
			w.number(0);
			w.number(i == 1 ? 9 : 0);
			if (i == 0) {
				w.group("float");
				w.symbol("Field of View");
				w.number(120);
			} else if (i >= 2) {
				w.group("String");
				w.id(0x42bf5bf71e37a541ULL);
				w.text("parent");
				w.type(0xf0205400d4c83ebcULL, 1);
				w.symbol("Idle Scale Range");
				w.number(i == 2 ? rate : 2);
				w.number(i == 2 ? rate : 2);
				if (inlineIdle) {
					w.group("AnimOrChore");
					w.symbol("Walk Animation - Idle");
					w.text(animation ? animation : "");
					w.text(animation ? "" : idleName(kind));
				}
			}
			w.end(block);
		}
		w.end(start);
		return w.data;
	}

	static Bytes props(const char *image, bool cursor) {
		Writer w;
		w.header(cursor ? 3 : 4);
		w.type(0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7);
		w.type(0x84283cb979d71641ULL, 0x1d4adba7);
		w.type(0x004f023463d89fb0ULL, 0x8472f3d3);
		if (!cursor)
			w.type(0xa5b4e0529a022754ULL, 0xe1bc3af9);
		w.word(1);
		w.word(0, 2);
		const uint block = w.data.size();
		w.word(0);
		w.word(cursor ? 2 : 3);
		if (cursor) {
			w.group("Handle<T3Texture>");
			w.symbol("Cursor Texture");
			w.text(image);
			w.group("float");
			w.symbol("Cursor Size");
			w.number(8);
		} else {
			w.group("Handle<D3DMesh>");
			w.symbol("D3D Mesh");
			w.text("tile.d3dmesh");
			w.group("AnimOrChore");
			w.symbol("Walk Animation - Idle");
			w.text("");
			w.text(idleName(kFlame)); // Inline glow and spark references take precedence.
			w.group("float");
			w.symbol("Scene Time Scale");
			w.number(1);
		}
		w.end(block);
		return w.data;
	}

	// One clockwise triangle with constant UV at the center of the first column.
	static Bytes mesh(const char *image) {
		Writer w;
		w.header(10);
		w.type(0x98a19836cf4ccb7dULL, 0x97f682b5);
		w.type(0x75d9082d642e1791ULL, 0xc81466fd);
		w.type(0xef63f3fbae7b5be9ULL, 0x7c65441e);
		w.type(0x004f023463d89fb0ULL, 0x8472f3d3);
		w.type(0x852a87571e57ccf8ULL, 0x3fb74dcb);
		w.type(0xc16762f7763d62abULL, 0xbda12e25);
		w.type(0x7bbca244e61f1a07ULL, 0x6dfc6c4c);
		w.type(0x84283cb979d71641ULL, 0x1d4adba7);
		w.type(0x5d530fd1e2eaebf0ULL, 0x1408609d);
		w.type(0x3223b5b39079800dULL, 0x8724fb14);
		w.text("tile.d3dmesh");
		w.word(1); w.tags("0");
		for (uint i = 0; i < 2; ++i) {
			for (float f : {-.09375f, -.125f, 0.f, .09375f, .125f, 0.f})
				w.number(f);
			if (!i) {
				w.word(1); w.id(0); w.id(0x617129efbe97b7a7ULL);
				w.word(0, 3); w.word(2); w.word(0); w.word(1); w.text("tile");
			}
		}
		w.word(0, 3); w.number(.15625f);
		w.text(image);
		w.word(0, 6); w.tags("1"); w.word(0); w.word(3);
		w.tags("00"); w.word(0); w.tags("0"); w.word(0);
		w.word(0, 9); w.tags("0"); w.word(0, 11); w.tags("00000");
		w.word(0, 5); w.word(4); w.tags("0"); w.word(0); w.text("Simple");
		w.word(0); w.tags("0010"); w.word(1); w.tags("0"); w.word(0x447); w.tags("0");
		w.word(101); w.word(3); w.word(1);
		w.data.push_back(0); w.data.push_back(0);
		w.word(2); w.data.push_back(0x21); w.data.push_back(0x50); // Two +1 deltas.
		w.word(3); w.word(12); w.word(1); w.word(0);
		for (float f : {-.09375f, -.125f, 0.f, 0.f, .125f, 0.f, .09375f, -.125f, 0.f})
			w.number(f);
		for (uint attr : {2, 3, 2}) {
			w.word(3); w.word(attr == 3 ? 8 : 12); w.word(attr); w.word(1);
			w.word(0x02000001); w.word(0, 2); w.number(.125f); w.number(.5f);
			w.word(1); w.data.push_back(9); // Two constant values.
		}
		return w.data;
	}

	// Four opaque BC3 blocks, red, green, blue and white.
	static Bytes atlas(const char *image) {
		Writer w;
		w.header(2);
		w.type(0x3e249e7e6f38cce2ULL, 0xf2c065b5);
		w.type(0x84283cb979d71641ULL, 0x1d4adba7);
		w.text(image); w.word(0);
		w.tags("111110"); w.word(11); w.tags("DXT5"); w.word(16); w.word(4); w.word(0, 2);
		w.tags("0"); w.word(0); w.word(1); w.word(0, 2); w.word(2); w.word(1);
		w.tags("00"); w.word(0); w.word(1); w.word(192);
		w.tags("DDS "); w.word(124); w.word(0x1007); w.word(4); w.word(16); w.word(0, 14);
		w.word(32); w.word(4); w.tags("DXT5"); w.word(0, 5); w.word(0x1000); w.word(0, 4);
		for (uint16 color : {0xf800, 0x07e0, 0x001f, 0xffff}) {
			w.word(255); w.word(0); w.word(color); w.word(0);
		}
		return w.data;
	}

	static void pose(Writer &w) {
		w.word(3, 2);
		w.type(0x6b070125830ef084ULL, 1); w.type(0x9bd341586e7fb5f6ULL, 0x02000000);
		w.number(0); w.number(1); w.word(1); w.key(-1, 1); w.number(1);
		for (bool vector : {false, true}) {
			w.type(vector ? 0xf6f394af6e4003adULL : 0x1019453eb19c1abdULL, 1);
			w.type(0xe469742866da9111ULL, 0x04000100);
			for (uint i = 0; i < 2; ++i) {
				w.word(0, 3);
				if (!vector)
					w.number(1);
			}
			w.word(4);
			for (uint i = 0; i < 4; ++i) {
				w.key(i * .25f, i == 3 ? 2 : 3);
				w.number(vector ? .25f * i : 0);
				w.number(vector ? .5f * i : 0);
				w.number(0);
				if (!vector)
					w.number(1);
			}
		}
	}

	static void offset(Writer &w) {
		const uint64 channel = 0xc6f21f4fefdd1000ULL;
		w.word(7); w.word(3);
		w.type(0xd713bf2f0eef6fe0ULL, 1); w.type(channel, 0x17000000);
		w.tags("11"); w.word(0);
		w.type(0x6b070125830ef084ULL, 5); w.type(channel, 0x11000000);
		w.number(0); w.number(1); w.word(5);
		for (uint i = 0; i <= 4; ++i) {
			w.key(i * .0625f, i == 4 ? 2 : 1);
			w.number(i * .25f);
		}
		for (uint i = 0x12; i <= 0x15; ++i) {
			w.type(channel, i << 24);
			w.number(i == 0x12 ? -1 : i == 0x15 ? -180 : 0);
			w.number(i == 0x12 ? 1 : i == 0x15 ? 180 : 2);
			w.word(0);
		}
		w.type(0x72d57a55d36d2c57ULL, 1); w.type(channel, 0x16000000);
		w.word(0, 3);
	}

	static Bytes idle(Effect kind) {
		Writer w;
		const bool flame = kind == kFlame;
		const bool spark = kind == kSpark;
		const char *target = kind == kHighlight ? "ui_menu_content_backgroundHilight" : "default";
		const char *image = "fx_candleflamenowick.d3dtx";
		w.header(flame ? 17 : spark ? 19 : 13);
		w.type(0x72b05ee52ab65857ULL, 0xe7dd4b2e);
		w.type(0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7);
		w.type(0x84283cb979d71641ULL, 0x1d4adba7);
		w.type(0x004f023463d89fb0ULL, 0x8472f3d3);
		w.type(0x3ee075753b1f4572ULL, 0x64e7e218);
		w.type(0x774cfa08ca715d06ULL, 0x05c681be);
		if (flame) {
			w.type(0xd713bf2f0eef6fe0ULL, 0x34f09fe2);
			w.type(0x954b47e44a5ffa6eULL, 0x303ea0ee);
			w.type(0x88e2a4048b7cac53ULL, 0x09fcf001);
		}
		w.type(0x6b070125830ef084ULL, 0x34f09fe2);
		w.type(0x6c1b0ba38a23328dULL, 0x303ea0ee);
		if (!flame)
			w.type(0x88e2a4048b7cac53ULL, 0x09fcf001);
		w.type(0xe2eb8a63e2065e7eULL, 0x07e47823);
		if (flame) {
			w.type(0x72d57a55d36d2c57ULL, 0x522ca8df);
			w.type(0xe0fdb8250ad3923dULL, 0x303ea0ee);
		}
		if (spark) {
			w.type(0x1019453eb19c1abdULL, 0x54b491b4);
			w.type(0x918069bee7bda403ULL, 0x303ea0ee);
			w.type(0x9c5798c4acdcdefeULL, 0xe249caa5);
			w.type(0xf6f394af6e4003adULL, 0x6765f631);
			w.type(0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee);
			w.type(0x6e9b3398f0b327afULL, 0x57e3ea67);
		}
		w.type(0xe98036e69062c8f4ULL, 0xb6ddbd8b);
		w.type(0x0d5642485492311fULL, 0xf87b5377);
		w.type(0x849bd029b8fb3c04ULL, 0x973dc2c4);
		w.text(idleName(kind)); w.tags("0"); w.number(flame ? .25f : kind == kGlow ? 1 : 2);
		w.word(spark ? 2 : 1); w.word(1, 2); w.word(0, 2); w.word(8); w.word(0);
		w.tags("01"); w.text(flame ? "temp_preview.scene" : "ui_menu_base.scene");
		w.tags("0"); w.word(0); w.id(0x87148a6c74762518ULL);
		for (uint i = 0; i < (spark ? 2u : 1u); ++i) {
			w.word(1); w.text(flame ? image : i ? "default blocking" : target);
			w.number(flame ? -1 : 2); w.word(flame ? 1 : 100000);
			w.word(flame ? 0 : i ? 16 : 8); w.word(0); w.text(flame ? image : "");
			w.word(1); w.word(0); w.id(i + 1); w.word(0);
			const uint block = w.data.size();
			w.word(0);
			if (flame) {
				offset(w);
			} else if (i) {
				pose(w);
			} else {
				const uint n = spark ? 3 : kind == kGlow ? 6 : 22;
				w.word(1, 2);
				w.type(0x6b070125830ef084ULL, 1); w.type(0xf8407c48dbd6b349ULL, 0x05000020);
				w.number(0); w.number(1); w.word(n);
				for (uint j = 0; j < n; ++j) {
					w.key(kind == kHighlight ? 2.f * j / (n - 1) : j * .125f, spark && j == 1 ? 4 : 2);
					w.number(spark ? (j == 1 ? .5f : 0) : (j % 2 ? .75f : .25f));
				}
			}
			w.word(0);
			WRITE_LE_UINT32(w.data.data() + block, w.data.size() - block - 4);
			w.tags(flame ? "00101100" : i ? "00110100" : "00111100");
			w.word(1); w.word(4); w.word(0); w.word(8); w.word(0, 3);
		}
		w.text(target); w.word(0); w.word(spark ? 2 : 1); w.word(0);
		if (spark)
			w.word(1);
		w.tags("0"); w.word(0, 8); w.number(1); w.tags("10"); w.word(0, 4);
		return w.data;
	}

	struct Store : Telltale::ResourceStore {
		Bytes table, payload, archive;
		Scheduler scheduler;
		Diagnostic error;
		const char *inlineAnimation = nullptr;

		void add(const char *name, const Bytes &bytes) {
			TelltaleFixtures::record(table, name, payload.size(), bytes.size());
			payload.push_back(bytes);
		}

		bool setup(Effect kind, float rate = 1, const char *name = "test", bool badImage = false) {
			using namespace TelltaleFixtures;
			const char *image = kind == kFlame && !badImage ? "fx_candleflamenowick.d3dtx" : "test.d3dtx";
			word(table, 0); word(table, 7);
			add("ui_menu.scene", scene(kind, name, rate, inlineAnimation));
			add("cursor_off.prop", props(image, true));
			add("cursor_on.prop", props(image, true));
			add(actorName(kind), props(image, false));
			add("tile.d3dmesh", mesh(image));
			add(image, atlas(image));
			add(idleName(kind), idle(kind));
			for (uint32 v : {7u, 0u, 2u, 1u, 0u, payload.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				word(archive, v);
			archive.push_back(table);
			archive.push_back(payload);
			uint32 task;
			return mount("test", TelltaleFixtures::open(archive, error), error) &&
			       scheduler.initialize(error, this) &&
			       scheduler.dispatch(.125f, 500).status == ScriptStatus::Complete &&
			       scheduler.startAuthored("SceneAdd('ui_menu')", "test", 500, task).status == ScriptStatus::Complete &&
			       scheduler.activateScene("ui_menu", error);
		}
	};

	struct Frame {
		Graphics::Surface surface;

		Frame() {
			using namespace Telltale;
			surface.create(kScreenWidth, kScreenHeight, Graphics::PixelFormat::createFormatRGBA32());
		}
		~Frame() { surface.free(); }

		uint32 pixel(int x = 424, int y = 384) const {
			const byte *p = (const byte *)surface.getBasePtr(x, y);
			return (p[0] << 16) | (p[1] << 8) | p[2];
		}
	};

	static bool draw(Store &store, View &view, Frame &frame, float seconds) {
		return store.scheduler.dispatch(.125f + seconds, 500).status == Telltale::ScriptStatus::Complete &&
		       view.draw(store.scheduler, frame.surface, store.error);
	}

public:
	void test_item_cursor_uses_live_position_size_and_tint() {
		Store store;
		View view;
		Frame frame;
		TS_ASSERT(store.setup(kFlame));
		Telltale::PropertySet props;
		TS_ASSERT(Telltale::PropertySetReader::load(store, "cursor_on.prop", props, store.error));
		auto set = [&](const char *key, float value) {
			auto &p = props.entries[Telltale::Preferences::hash(key, strlen(key))];
			p.type = Telltale::PropertyValue::kFloat;
			p.components[0] = value;
		};
		set("Cursor Size", 32);
		set("Cursor Offset X", -16);
		set("Cursor Offset Y", 16);
		frame.surface.fillRect(Common::Rect(32, 32, 96, 96), 0);
		TS_ASSERT(view.drawItemCursor(store, props, frame.surface, 64, 64, store.error));
		TS_ASSERT_EQUALS(frame.pixel(47, 64), 0u);
		TS_ASSERT_EQUALS(frame.pixel(52, 64), 0xff0000u);
		auto &color = props.entries[Telltale::Preferences::hash("Cursor Color", 12)];
		color.type = Telltale::PropertyValue::kColor;
		color.components[0] = 0;
		color.components[3] = 1;
		TS_ASSERT(view.drawItemCursor(store, props, frame.surface, 64, 64, store.error));
		TS_ASSERT_EQUALS(frame.pixel(52, 64), 0u);
		set("Cursor Size", 257);
		TS_ASSERT(!view.drawItemCursor(store, props, frame.surface, 64, 64, store.error));
	}

	void test_inherited_flame_steps_with_scene_time_and_keeps_uvs_immutable() {
		Store store;
		View view;
		Frame frame;
		TS_ASSERT(store.setup(kFlame));
		TSM_ASSERT(store.error.detail.c_str(), view.load(store, store.scheduler, 0, store.error));
		const uint32 colors[] = {0xff0000, 0x00ff00, 0x0000ff, 0xffffff, 0xff0000};
		for (uint i = 0; i < ARRAYSIZE(colors); ++i) {
			for (uint j = 0; j < 2; ++j) {
				TS_ASSERT(draw(store, view, frame, i * .0625f));
				TS_ASSERT_EQUALS(frame.pixel(), colors[i]);
				TS_ASSERT_EQUALS(frame.pixel(472, 384), colors[(2 * i) % 4]);
				TS_ASSERT(view.pick(424, 384).empty());
			}
		}
	}

	void test_inline_clear_or_animation_suppresses_only_its_owners_inherited_chore() {
		for (const char *animation : {"", "idle.anm"}) {
			Store store;
			View view;
			Frame frame;
			store.inlineAnimation = animation;
			TS_ASSERT(store.setup(kFlame));
			TSM_ASSERT(store.error.detail.c_str(), view.load(store, store.scheduler, 0, store.error));
			TS_ASSERT(draw(store, view, frame, .0625f));
			TS_ASSERT_EQUALS(frame.pixel(), 0xff0000U);
			TS_ASSERT_EQUALS(frame.pixel(472, 384), 0x0000ffU);
		}
	}

	void test_paused_scene_freezes_idle_and_reloading_preserves_the_clock() {
		Store store;
		View view;
		Frame frame;
		uint32 task;
		TS_ASSERT(store.setup(kGlow));
		TS_ASSERT(view.load(store, store.scheduler, 0, store.error));
		TS_ASSERT(draw(store, view, frame, .125f));
		TS_ASSERT_EQUALS(frame.pixel(), 0xbf0000U);
		auto setTimeScale = [&](const char *source) {
			return store.scheduler.startAuthored(source, "pause", 500, task).status == Telltale::ScriptStatus::Complete;
		};
		TS_ASSERT(setTimeScale("AgentFind('test').mProps['Scene Time Scale'] = 0"));
		TS_ASSERT(draw(store, view, frame, .25f));
		TS_ASSERT_EQUALS(frame.pixel(), 0xbf0000U);
		TS_ASSERT(view.load(store, store.scheduler, 0, store.error));
		TS_ASSERT(draw(store, view, frame, .5f));
		TS_ASSERT_EQUALS(frame.pixel(), 0xbf0000U);
		TS_ASSERT(setTimeScale("AgentFind('test').mProps['Scene Time Scale'] = 1"));
		TS_ASSERT(draw(store, view, frame, .625f));
		TS_ASSERT_EQUALS(frame.pixel(), 0x400000U);
	}

	void test_invalid_idle_rate_rejects_menu_load() {
		for (float rate : {0.f, -1.f}) {
			Store store;
			View view;
			TS_ASSERT(store.setup(kGlow, rate));
			TS_ASSERT(!view.load(store, store.scheduler, 0, store.error));
			TS_ASSERT_EQUALS(store.error.resource, "test");
		}
	}

	void test_inline_glow_overrides_property_and_obeys_fixed_rate() {
		Store store;
		View view;
		Frame frame;
		TS_ASSERT(store.setup(kGlow, 2));
		TSM_ASSERT(store.error.detail.c_str(), view.load(store, store.scheduler, 0, store.error));
		TS_ASSERT(draw(store, view, frame, 0));
		TS_ASSERT_EQUALS(frame.pixel(), 0x400000U);
		TS_ASSERT(draw(store, view, frame, .0625f));
		TS_ASSERT_EQUALS(frame.pixel(), 0xbf0000U);
		TS_ASSERT(draw(store, view, frame, .5f));
		TS_ASSERT_EQUALS(frame.pixel(), 0x400000U);
	}

	void test_spark_replaces_local_pose_but_preserves_parent_and_simulation() {
		Store store;
		View view;
		Frame frame;
		TS_ASSERT(store.setup(kSpark));
		TSM_ASSERT(store.error.detail.c_str(), view.load(store, store.scheduler, 0, store.error));
		TS_ASSERT(draw(store, view, frame, .125f));
		// Parent X=1 plus animated local (.125, .25), 32 pixels per unit.
		TS_ASSERT_EQUALS(frame.pixel(476, 376), 0x800000U);
		TS_ASSERT_EQUALS(frame.pixel(), 0U);
		Telltale::AgentPose p;
		TS_ASSERT(store.scheduler.worldPose(0, 2, p, store.error));
		TS_ASSERT_EQUALS(p.position.x(), 2.75f);
		TS_ASSERT_EQUALS(p.position.y(), 0.f);
		TS_ASSERT(draw(store, view, frame, .25f));
		TS_ASSERT_EQUALS(frame.pixel(472, 368), 0U);
	}

	void test_named_highlight_and_texture_require_matching_bindings() {
		View view;
		Frame frame;
		Store good, badTarget, badTexture;
		TS_ASSERT(good.setup(kHighlight, 1, "ui_menu_content_backgroundhilight"));
		TSM_ASSERT(good.error.detail.c_str(), view.load(good, good.scheduler, 0, good.error));
		TS_ASSERT(badTarget.setup(kHighlight));
		TS_ASSERT(!view.load(badTarget, badTarget.scheduler, 0, badTarget.error));
		TS_ASSERT(badTexture.setup(kFlame, 1, "test", true));
		TS_ASSERT(!view.load(badTexture, badTexture.scheduler, 0, badTexture.error));
		TS_ASSERT(draw(good, view, frame, 2));
		TS_ASSERT_EQUALS(frame.pixel(), 0x400000U);
	}
};
