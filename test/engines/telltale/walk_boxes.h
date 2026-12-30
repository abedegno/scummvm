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
#include "telltale/walk_boxes.h"
#include "telltale/script_scheduler.h"

namespace Telltale {
struct WalkScriptTestAccess {
	static void setup(ScriptScheduler &scheduler) {
		scheduler._scenes.emplace_back();
		auto &scene = scheduler._scenes.back();
		scene.name = "logic";
		scene.active = true;
		scene.definition.filename = "logic.scene";
		scene.definition.agents.resize(2);
		scene.definition.agents[0].name = scene.definition.filename;
		scene.definition.agents[1].name = "walker";
		auto *world = scheduler.agentObject(0, 0);
		world->loaded = true;
		auto &boxes = world->properties.entries[Preferences::hash("Walk Boxes", 10)];
		boxes.type = PropertyValue::kWalkBoxesHandle;
		boxes.string = "Ramp.wbox";

		auto *walker = scheduler.agentObject(0, 1);
		walker->loaded = true;
		auto &walk = walker->properties.entries[Preferences::hash("Walk", 4)];
		walk.type = PropertyValue::kAnimOrChore;
		walk.secondary = "cycle.chore";
		auto &run = walker->properties.entries[Preferences::hash("Run", 3)];
		run.type = PropertyValue::kAnimOrChore;
		run.string = "stride.anm";
		walker->propertyDefaults = walker->properties;
	}
	static void installStride(ScriptScheduler &scheduler) {
		scheduler._scenes.front().world = true;
		auto *actor = scheduler.agentObject(0, 1);
		auto &p = actor->properties.entries;
		p[0x5204a0ae17d2876dULL] = p[Preferences::hash("Run", 3)];
		p[0x4e2881cc3cc01662ULL].type = PropertyValue::kFloat;
		p[0x06e0034d53425466ULL].type = PropertyValue::kFloat;
		p[0x06e0034d53425466ULL].components[0] = .25f;
		p[0x31c5146fa2639975ULL].type = PropertyValue::kFloat;
		p[0x31c5146fa2639975ULL].components[0] = .5f;
		p[0xc4a82f085b98f554ULL].type = PropertyValue::kSoundArray;
		for (auto name : {"left.wav", "right.wav"}) {
			p[0xc4a82f085b98f554ULL].strings.push_back(name);
			scheduler._stepLengths[name] = .25f;
		}
		scheduler._walks.emplace_back();
		auto &asset = scheduler._walks.back();
		asset.owner = actor;
		asset.cycle.file = "stride.anm";
		asset.cycle.duration = 1;
		asset.cycle.speed = 2;
		asset.cycle.contacts.push_back(.25f);
		asset.cycle.contacts.push_back(.75f);
	}

	static void setupCamera(ScriptScheduler &scheduler) {
		auto &scene = scheduler._scenes.front();
		scene.cameras.push_back(2);
		scene.cameraStack.push_back(2);
		auto *camera = scheduler.agentObject(0, 2);
		camera->localPosition.x = .25f;
		camera->localPosition.y = 2;
		camera->localPosition.z = .5f;
		camera->localRotation.x = camera->localRotation.w = .70710678f;
		camera->localRotation.y = 0;
		auto &fov = camera->properties.entries[Preferences::hash("Field of View", 13)];
		fov.type = PropertyValue::kFloat;
		fov.components[0] = 80;
	}

	static void setupTarget(ScriptScheduler &scheduler) {
		installStride(scheduler);
		auto &scene = scheduler._scenes.front();
		scene.definition.agents[1].created = true;
		scene.definition.agents.emplace_back();
		scene.definition.agents[2].name = "target";
		scene.definition.agents[2].created = true;
		auto *actor = scheduler.agentObject(0, 1);
		auto *target = scheduler.agentObject(0, 2);
		target->loaded = target->hasPosition = true;
		target->localPosition.x = 1;
		target->localPosition.z = 2;
		target->localRotation.y = 1;
		target->localRotation.w = 0;
		for (auto *object : {actor, target}) {
			auto &radius = object->properties.entries[Preferences::hash("Walk Radius", 11)];
			radius.type = PropertyValue::kFloat;
			radius.components[0] = object == target ? .5f : .75f;
		}
		auto &direction = target->properties.entries[Preferences::hash("Use Direction", 13)];
		direction.type = PropertyValue::kVector3;
		direction.components[2] = 2;
	}

	static void timeScale(ScriptScheduler &scheduler, float scale) {
		scheduler._scenes.front().timeScale = scale;
	}

	static bool cues(ScriptScheduler &scheduler, Diagnostic &error) { return scheduler.updateCues(error); }

	static bool walking(ScriptScheduler &scheduler, bool running) {
		const auto &walk = scheduler.agentObject(0, 1)->properties.entries[Preferences::hash("Walk", 4)];
		return running ? walk.string == "stride.anm" && walk.secondary.empty() :
		                 walk.string.empty() && walk.secondary == "cycle.chore";
	}
	static void leave(ScriptScheduler &scheduler) { scheduler._scenes.front().active = false; }
};
} // End of namespace Telltale


class TelltaleWalkBoxesTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using Diagnostic = Telltale::Diagnostic;
	using Point3 = Telltale::SceneInlineVector;
	using WalkBoxes = Telltale::WalkBoxes;
	using WalkHit = Telltale::WalkHit;

	// A flat square, a ramp rising to the right, and a separate platform above the square.
	struct Fixture {
		ByteBuffer data;
		uint name, triangles, vertices, normals;
		Common::Array<uint> floats;

		void word(uint32 value) { TelltaleFixtures::word(data, value); }

		void number(float value) {
			floats.push_back(data.size());
			data.resize(data.size() + 4);
			WRITE_LE_FLOAT32(data.data() + data.size() - 4, value);
		}

		void triple(float x, float y, float z) {
			number(x);
			number(y);
			number(z);
		}

		void descriptor(uint64 id, uint32 version) {
			word((uint32)id);
			word((uint32)(id >> 32));
			word(version);
		}

		void triangle(uint flags, uint normal, uint a, uint b, uint c, int left, int middle, int right, uint x, uint y, uint z) {
			word(flags);
			word(normal);
			word(0xffffffff);
			number(100000);
			word(a);
			word(b);
			word(c);
			const uint v[] = {a, b, c, a};
			const int links[] = {left, middle, right};
			const uint directions[] = {x, y, z};
			for (uint j = 0; j < 3; ++j) {
				word(v[j]);
				word(v[j + 1]);
				// Links name directed edges in triangle order.
				word(links[j] < 0 ? -1 : links[j] / 3);
				word(links[j] < 0 ? (j ? 0 : 0xfeedface) : links[j] % 3);
				word(directions[j]);
				word(0xfeedface);
			}
			word(2);
			word(3);
			word(4);
			triple(1, 2, 1.5f);
		}

		void header() {
			data.push_back(ByteBuffer((const byte *)"ERTM", 4));
			word(5);
			descriptor(0x32ea71cfb4ca38e9ULL, 0x3b10339e);
			descriptor(0xd464fe74f70ceb2cULL, 0xa9c024aa);
			descriptor(0x84283cb979d71641ULL, 0x1d4adba7);
			descriptor(0xbdd29378a22f51b0ULL, 0xf32bd7ab);
			descriptor(0xa0f08662aba0d1d1ULL, 0x55e83604);
			name = data.size();
			word(9);
			data.push_back(ByteBuffer((const byte *)"Ramp.wbox", 9));
			triangles = data.size();
		}

		Fixture(const Point3 (&points)[3], const Point3 (&directions)[4]) {
			header();
			word(1);
			triangle(0, 0, 0, 1, 2, -1, -1, -1, 1, 2, 3);
			vertices = data.size();
			word(3);
			for (const Point3 &p : points) {
				word(0);
				triple(p.x, p.y, p.z);
			}
			normals = data.size();
			word(5);
			for (const Point3 &d : directions)
				triple(d.x, d.y, d.z);
			triple(1, 0, 0);
			word(0);
		}

		explicit Fixture(bool corner = false) {
			header();
			word(corner ? 6 : 5);
			triangle(0, 0, 0, 1, 2, -1, 5, -1, 2, 3, 4);
			triangle(16, 0, 1, 3, 2, corner ? 14 : -1, 7, 1, 5, 6, 7);
			triangle(0, 1, 4, 2, 3, -1, 4, 10, 8, 2, 9);
			triangle(0, 1, 5, 4, 3, -1, 8, -1, 6, 10, 11);
			if (corner) {
				triangle(0, 0, 1, 6, 3, -1, 17, 3, 2, 3, 4);
				triangle(0, 0, 6, 7, 3, -1, -1, 13, 5, 6, 7);
			} else {
				triangle(1, 0, 6, 7, 8, -1, -1, -1, 2, 3, 4);
			}
			vertices = data.size();
			word(corner ? 8 : 9);
			word(0); triple(0, 0, 0);
			word(0); triple(0, 0, 2);
			word(0); triple(2, 0, 0);
			word(0); triple(2, 0, 2);
			word(4); triple(4, 2, 0);
			word(0); triple(4, 2, 2);
			if (corner) {
				word(0); triple(0, 0, 4);
				word(0); triple(2, 0, 4);
			} else {
				word(1); triple(0, 4, 0);
				word(1); triple(0, 4, 2);
				word(1); triple(2, 4, 0);
			}
			normals = data.size();
			word(12);
			const float d = 0.70710678f, t = 0.57735027f;
			triple(0, 1, 0);
			triple(-d, d, 0);
			triple(0, 0, 1);
			triple(d, 0, -d);
			triple(-1, 0, 0);
			triple(1, 0, 0);
			triple(0, 0, -1);
			triple(-d, 0, d);
			triple(-d, -d, 0);
			triple(t, t, -t);
			triple(-t, -t, t);
			triple(d, d, 0);
			word(0);
		}
	};

	void rejectWord(const Fixture &f, uint offset, uint32 value) {
		ByteBuffer bad = f.data;
		WRITE_LE_UINT32(bad.data() + offset, value);
		Diagnostic error;
		WalkBoxes boxes;
		TSM_ASSERT(Common::String::format("accepted offset %u value %08x", offset, value).c_str(), !boxes.parse(bad, error));
		TS_ASSERT_EQUALS(error.code, "walk_boxes_format");
		TS_ASSERT(boxes.triangles().empty());
	}

	static Point3 point(float x, float y, float z) {
		Point3 p;
		p.x = x;
		p.y = y;
		p.z = z;
		return p;
	}

	void checkPoint(const Point3 &p, float x, float y, float z) {
		TS_ASSERT_DELTA(p.x, x, 0.00001f);
		TS_ASSERT_DELTA(p.y, y, 0.00001f);
		TS_ASSERT_DELTA(p.z, z, 0.00001f);
	}

public:
	void test_geometry_and_directed_links() {
		Fixture f;
		WalkBoxes boxes;
		Diagnostic error;
		error.code = "stale";
		TS_ASSERT(boxes.parse(f.data, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(boxes.filename(), "Ramp.wbox");
		TS_ASSERT_EQUALS(boxes.vertices().size(), 9u);
		TS_ASSERT_EQUALS(boxes.vertexFlags().size(), 9u);
		TS_ASSERT_EQUALS(boxes.triangles().size(), 5u);
		TS_ASSERT_EQUALS(boxes.normals().size(), 12u);
		if (!boxes.triangles().empty()) {
			TS_ASSERT_EQUALS(boxes.vertexFlags()[4], 4u);
			TS_ASSERT_EQUALS(boxes.vertices()[4].y, 2);
			const auto &tri = boxes.triangles()[1];
			TS_ASSERT_EQUALS(tri.flags, 16u);
			TS_ASSERT_EQUALS(tri.vertex[1], 3u);
			TS_ASSERT_EQUALS(tri.neighbor[0], -1);
			TS_ASSERT_EQUALS(tri.neighbor[1], 2);
			TS_ASSERT_EQUALS(tri.neighbor[2], 0);
			TS_ASSERT_EQUALS(tri.neighborEdge[2], 1);
			TS_ASSERT_EQUALS(boxes.triangles()[0].neighborEdge[2], -1);
			TS_ASSERT_EQUALS(tri.edgeDirection[0], 5u);
			TS_ASSERT_EQUALS(tri.cornerDirection[1], 3u);
			TS_ASSERT_EQUALS(tri.cornerScale[2], 1.5f);
			TS_ASSERT_DELTA(boxes.normals()[boxes.triangles()[2].normal].x, -0.7071f, 0.0001f);
		}
	}

	void test_truncation_and_trailing_bytes_preserve_the_previous_mesh() {
		WalkBoxes boxes;
		Diagnostic error;
		Fixture f;
		TS_ASSERT(boxes.parse(f.data, error));
		f.data[f.name + 4] = 'L';
		for (uint i = 0; i < f.data.size(); ++i) {
			TS_ASSERT(!boxes.parse(ByteBuffer(f.data.data(), i), error));
			TS_ASSERT(!error.detail.empty());
			TS_ASSERT_EQUALS(boxes.filename(), "Ramp.wbox");
			TS_ASSERT_EQUALS(boxes.triangles().size(), 5u);
		}
		f.data.push_back(0);
		TS_ASSERT(!boxes.parse(f.data, error));
		TS_ASSERT_EQUALS(boxes.filename(), "Ramp.wbox");
	}

	void test_checked_header_and_counts() {
		Fixture f;
		for (uint i = 0; i < f.name; i += 4)
			rejectWord(f, i, 0);
		for (uint at : {f.name, f.triangles, f.vertices, f.normals}) {
			rejectWord(f, at, 0);
			rejectWord(f, at, 0xffffffff);
		}
		for (byte bad : {'/', ':', '\0', '\t', '\x7f', '\xff'}) {
			WalkBoxes boxes;
			Diagnostic error;
			f.data[f.name + 5] = bad;
			TS_ASSERT(!boxes.parse(f.data, error));
		}
	}

	void test_reject_inconsistent_or_unpaired_edges() {
		Fixture f;
		const uint first = f.triangles + 4, edge = first + 28, shared = edge + 24;
		rejectWord(f, first, 2);
		rejectWord(f, first + 4, 12);
		rejectWord(f, first + 8, 0);
		rejectWord(f, first + 12, 0);
		rejectWord(f, first + 16, 9);
		rejectWord(f, edge, 1);
		rejectWord(f, edge + 4, 2);
		rejectWord(f, edge + 8, 0xfffffffe);
		rejectWord(f, edge + 12, 3);
		rejectWord(f, edge + 16, 12);
		rejectWord(f, edge + 20, 0);
		for (uint wrong : {0u, 2u, 5u, 0xffffffffu})
			rejectWord(f, shared + 8, wrong);
		for (uint wrong : {0u, 1u, 3u, 0xfeedfaceu})
			rejectWord(f, shared + 12, wrong);
		rejectWord(f, first + 100, 12);
		rejectWord(f, f.vertices + 4, 2);
		rejectWord(f, f.data.size() - 4, 1);
		// An interior seam can't be hidden by deleting the links in both directions.
		WRITE_LE_UINT32(f.data.data() + shared + 8, 0xffffffff);
		rejectWord(f, shared + 124 + 24 + 8, 0xffffffff);
	}

	void test_reject_invalid_geometry_and_nonfinite_values() {
		Fixture f;
		for (uint offset : f.floats)
			for (uint32 bits : {1u, 0x80000001u, 0x7fc00001u, 0xff800000u, 0x7f800000u, 0x7f7fffffu})
				rejectWord(f, offset, bits);
		const uint first = f.triangles + 4;
		rejectWord(f, first + 112, 0); // Invalid corner scale
		rejectWord(f, first + 4, 1); // Wrong surface normal
		rejectWord(f, first + 28 + 16, 6); // Reversed edge direction
		rejectWord(f, f.normals + 4 + 4, 0); // Zero-length normal
		rejectWord(f, f.vertices + 4 + 16 + 12, 0); // Collapsed edge
		rejectWord(f, f.vertices + 4 + 16 + 12, 0xc0000000); // Wrong winding
	}

	class Store : public Telltale::ResourceStore {
		ByteBuffer _archive;
	public:
		~Store() { close(); }
		bool add(const char *name, const ByteBuffer &payload, Diagnostic &error) {
			_archive = TelltaleFixtures::fixture(name, "empty", 0, payload.size());
			_archive.resize(_archive.size() - 3);
			_archive.push_back(payload);
			WRITE_LE_UINT32(_archive.data() + 20, payload.size());
			return mount("Test", TelltaleFixtures::open(_archive, error), error);
		}
	};

	void test_walk_to_object_waits_for_the_projected_destination_in_scene_time() {
		using namespace Telltale;
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		WalkScriptTestAccess::setup(scheduler);
		WalkScriptTestAccess::setupTarget(scheduler);
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			w = AgentFind("walker")
			local pos = PathAgentGetUsePosition(w,AgentFind("target"))
			assert(pos.x==1 and pos.y==0 and pos.z==.75)
			assert(not pcall(PathAgentGetUsePosition, w, {}))
			assert(not pcall(PathAgentTo, w, {x=1,y=0,z=0/0}))
			PathAgentToAndWait(w,pos)
			assert(not PathAgentIsPathing(w))
			local here = AgentGetPos(w)
			assert(here.x==1 and here.y==0 and here.z==.75)
		)lua", "walk to object", 1200, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Yielded);
		TS_ASSERT(scheduler.dispatch(.25f, 500).status == ScriptStatus::Yielded);
		WalkScriptTestAccess::timeScale(scheduler, 0);
		TS_ASSERT(scheduler.dispatch(2, 500).status == ScriptStatus::Yielded);
		uint32 observer;
		result = scheduler.startAuthored(R"lua(
			assert(PathAgentIsPathing(w))
			local p = AgentGetPos(w)
			assert(math.abs(p.x-.4)<.001 and math.abs(p.z-.3)<.001)
			PathAgentSetSpeedScale(w,2)
		)lua", "paused path", 500, observer);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Complete);
		WalkScriptTestAccess::timeScale(scheduler, 1);
		TS_ASSERT(scheduler.dispatch(2.18f, 500).status == ScriptStatus::Yielded);
		result = scheduler.dispatch(2.19f, 500);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Complete);
	}

	void test_path_interruption_releases_only_the_old_waiter_and_disconnected_paths_do_not_teleport() {
		using namespace Telltale;
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		WalkScriptTestAccess::setup(scheduler);
		WalkScriptTestAccess::setupTarget(scheduler);
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			w = AgentFind("walker")
			PathAgentToAndWait(w,{x=0,y=4,z=1})
			assert(not PathAgentIsPathing(w) and AgentGetPos(w).y==0)
			PathAgentToAndWait(w,{x=4,y=2,z=1})
			assert(PathAgentIsPathing(w))
		)lua", "first", 800, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Yielded);
		uint32 other;
		result = scheduler.startAuthored("PathAgentTo(w,{x=0,y=0,z=2})", "second", 400, other);
		TS_ASSERT(result.status == ScriptStatus::Complete);
		result = scheduler.dispatch(.25f, 500);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Complete);
		result = scheduler.startAuthored("PathAgentStop(w) assert(not PathAgentIsPathing(w))", "stop", 300, other);
		TS_ASSERT(result.status == ScriptStatus::Complete);
		scheduler.dispatch(3, 500);
		result = scheduler.startAuthored("assert(AgentGetPos(w).z==.5)", "stopped", 300, other);
		TS_ASSERT(result.status == ScriptStatus::Complete);
	}

	void test_walk_mesh_edits_affect_projection_and_interrupt_paths_without_replacing_handles() {
		using namespace Telltale;
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		WalkScriptTestAccess::setup(scheduler);
		WalkScriptTestAccess::setupTarget(scheduler);
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			local mesh = PathAgentGetWalkBoxes("walker")
			local scene = SceneFind("logic")
			local pt = {x=.25,y=0,z=.25}
			PathAgentTo("walker",{x=4,y=2,z=1})
			assert(not pcall(WalkBoxesDisableTri,scene,-1))
			assert(not pcall(WalkBoxesDisableTri,scene,1.5))
			assert(not pcall(WalkBoxesDisableTri,scene,5))
			assert(not pcall(WalkBoxesDisableAreaAroundAgent,scene,"missing"))
			assert(PathAgentIsPathing("walker"))
			WalkBoxesDisableTri(scene,0)
			assert(not PathAgentIsPathing("walker"))
			assert(WalkBoxesPosOnWalkBoxes(pt,0,mesh).x == 1)
			WalkBoxesEnableAll("logic")
			assert(WalkBoxesPosOnWalkBoxes(pt,0,mesh).x == .25)
			WalkBoxesDisableAreaAroundAgent("logic","target")
			assert(WalkBoxesPosOnWalkBoxes(AgentGetPos("target"),0,mesh).z < 2)
			WalkBoxesEnableAll(scene)
			assert(WalkBoxesPosOnWalkBoxes(AgentGetPos("target"),0,mesh).z == 2)
		)lua", "runtime walk restrictions", 2500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Complete);
		WalkScriptTestAccess::setupCamera(scheduler);
		result = scheduler.startAuthored(R"lua(
			local mesh = PathAgentGetWalkBoxes("walker")
			local scene = AgentGetScene("walker")
			assert(not pcall(WalkBoxesGetClickPos, mesh, "missing"))
			local p = WalkBoxesGetClickPos(mesh,scene)
			assert(math.abs(p.x-.25)<.001 and p.y==0 and math.abs(p.z-.5)<.001)
			local pos = {x=.125,y=0,z=.75}
			local cursor = CameraGetScreenPosFromWorldPos("target",pos)
			cursor.z = 0
			CursorSetPos(cursor)
			p = WalkBoxesGetClickPos(mesh,scene)
			assert(math.abs(p.x-.125)<.001 and math.abs(p.z-.75)<.001)
			cursor = CameraGetScreenPosFromWorldPos("target",{x=-.1,y=0,z=.75})
			cursor.z = 0
			CursorSetPos(cursor)
			p = WalkBoxesGetClickPos(mesh,scene)
			assert(p and math.abs(p.x)<.001 and p.z>.7 and p.z<.8)
		)lua", "screen to walk mesh", 1200, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == ScriptStatus::Complete);
	}

	void test_change_walk_mesh_validates_before_switching() {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		Telltale::WalkScriptTestAccess::setup(scheduler);
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			local scene=SceneFind("logic")
			local old=PathAgentGetWalkBoxes("walker")
			SceneSetWalkBoxes(scene, "Ramp")
			SceneSetWalkBoxes("logic.scene", "ramp.wbox")
			assert(not pcall(SceneSetWalkBoxes, "other.scene", "Ramp"))
			assert(not pcall(SceneSetWalkBoxes, "logic.scene"..string.char(0), "Ramp"))
			for _,bad in ipairs({"missing","../ramp","",{},3,"ramp"..string.char(0)}) do
				assert(not pcall(SceneSetWalkBoxes,scene,bad))
			end
			assert(not pcall(SceneSetWalkBoxes,"missing","Ramp"))
			local point={x=3,y=0,z=1}
			assert(WalkBoxesPosOnWalkBoxes(point,0,old).y==.5)
			SceneSetWalkBoxes("logic", "ramp.wbox")
			assert(WalkBoxesPosOnWalkBoxes(point,0,PathAgentGetWalkBoxes("walker")).y==.5)
		)lua", "change deck", 1600, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
	}

	void test_activating_an_added_scene_with_walk_boxes_prepares_a_world() {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		Telltale::WalkScriptTestAccess::setup(scheduler);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.scenes().front().world);
	}

	void test_script_projection_requires_a_live_scene_resource() {
		Store store;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		Telltale::WalkScriptTestAccess::setup(scheduler);
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			box = PathAgentGetWalkBoxes(AgentFind("walker"))
			local project = WalkBoxesPosOnWalkBoxes
			point = {x=3,y=0,z=1}
			local v = project(point,0,box,1)
			assert(v.x==2.5 and v.y==.5 and v.z==1)
			local b = PathAgentGetWalkBoxes("walker")
			assert(project(point,0,b).y==.5)
			local flat = project({x=.5,y=2.3e-41,z=.5},0,b,1)
			assert(flat.y==0 and flat.x==.5 and flat.z==.5)
			assert(not pcall(project,point,1,b))
			assert(not pcall(project,point,0,{}))
			assert(not pcall(project,point,0,b,2))
		)lua", "walk projection", 1600, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
		Telltale::WalkScriptTestAccess::leave(scheduler);
		result = scheduler.startAuthored("assert(not pcall(WalkBoxesPosOnWalkBoxes,point,0,box,1))", "stale", 400, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
	}

	void test_script_walk_and_run_handles_restore_authored_defaults() {
		Diagnostic error;
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error));
		Telltale::WalkScriptTestAccess::setup(scheduler);
		uint32 id;
		auto result = scheduler.startAuthored(R"lua(
			props = AgentFind("walker").mProps
			assert(props.Walk and props.Run)
			local function set(value) props.Walk=value end
			assert(not pcall(set,{}))
			assert(not pcall(set,PathAgentGetWalkBoxes("walker")))
			assert(not pcall(set,"other.anm"))
			assert(not pcall(WalkBoxesPosOnWalkBoxes,{x=0,y=0,z=0},0,props.Run))
			props.Walk = props.Run
		)lua", "run", 1600, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(Telltale::WalkScriptTestAccess::walking(scheduler, true));
		result = scheduler.startAuthored("PropertyRemove(props,'Walk')", "walk", 400, id);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
		TS_ASSERT(Telltale::WalkScriptTestAccess::walking(scheduler, false));
	}

	void test_script_distance_drives_motion_and_footsteps_across_a_counter_reset() {
		using Access = Telltale::WalkScriptTestAccess;
		using Status = Telltale::ScriptStatus;
		Diagnostic error;
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error));
		Access::setup(scheduler);
		Access::installStride(scheduler);
		uint32 id;
		Common::Array<Telltale::ScriptScheduler::Motion> motions;
		auto tick = [&](float time, const char *script) {
			TS_ASSERT(scheduler.dispatch(time, 500).status == Status::Complete);
			auto result = scheduler.startAuthored(script, "travel", 500, id);
			TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
			TS_ASSERT(Access::cues(scheduler, error));
			scheduler.motions(0, motions);
		};
		tick(.25f, "p=AgentFind('walker').mProps d='Distance Traveled' p[d]=.5");
		const auto &sounds = scheduler.activeCues();
		TS_ASSERT_EQUALS(sounds.size(), 1u);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		if (sounds.empty() || motions.empty())
			return;
		TS_ASSERT_EQUALS(sounds.front().member, "left.wav");
		TS_ASSERT_EQUALS(sounds.front().gain, .5f);
		TS_ASSERT_EQUALS(motions.front().time, .25f);
		const uint32 first = sounds.front().playback;
		tick(.375f, "p[d]=0");
		TS_ASSERT_EQUALS(sounds.size(), 1u);
		if (sounds.empty() || motions.empty())
			return;
		TS_ASSERT_EQUALS(sounds.front().playback, first);
		TS_ASSERT_EQUALS(sounds.front().elapsed, .125f);
		TS_ASSERT_EQUALS(motions.front().contribution, .5f);
		tick(.625f, "p[d]=1");
		TS_ASSERT_EQUALS(sounds.size(), 1u);
		if (sounds.empty() || motions.empty())
			return;
		TS_ASSERT_DIFFERS(sounds.front().playback, first);
		TS_ASSERT_EQUALS(sounds.front().member, "right.wav");
		TS_ASSERT_EQUALS(motions.front().time, .75f);
		tick(.875f, "p['Footsteps - Volume Adjust']=0 p[d]=2");
		TS_ASSERT(sounds.empty());
		TS_ASSERT_EQUALS(motions.size(), 1u);
		tick(1.125f, "p[d]=2");
		TS_ASSERT(sounds.empty());
		TS_ASSERT(motions.empty());
	}

	void test_checked_load_requires_matching_internal_filename() {
		Store store, other;
		WalkBoxes boxes;
		Diagnostic error;
		TS_ASSERT(store.add("ramp.wbox", Fixture().data, error));
		TS_ASSERT(other.add("other.wbox", Fixture().data, error));
		TS_ASSERT(boxes.load(store, "RAMP.WBOX", error));
		for (const char *name : {"../ramp.wbox", "ramp.mesh", "missing.wbox", ".wbox"}) {
			TS_ASSERT(!boxes.load(store, name, error));
			TS_ASSERT_EQUALS(error.resource, name);
		}
		TS_ASSERT(!boxes.load(other, "other.wbox", error));
		TS_ASSERT_EQUALS(error.resource, "other.wbox");
		TS_ASSERT_EQUALS(boxes.filename(), "Ramp.wbox");
	}

	void test_nearest_point_projects_onto_faces_edges_and_corners() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(!boxes.nearestPoint(point(0, 0, 0), hit));
		TS_ASSERT(boxes.parse(Fixture().data, error));
		TS_ASSERT(boxes.nearestPoint(point(3, 0, 1), hit));
		checkPoint(hit.position, 2.5f, 0.5f, 1);
		TS_ASSERT_EQUALS(hit.triangle, 2u);
		TS_ASSERT_DELTA(hit.distance, 0.70710678f, 0.00001f);
		TS_ASSERT(boxes.nearestPoint(point(1, 0, -2), hit));
		checkPoint(hit.position, 1, 0, 0);
		TS_ASSERT_EQUALS(hit.distance, 2);
		TS_ASSERT(boxes.nearestPoint(point(-1, -1, -1), hit));
		checkPoint(hit.position, 0, 0, 0);
		TS_ASSERT(boxes.nearestPoint(point(0.25f, 3, 0.25f), hit));
		checkPoint(hit.position, 0.25f, 4, 0.25f);
		TS_ASSERT_EQUALS(hit.triangle, 4u);
	}

	void test_elevation_uses_closest_height_at_fixed_horizontal_coordinates() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		TS_ASSERT(boxes.elevation(point(3, -1, 0.5f), hit));
		checkPoint(hit.position, 3, 1, 0.5f);
		TS_ASSERT_EQUALS(hit.distance, 2);
		TS_ASSERT(boxes.elevation(point(0.5f, 6, 0.5f), hit));
		checkPoint(hit.position, 0.5f, 4, 0.5f);
		TS_ASSERT(boxes.elevation(point(0.5f, 1, 0.5f), hit));
		checkPoint(hit.position, 0.5f, 0, 0.5f);
		TS_ASSERT(!boxes.elevation(point(1, 0, -1), hit));
		checkPoint(hit.position, 0.5f, 0, 0.5f);
	}

	void test_click_can_reach_an_edge_outside_the_walk_mesh() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		auto down = point(0, -2, 0);
		TS_ASSERT(boxes.clickPosition(point(.5f, 5, .5f), down, hit));
		checkPoint(hit.position, .5f, 4, .5f);
		TS_ASSERT(boxes.clickPosition(point(-1, 2, .5f), down, hit));
		checkPoint(hit.position, 0, 0, .5f);
		TS_ASSERT_DELTA(hit.distance, sqrt(5.), .00001);
		TS_ASSERT(!boxes.clickPosition(point(0, -1, 0), down, hit));
		TS_ASSERT(!boxes.clickPosition(point(0, 1, 0), point(0, 0, 0), hit));
		checkPoint(hit.position, 0, 0, .5f);
	}

	void test_two_sided_raycast_returns_the_nearest_forward_contact() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		TS_ASSERT(boxes.raycast(point(0, 3, 0.5f), point(6, -4, 0), hit));
		checkPoint(hit.position, 3, 1, 0.5f);
		TS_ASSERT_DELTA(hit.distance, 3.60555128f, 0.00001f);
		TS_ASSERT(boxes.raycast(point(0.5f, 5, 0.5f), point(0, -2, 0), hit));
		checkPoint(hit.position, 0.5f, 4, 0.5f);
		TS_ASSERT(boxes.raycast(point(0.5f, -1, 0.5f), point(0, 1, 0), hit));
		checkPoint(hit.position, 0.5f, 0, 0.5f);
		TS_ASSERT(boxes.raycast(point(1, 1, 1), point(0, -1, 0), hit));
		checkPoint(hit.position, 1, 0, 1);
		TS_ASSERT_EQUALS(hit.triangle, 0u);
		TS_ASSERT(!boxes.raycast(point(1, 5, 1), point(0, 1, 0), hit));
		TS_ASSERT(!boxes.raycast(point(1, 5, 1), point(0, 0, 0), hit));
		TS_ASSERT(!boxes.raycast(point(1, 5, 1), point(0, 0, 1), hit));
		checkPoint(hit.position, 1, 0, 1);
		TS_ASSERT_EQUALS(hit.distance, 1);
	}

	void test_invalid_queries_leave_the_hit_unchanged() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		hit.position = point(1, 2, 3);
		hit.distance = 8;
		hit.triangle = 2;
		for (uint32 bits : {1u, 0x80000001u, 0x7fc00001u, 0xff800000u, 0x7f800000u, 0x7f7fffffu}) {
			float bad;
			memcpy(&bad, &bits, sizeof(bad));
			TS_ASSERT(!boxes.nearestPoint(point(bad, 1, 1), hit));
			TS_ASSERT(!boxes.elevation(point(1, bad, 1), hit));
			TS_ASSERT(!boxes.raycast(point(1, 1, bad), point(0, -1, 0), hit));
			TS_ASSERT(!boxes.raycast(point(1, 1, 1), point(0, bad, 0), hit));
		}
		checkPoint(hit.position, 1, 2, 3);
		TS_ASSERT_EQUALS(hit.distance, 8);
		TS_ASSERT_EQUALS(hit.triangle, 2u);
	}

	void test_disabled_walk_faces_do_not_route_or_pick_and_can_be_restored() {
		WalkBoxes boxes;
		Diagnostic error;
		Common::Array<Point3> path;
		Telltale::WalkHit hit;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		const auto start = point(.25f, 0, .25f), end = point(3, 1, 1), blocked = point(1.5f, 0, 1.5f);
		TS_ASSERT(boxes.disableArea(blocked, .2f));
		TS_ASSERT(!boxes.disableArea(blocked, .2f));
		TS_ASSERT(!boxes.findPath(start, end, path));
		TS_ASSERT(!boxes.elevation(blocked, hit));
		TS_ASSERT(!boxes.raycast(point(1.5f, 2, 1.5f), point(0, -1, 0), hit));
		TS_ASSERT(boxes.clickPosition(point(1.5f, 2, 1.5f), point(0, -1, 0), hit));
		TS_ASSERT_DIFFERS(hit.triangle, 1u);
		TS_ASSERT(boxes.nearestPoint(blocked, hit));
		TS_ASSERT_DIFFERS(hit.triangle, 1u);
		TS_ASSERT(boxes.enableAll());
		TS_ASSERT(!boxes.enableAll());
		TS_ASSERT(boxes.findPath(start, end, path));
		TS_ASSERT(boxes.elevation(blocked, hit));
		TS_ASSERT_EQUALS(hit.triangle, 1u);
		TS_ASSERT_EQUALS(boxes.triangles()[1].flags, 16u);
		TS_ASSERT(!boxes.disableTriangle(5));
	}

	void test_path_snaps_endpoints_and_follows_the_ramp() {
		WalkBoxes boxes;
		Diagnostic error;
		Common::Array<Point3> path;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		TS_ASSERT(boxes.findPath(point(-3, 0, 0.5f), point(3.75f, 1.75f, 0.5f), path));
		TS_ASSERT_EQUALS(path.size(), 3u);
		if (path.size() == 3) {
			checkPoint(path[0], 0, 0, 0.5f);
			checkPoint(path[1], 2, 0, 0.5f);
			checkPoint(path[2], 3.75f, 1.75f, 0.5f);
		}
		TS_ASSERT(boxes.findPath(point(1.75f, 0, 1), point(0.25f, 0, 0.5f), path));
		TS_ASSERT_EQUALS(path.size(), 2u);
		TS_ASSERT(boxes.findPath(point(1, 0, 1), point(1, 0, 1), path));
		TS_ASSERT_EQUALS(path.size(), 1u);
	}

	void test_path_obeys_concave_boundaries() {
		WalkBoxes boxes;
		Diagnostic error;
		Common::Array<Point3> path;
		TS_ASSERT(boxes.parse(Fixture(true).data, error));
		TS_ASSERT(boxes.findPath(point(1.5f, 0, 3.5f), point(3.5f, 1.5f, 1.5f), path));
		TS_ASSERT_EQUALS(path.size(), 3u);
		if (path.size() == 3)
			checkPoint(path[1], 2, 0, 2);
	}

	void test_path_cannot_cross_to_the_unconnected_platform() {
		WalkBoxes boxes;
		Diagnostic error;
		Common::Array<Point3> path;
		path.push_back(point(1, 2, 3));
		TS_ASSERT(boxes.parse(Fixture().data, error));
		TS_ASSERT(!boxes.findPath(point(0.5f, 0, 0.5f), point(0.5f, 4, 0.5f), path));
		TS_ASSERT(!boxes.findPath(point(0.5f, 0, 0.5f), point(1e30f, 0, 0), path));
		TS_ASSERT_EQUALS(path.size(), 1u);
		if (!path.empty())
			checkPoint(path[0], 1, 2, 3);
	}

	void test_path_preserves_distinct_endpoints_even_when_close() {
		WalkBoxes boxes;
		Diagnostic error;
		Common::Array<Point3> path;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		const Point3 start = point(0, 0, 0), end = point(0.0000005f, 0, 0);
		TS_ASSERT(boxes.findPath(start, end, path));
		TS_ASSERT_EQUALS(path.size(), 2u);
		if (path.size() == 2) {
			TS_ASSERT_EQUALS(path.front().x, start.x);
			TS_ASSERT_EQUALS(path.back().x, end.x);
		}
	}

	void test_reject_repeated_or_missing_vertex_indices_even_when_edges_match() {
		Fixture f;
		const uint tri = f.triangles + 4;
		for (uint32 wrong : {1u, 9u, 0xffffffffu}) {
			WRITE_LE_UINT32(f.data.data() + tri + 16, wrong);
			WRITE_LE_UINT32(f.data.data() + tri + 28, wrong);
			rejectWord(f, tri + 28 + 2 * 24 + 4, wrong);
		}
	}

	void test_rays_from_sloped_triangle_vertices_hit_at_the_origin() {
		const Point3 vertices[] = {point(0, 0.1f, 0), point(0.3f, 0.2f, 1.7f), point(1.3f, 0.4f, 0.45f)};
		const Point3 directions[] = {
			point(-0.21863419f, 0.97562563f, -0.01880724f), point(0.17349448f, 0.05783149f, 0.98313538f),
			point(0.61987569f, 0.12397515f, -0.77484469f), point(-0.92328707f, -0.21306626f, -0.31959937f)
		};
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture(vertices, directions).data, error));
		for (Point3 vertex : vertices) {
			for (float y : {-1.f, 1.f}) {
				const Point3 direction = point(0, y, 0);
				TS_ASSERT(boxes.raycast(vertex, direction, hit));
				TS_ASSERT_EQUALS(hit.distance, 0);
				checkPoint(hit.position, vertex.x, vertex.y, vertex.z);
				Point3 away = vertex;
				away.y += y * 0.000001f;
				TS_ASSERT(!boxes.raycast(away, direction, hit));
			}
		}
	}

	void test_short_edge_does_not_expand_the_triangle_footprint() {
		const Point3 vertices[] = {point(0, 0, 0), point(0, 0, 2e-9f), point(1000, 0, 0)};
		const Point3 directions[] = {point(0, 1, 0), point(0, 0, 1), point(1, 0, -2e-12f), point(-1, 0, 0)};
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture(vertices, directions).data, error));
		const Point3 outside = point(-0.01f, 0, 0);
		TS_ASSERT(boxes.nearestPoint(outside, hit));
		checkPoint(hit.position, 0, 0, 0);
		TS_ASSERT_DELTA(hit.distance, 0.01f, 0.000001f);
		TS_ASSERT(!boxes.elevation(outside, hit));
		TS_ASSERT(!boxes.raycast(point(-0.01f, 1, 0), point(0, -1, 0), hit));
		TS_ASSERT(boxes.raycast(point(5, 1, 1e-9f), point(0, -1, 0), hit));
		TS_ASSERT(!boxes.raycast(point(5, 1e-14f, 1e-9f), point(0, 1, 0), hit));
	}

	void test_queries_stop_at_a_sharp_triangle_tip() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		for (float z : {0.f, 1.f}) {
			const float d = z ? 0.70710678f : 1.f;
			const Point3 vertices[] = {point(0, 0, 0), point(-2e-9f * z, 0, 2e-9f), point(1000, 0, 1000 * z)};
			const Point3 directions[] = {point(0, 1, 0), point(-z * d, 0, d), point(d, 0, z * d), point(-d, 0, -z * d)};
			TS_ASSERT(boxes.parse(Fixture(vertices, directions).data, error));
			for (float x : {999.99994f, 1000.f}) {
				TS_ASSERT(boxes.raycast(point(x, 1, x * z), point(0, -1, 0), hit));
				checkPoint(hit.position, x, 0, x * z);
			}
			for (float x : {1000.00006f, 1000.1f}) {
				Point3 beyond = point(x, 0, x * z);
				TS_ASSERT(boxes.nearestPoint(beyond, hit));
				checkPoint(hit.position, 1000, 0, 1000 * z);
				TS_ASSERT_DELTA(hit.distance, (x - 1000) / d, 0.000001f);
				TS_ASSERT(!boxes.elevation(beyond, hit));
				TS_ASSERT(!boxes.raycast(point(x, 1, x * z), point(0, -1, 0), hit));
			}
		}
	}

	void test_glancing_ray_crosses_the_plane_far_beyond_the_mesh() {
		WalkBoxes boxes;
		WalkHit hit;
		Diagnostic error;
		TS_ASSERT(boxes.parse(Fixture().data, error));
		TS_ASSERT(!boxes.raycast(point(0, 1048576, 0), point(1, -1.f / (1ULL << 43), 1), hit));
	}
};
