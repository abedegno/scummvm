#include <cxxtest/TestSuite.h>
#include "test/engines/telltale/fixtures.h"
#include "telltale/scenes.h"
#include "telltale/scene_inline.h"
#include "telltale/preferences.h"
#include "telltale/property_sets.h"

class TelltaleSceneTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using SceneDefinition = Telltale::SceneDefinition;
	using SceneReader = Telltale::SceneReader;
	using Diagnostic = Telltale::Diagnostic;
	static void str(ByteBuffer &b, const char *s, uint32 n) {
		TelltaleFixtures::word(b, n);
		b.push_back(ByteBuffer((const byte *)s, n));
	}
	static void record(ByteBuffer &b, const char *name, uint32 nameLen, const char *prop = nullptr) {
		str(b, name, nameLen);
		TelltaleFixtures::word(b, 1);
		TelltaleFixtures::word(b, 1);
		TelltaleFixtures::word(b, prop ? 1 : 0);
		if (prop) str(b, prop, strlen(prop));
		TelltaleFixtures::word(b, 12);
		for (int i = 0; i < 8; ++i) b.push_back(0x40 + i);
	}
	static void compactRecord(ByteBuffer &b, const char *name) {
		str(b, name, 1);
		TelltaleFixtures::word(b, 1);
		TelltaleFixtures::word(b, 1);
		TelltaleFixtures::word(b, 0);
		TelltaleFixtures::word(b, 4);
	}
	static ByteBuffer scene(const char *name = "logic.scene", const char *parent = nullptr,
	                        const char *second = "logic.scene") {
		ByteBuffer b((const byte *)"ERTM", 4);
		TelltaleFixtures::word(b, 6);
		for (int i = 0; i < 72; ++i) b.push_back(i + 1);
		b.push_back('1');
		str(b, name, strlen(name));
		TelltaleFixtures::word(b, parent ? 1 : 0);
		if (parent) str(b, parent, strlen(parent));
		for (int i = 0; i < 17; ++i) b.push_back(0x80 + i);
		uint body = b.size();
		TelltaleFixtures::word(b, 0);
		TelltaleFixtures::word(b, 2);
		record(b, "logic_game", 10, "logic_game.prop");
		record(b, second, strlen(second));
		WRITE_LE_UINT32(b.data() + body, b.size() - body);
		return b;
	}
	static ByteBuffer countedScene(uint32 parents, uint32 props, uint32 variant = 1) {
		const char *parentNames[] = {"left.scene", "right.scene"};
		const char *propNames[] = {"first.prop", "second.prop", "third.prop"};
		ByteBuffer b = scene();
		b.resize(96);
		TelltaleFixtures::word(b, parents);
		for (uint i = 0; i < parents; ++i)
			str(b, parentNames[i], strlen(parentNames[i]));
		for (uint i = 0; i < 17; ++i)
			b.push_back(0);
		uint body = b.size();
		TelltaleFixtures::word(b, 0);
		TelltaleFixtures::word(b, 1);
		str(b, "a", 1);
		TelltaleFixtures::word(b, 1);
		TelltaleFixtures::word(b, variant);
		TelltaleFixtures::word(b, props);
		for (uint i = 0; i < props; ++i)
			str(b, propNames[i], strlen(propNames[i]));
		TelltaleFixtures::word(b, 4);
		WRITE_LE_UINT32(b.data() + body, b.size() - body);
		return b;
	}
	struct AgentFixture {
		const char *name;
		const char *prop;
		uint32 inlineWord;
	};
	struct Graph : Telltale::ResourceStore {
		ByteBuffer table, payload, archive;
		uint count = 0;
		void add(const char *name, std::initializer_list<const char *> parents,
		         std::initializer_list<AgentFixture> agents, uint padding = 0, const ByteBuffer *fields = nullptr) {
			using namespace TelltaleFixtures;
			ByteBuffer b = scene();
			b.resize(81);
			str(b, name, strlen(name));
			word(b, parents.size());
			for (const char *parent : parents)
				str(b, parent, strlen(parent));
			for (uint i = 0; i < 17; ++i) b.push_back(0);
			uint body = b.size();
			word(b, 0);
			word(b, agents.size());
			for (const AgentFixture &agent : agents) {
				str(b, agent.name, strlen(agent.name));
				word(b, 1);
				word(b, 1);
				word(b, agent.prop ? 1 : 0);
				if (agent.prop) str(b, agent.prop, strlen(agent.prop));
				if (fields) {
					word(b, fields->size() + 4);
					b.push_back(*fields);
				} else {
					word(b, 8 + padding);
					word(b, agent.inlineWord);
					b.resize(b.size() + padding);
				}
			}
			WRITE_LE_UINT32(b.data() + body, b.size() - body);
			member(name, b);
		}
		void member(const char *name, const ByteBuffer &b) {
			TelltaleFixtures::record(table, name, payload.size(), b.size());
			payload.push_back(b);
			++count;
		}
		bool finish(Diagnostic &error) {
			using namespace TelltaleFixtures;
			for (uint32 v : {7u,0u,2u,1u,0u,uint32(payload.size()),0u,0u,1u,1u,1u,uint32(table.size()+8)})
				word(archive, v);
			word(archive, 0);
			word(archive, count);
			archive.push_back(table);
			archive.push_back(payload);
			return mount("graph", TelltaleFixtures::open(archive, error), error);
		}
	};
	static void hash(ByteBuffer &bytes, uint64 value) {
		TelltaleFixtures::word(bytes, value & 0xffffffff);
		TelltaleFixtures::word(bytes, value >> 32);
	}
	static ByteBuffer cameraFields(uint32 scale, bool complete, uint64 symbol = 0) {
		using namespace TelltaleFixtures;
		ByteBuffer bytes;
		word(bytes, complete ? 4 : 1);
		hash(bytes, 0xbae4cbd77f139a91ULL); // Floats.
		word(bytes, complete ? 2 : 1);
		hash(bytes, 0x5da54d14fd6ff2e8ULL); // Global scale.
		word(bytes, scale);
		if (complete) {
			hash(bytes, 0x284a26cda9e45d2dULL); // FOV.
			word(bytes, 0x41f00000);
			hash(bytes, 0x004f023463d89fb0ULL);
			word(bytes, 1);
			hash(bytes, 0x990221055fe50803ULL);
			hash(bytes, symbol);
			hash(bytes, 0x394c43af4ff52c94ULL);
			word(bytes, 1);
			hash(bytes, 0xa1fb3b4404d8c439ULL);
			word(bytes, 0x3f800000);
			word(bytes, 0);
			word(bytes, 0);
			hash(bytes, 0x62c9e560c8dcec67ULL);
			word(bytes, 1);
			hash(bytes, 0x53f29be330d2d613ULL);
			for (uint i = 0; i < 3; ++i)
				word(bytes, 0);
			word(bytes, 0x3f800000);
		}
		return bytes;
	}
	static ByteBuffer oneJointSkeleton() {
		using TelltaleFixtures::word;
		ByteBuffer bytes((const byte *)"ERTM", 4);
		word(bytes, 5);
		hash(bytes, 0x26d936f7ff759d39ULL);
		word(bytes, 0x5811e27b);
		hash(bytes, 0xe9fa4a9e9d453359ULL);
		word(bytes, 0xd0e5f6fc);
		hash(bytes, 0x004f023463d89fb0ULL);
		word(bytes, 0x8472f3d3);
		hash(bytes, 0x634167ee598932b9ULL);
		word(bytes, 0x4538b540);
		hash(bytes, 0x84283cb979d71641ULL);
		word(bytes, 0x1d4adba7);
		word(bytes, 1);
		hash(bytes, 17);
		hash(bytes, 0x7dc5f26128ec8012ULL);
		word(bytes, 0xffffffff);
		for (uint i = 0; i < 25; ++i)
			word(bytes, 0);
		return bytes;
	}
	static ByteBuffer jointFields(const char *parent, bool hasSkeleton, uint64 joint = 17) {
		using TelltaleFixtures::word;
		ByteBuffer bytes = cameraFields(0x3f800000, true, parent ? joint : 0);
		WRITE_LE_UINT32(bytes.data(), 4 + (parent ? 1 : 0) + (hasSkeleton ? 1 : 0));
		if (parent) {
			hash(bytes, 0xcd9c6e605f5af4b4ULL);
			word(bytes, 1);
			hash(bytes, 0x42bf5bf71e37a541ULL);
			str(bytes, parent, strlen(parent));
		}
		if (hasSkeleton) {
			hash(bytes, 0x823db9f90b846250ULL);
			word(bytes, 1);
			hash(bytes, 0xdc650330e90184d5ULL);
			str(bytes, "rig.skl", 7);
		}
		return bytes;
	}
public:
	void test_resolve_nested_joint_links_in_either_order() {
		for (uint order = 0; order < 2; ++order) {
			Graph g;
			const ByteBuffer root = jointFields(nullptr, true);
			const ByteBuffer middle = jointFields("root", true);
			const ByteBuffer tip = jointFields("Middle", false);
			g.add("base.scene", {}, {{"root", nullptr, 0}}, 0, &root);
			if (order) {
				g.add("part.scene", {"base.scene"}, {{"tip", nullptr, 0}}, 0, &tip);
				g.add("all.scene", {"part.scene"}, {{"middle", nullptr, 0}}, 0, &middle);
			} else {
				g.add("part.scene", {"base.scene"}, {{"middle", nullptr, 0}}, 0, &middle);
				g.add("all.scene", {"part.scene"}, {{"tip", nullptr, 0}}, 0, &tip);
			}
			g.member("rig.skl", oneJointSkeleton());
			SceneDefinition scene;
			Diagnostic error;
			TS_ASSERT(g.finish(error));
			TS_ASSERT(SceneReader::loadResolved(g, "all", scene, error));
			TS_ASSERT_EQUALS(scene.agents.size(), 3u);
			for (const auto &agent : scene.agents) {
				Telltale::SceneInlineTransform t;
				Telltale::PropertySet properties;
				TS_ASSERT(Telltale::SceneInlineReader::parse(agent, t, error));
				TS_ASSERT(Telltale::SceneInlineReader::overrides(agent, properties, error));
				TS_ASSERT_EQUALS(agent.attachmentJoint, agent.name == "root" ? 0u : 17u);
				TS_ASSERT_EQUALS(properties.entries[0x990221055fe50803ULL].symbol, agent.attachmentJoint);
			}
		}
	}

	void test_nested_joint_cycle_or_invalid_ancestor_keeps_descendants_unbound() {
		// Both candidates own a rig. The upper link is cyclic, missing or names a nonexistent joint.
		const char *parents[] = {"tip", "absent", "root"};
		for (uint mode = 0; mode < ARRAYSIZE(parents); ++mode) {
			Graph g;
			const ByteBuffer root = jointFields(nullptr, true);
			const ByteBuffer middle = jointFields(parents[mode], true, mode == 2 ? 18 : 17);
			const ByteBuffer tip = jointFields("middle", true);
			g.add("base.scene", {}, {{"root", nullptr, 0}}, 0, &root);
			g.add("part.scene", {"base.scene"}, {{"middle", nullptr, 0}}, 0, &middle);
			g.add("all.scene", {"part.scene"}, {{"tip", nullptr, 0}}, 0, &tip);
			g.member("rig.skl", oneJointSkeleton());
			SceneDefinition scene;
			Diagnostic error;
			TS_ASSERT(g.finish(error));
			TS_ASSERT(SceneReader::loadResolved(g, "all", scene, error));
			TS_ASSERT_EQUALS(scene.agents.size(), 3u);
			for (const auto &agent : scene.agents) {
				if (agent.name == "root")
					continue;
				Telltale::SceneInlineTransform t;
				TS_ASSERT_EQUALS(agent.attachmentJoint, 0u);
				TS_ASSERT(!Telltale::SceneInlineReader::parse(agent, t, error));
				TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
			}
		}
	}

	void test_resolve_joint_requires_matching_actor_skeleton_and_unmodified_record() {
		// A matching joint, unknown joint, damaged skeleton, missing actor and missing skeleton.
		for (uint mode = 0; mode < 5; ++mode) {
			Graph g;
			const ByteBuffer parent = jointFields(nullptr, true);
			const ByteBuffer child = jointFields(mode == 3 ? "missing" : "Carrier", false, mode == 1 ? 18 : 17);
			g.add("base.scene", {}, {{"carrier", nullptr, 0}}, 0, &parent);
			g.add("child.scene", {"base.scene"}, {{"lamp", nullptr, 0}}, 0, &child);
			ByteBuffer skeleton = oneJointSkeleton();
			if (mode == 2)
				skeleton.push_back(0);
			if (mode != 4)
				g.member("rig.skl", skeleton);

			Diagnostic error;
			SceneDefinition scene;
			TS_ASSERT(g.finish(error));
			TS_ASSERT(SceneReader::loadResolved(g, "child", scene, error));
			if (scene.agents.size() != 2) {
				TS_FAIL("Expected lamp and inherited actor");
				continue;
			}
			auto &agent = scene.agents[0];
			Telltale::SceneInlineTransform t;
			TS_ASSERT(!Telltale::SceneInlineReader::parse(agent.inlineBytes, t, error));
			TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
			TS_ASSERT_EQUALS(Telltale::SceneInlineReader::parse(agent, t, error), !mode);
			TS_ASSERT_EQUALS(agent.attachmentJoint, mode ? 0u : 17u);
			if (mode) {
				TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
				continue;
			}
			TS_ASSERT_EQUALS(t.parentName, "Carrier");
			TS_ASSERT_EQUALS(t.symbol, Telltale::Preferences::hash("carrier", 7));
			Telltale::PropertySet properties;
			TS_ASSERT(Telltale::SceneInlineReader::overrides(agent, properties, error));
			TS_ASSERT_EQUALS(properties.entries[0x990221055fe50803ULL].symbol, 17u);
			agent.inlineBytes.back() = 'x';
			TS_ASSERT(!Telltale::SceneInlineReader::parse(agent, t, error));
			TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
		}
	}
	void test_orphaned_light_parent_is_unbound_but_other_parent_errors_stay_strict() {
		{
			Graph g;
			const ByteBuffer fields = jointFields("rig", false, 17);
			g.add("ship.scene", {}, {{"beardLight", "light.prop", 0}}, 0, &fields);
			Diagnostic error;
			SceneDefinition scene;
			TS_ASSERT(g.finish(error));
			TS_ASSERT(SceneReader::loadResolved(g, "ship", scene, error));
			TS_ASSERT_EQUALS(scene.agents.size(), 1u);
			TS_ASSERT(scene.agents[0].hasMissingExternalParent());
			Telltale::SceneInlineTransform transform;
			TS_ASSERT(Telltale::SceneInlineReader::parse(scene.agents[0], transform, error));
			TS_ASSERT_EQUALS(transform.parentName, "rig");
			TS_ASSERT_EQUALS(transform.symbol, 17u);
		}
		{
			Graph g;
			const ByteBuffer parent = jointFields(nullptr, true);
			const ByteBuffer child = jointFields("carrier", false, 18);
			g.add("base.scene", {}, {{"carrier", nullptr, 0}}, 0, &parent);
			g.add("ship.scene", {"base.scene"}, {{"beardLight", "light.prop", 0}}, 0, &child);
			g.member("rig.skl", oneJointSkeleton());
			Diagnostic error;
			SceneDefinition scene;
			TS_ASSERT(g.finish(error));
			TS_ASSERT(SceneReader::loadResolved(g, "ship", scene, error));
			TS_ASSERT(!scene.agents[0].hasMissingExternalParent());
			Telltale::SceneInlineTransform transform;
			TS_ASSERT(!Telltale::SceneInlineReader::parse(scene.agents[0], transform, error));
			TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
		}
		{
			Graph g;
			const ByteBuffer fields = jointFields("rig", false, 17);
			g.add("ship.scene", {}, {{"actor", "rig.prop", 0}}, 0, &fields);
			Diagnostic error;
			SceneDefinition scene;
			TS_ASSERT(g.finish(error));
			TS_ASSERT(SceneReader::loadResolved(g, "ship", scene, error));
			TS_ASSERT(!scene.agents[0].hasMissingExternalParent());
			Telltale::SceneInlineTransform transform;
			TS_ASSERT(!Telltale::SceneInlineReader::parse(scene.agents[0], transform, error));
			TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
		}
	}
	void test_resolved_agent_overlays_by_key_and_keeps_distinct_sources_in_priority_order() {
		Graph g;
		const ByteBuffer base = cameraFields(0x3f800000, true);
		const ByteBuffer middle = cameraFields(0x40000000, false);
		const ByteBuffer child = cameraFields(0x40400000, false);
		g.add("base.scene", {}, {{"cam", "base.prop", 0}}, 0, &base);
		g.add("middle.scene", {"base.scene"}, {{"Cam", "BASE.prop", 0}}, 0, &middle);
		g.add("child.scene", {"middle.scene"}, {{"cam", "local.prop", 0}}, 0, &child);
		g.add("top.scene", {"child.scene"}, {{"cam", nullptr, 0}});
		Diagnostic error;
		SceneDefinition result;
		TS_ASSERT(g.finish(error));
		TS_ASSERT(SceneReader::loadResolved(g, "top", result, error));
		if (result.agents.size() != 1) {
			TS_FAIL("Expected one merged camera");
			return;
		}
		const auto &camera = result.agents[0];
		TS_ASSERT_EQUALS(camera.propertyResources.size(), 2u);
		if (camera.propertyResources.size() == 2) {
			TS_ASSERT_EQUALS(camera.propertyResources[0], "local.prop");
			TS_ASSERT_EQUALS(camera.propertyResources[1], "BASE.prop");
		}
		TS_ASSERT(camera.inlineBytes == child);
		Telltale::SceneInlineTransform transform;
		TS_ASSERT(!Telltale::SceneInlineReader::parse(child, transform, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_transform");
		TS_ASSERT(Telltale::SceneInlineReader::parse(camera, transform, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(transform.position.x, 1.0f);
		TS_ASSERT_EQUALS(transform.quaternion.w, 1.0f);
		TS_ASSERT_EQUALS(transform.fieldOfView, 30.0f);
		TS_ASSERT_EQUALS(transform.renderGlobalScale, 3.0f);
	}
	void test_resolve_fields_independently_and_keep_child_order() {
		Graph g;
		g.add("grand.scene", {}, {{"B","b.prop",7},{"unused","x.prop",2}});
		g.add("left.scene", {"grand.scene"}, {{"b",nullptr,0}});
		g.add("right.scene", {}, {{"a","a.prop",9},{"omitted",nullptr,5}});
		g.add("child.scene", {"left.scene","right.scene"}, {{"A","override.prop",0},{"B",nullptr,3}});
		Diagnostic e;
		SceneDefinition out;
		TS_ASSERT(g.finish(e));
		TS_ASSERT(SceneReader::loadResolved(g, "child", out, e));
		TS_ASSERT_EQUALS(out.agents.size(), 4u);
		if (out.agents.size() != 4) return;
		TS_ASSERT_EQUALS(out.agents[2].name, "unused");
		TS_ASSERT_EQUALS(out.agents[3].name, "omitted");
		TS_ASSERT_EQUALS(out.agents[0].name, "A");
		TS_ASSERT_EQUALS(out.agents[0].propertyResources.front(), "override.prop");
		TS_ASSERT_EQUALS(READ_LE_UINT32(out.agents[0].inlineBytes.data()), 9u);
		TS_ASSERT_EQUALS(out.agents[1].propertyResources.size(), 1u);
		if (!out.agents[1].propertyResources.empty())
			TS_ASSERT_EQUALS(out.agents[1].propertyResources.front(), "b.prop");
		TS_ASSERT_EQUALS(READ_LE_UINT32(out.agents[1].inlineBytes.data()), 3u);
	}
	void test_resolve_diamond_inherits_only_one_copy_and_rejects_ambiguity() {
		for (int divergent = 0; divergent <= 1; ++divergent) {
			Graph g;
			g.add("child.scene", {"left.scene", "right.scene"}, {{"own", nullptr, 1}});
			g.add("left.scene", {}, {{"indirect", "foo.prop", 5}});
			g.add("right.scene", {}, {{"INDIRECT", divergent ? "bar.prop" : "foo.prop", 5}});
			Diagnostic e;
			SceneDefinition out;
			TS_ASSERT(g.finish(e));
			TS_ASSERT_EQUALS(SceneReader::loadResolved(g, "child", out, e), !divergent);
			if (divergent) {
				TS_ASSERT_EQUALS(e.code, "scene_parent_conflict");
				TS_ASSERT(out.agents.empty());
			} else {
				TS_ASSERT_EQUALS(out.agents.size(), 2u);
				if (out.agents.size() == 2)
					TS_ASSERT_EQUALS(out.agents[1].name, "indirect");
			}
		}
	}
	void test_resolve_limits_total_reads_and_bytes_across_branches() {
		for (uint mode = 0; mode < 2; ++mode) {
			Graph g;
			// Repeated parents form a shallow graph with 63 visits. Padding
			// makes the byte limit expire before the file limit.
			for (uint level = 0; level < 6; ++level) {
				Common::String name = Common::String::format("%u.scene", level);
				Common::String next = Common::String::format("%u.scene", level + 1);
				const auto parents = {next.c_str(), next.c_str()};
				g.add(name.c_str(), level < 5 ? parents : std::initializer_list<const char *>{},
				      {{"a", nullptr, 1}}, mode ? 700 * 1024 : 0);
			}
			Diagnostic e;
			SceneDefinition out;
			out.filename = "previous.scene";
			TS_ASSERT(g.finish(e));
			TS_ASSERT(!SceneReader::loadResolved(g, "0", out, e));
			TS_ASSERT_EQUALS(e.code, "scene_parent_budget");
			TS_ASSERT_DIFFERS(e.detail.find(mode ? "byte" : "file"), Common::String::npos);
			TS_ASSERT_EQUALS(out.filename, "previous.scene");
		}
	}
	void test_resolve_graph_failures_are_transactional() {
		for (uint mode = 0; mode < 5; ++mode) {
			Graph g;
			g.add("child.scene", {"left.scene","right.scene"}, {{"a",nullptr,0}});
			g.add("left.scene", {}, {{"a","a.prop",1}});
			if (mode == 1) g.add("right.scene", {"CHILD.SCENE"}, {});
			if (mode == 2) g.add("right.scene", {}, {{"A","a.prop",2}});
			if (mode == 3) {
				g.add("right.scene", {"0.scene"}, {});
				for (uint i = 0; i < 20; ++i) {
					Common::String n = Common::String::format("%u.scene", i);
					Common::String next = Common::String::format("%u.scene", i+1);
					g.add(n.c_str(), {next.c_str()}, {});
				}
			}
			if (mode == 4) g.add("right.scene", {}, {{"A","a.prop",1}});
			Diagnostic e;
			SceneDefinition out;
			out.filename = "previous.scene";
			TS_ASSERT(g.finish(e));
			TS_ASSERT_EQUALS(SceneReader::loadResolved(g, "child", out, e), mode == 4);
			const char *codes[] = {"missing_resource","scene_parent_cycle","scene_parent_conflict","scene_parent_budget",""};
			TS_ASSERT_EQUALS(e.code, codes[mode]);
			TS_ASSERT_EQUALS(out.filename, mode == 4 ? "child.scene" : "previous.scene");
		}
	}
	void test_counted_records_consume_exact_body() {
		for (uint parents = 0; parents <= 2; ++parents) {
			for (uint props = 0; props <= 3; ++props) {
				for (uint variant : {1u, 257u}) {
					SceneDefinition out;
					Diagnostic error;
					TS_ASSERT(SceneReader::parse(countedScene(parents, props, variant), out, error));
					TS_ASSERT_EQUALS(out.parentFilenames.size(), parents);
					if (parents == 2 && out.parentFilenames.size() == 2) {
						TS_ASSERT_EQUALS(out.parentFilenames[0], "left.scene");
						TS_ASSERT_EQUALS(out.parentFilenames[1], "right.scene");
					}
					if (out.agents.size() != 1) {
						TS_FAIL("Expected one counted agent");
						continue;
					}
					const auto &agent = out.agents[0];
					TS_ASSERT_EQUALS(agent.recordFields[1], variant);
					TS_ASSERT_EQUALS(agent.recordFields[2], props);
					TS_ASSERT_EQUALS(agent.propertyResources.size(), props);
					const char *names[] = {"first.prop", "second.prop", "third.prop"};
					for (uint i = 0; i < agent.propertyResources.size() && i < props; ++i)
						TS_ASSERT_EQUALS(agent.propertyResources[i], names[i]);
				}
			}
		}
	}
	void test_malformed_counted_records_preserve_previous_scene() {
		SceneDefinition out;
		out.filename = "previous.scene";
		Diagnostic error;
		const uint offsets[] = {96, 130, 134, 138, 142};
		const uint32 replacements[] = {0xffffffff, 2, 256, 0xffffffff, 0xffffffff};
		for (uint i = 0; i < ARRAYSIZE(offsets); ++i) {
			ByteBuffer b = countedScene(0, 1);
			WRITE_LE_UINT32(b.data() + offsets[i], replacements[i]);
			TS_ASSERT(!SceneReader::parse(b, out, error));
			TS_ASSERT_EQUALS(out.filename, "previous.scene");
		}
		ByteBuffer b = countedScene(2, 3);
		b[118] = '/'; // Second parent filename.
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.filename, "previous.scene");
		b = countedScene(0, 2);
		b[160] = 0; // Second property filename.
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.filename, "previous.scene");
	}
	void test_malformed_resource_names_preserve_populated_scene() {
		Diagnostic error;
		SceneDefinition out;
		TS_ASSERT(SceneReader::parse(scene("previous.scene", "base.scene"), out, error));
		for (uint i = 0; i < 4; ++i) {
			ByteBuffer b = countedScene(2, 3);
			switch (i) {
			case 0: b[86] = ':'; break; // Internal filename.
			case 1: b[119] = ':'; break; // Second parent.
			case 2: b[190] = '/'; break; // Second property.
			case 3: b[213] = 'x'; break; // Third property suffix.
			}
			TS_ASSERT(!SceneReader::parse(b, out, error));
			TS_ASSERT_EQUALS(error.code, i < 2 ? "invalid_scene_name" : "invalid_property_name");
			TS_ASSERT_EQUALS(out.filename, "previous.scene");
			TS_ASSERT_EQUALS(out.parentFilenames.size(), 1u);
			TS_ASSERT_EQUALS(out.agents.size(), 2u);
			if (out.parentFilenames.size() == 1 && out.agents.size() == 2) {
				TS_ASSERT_EQUALS(out.parentFilenames[0], "base.scene");
				TS_ASSERT_EQUALS(out.agents[0].propertyResources[0], "logic_game.prop");
			}
		}
	}
	void test_valid_scene_and_exact_eof() {
		SceneDefinition out;
		Diagnostic error;
		ByteBuffer b = scene();
		TS_ASSERT(SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.filename, "logic.scene");
		TS_ASSERT_EQUALS(out.agents.size(), 2u);
		TS_ASSERT_EQUALS(out.agents[0].name, "logic_game");
		TS_ASSERT_EQUALS(out.agents[0].propertyResources[0], "logic_game.prop");
		TS_ASSERT_EQUALS(out.agents[1].name, "logic.scene");
		TS_ASSERT(out.agents[1].propertyResources.empty());
		TS_ASSERT_EQUALS(out.typeHeaderBytes.size(), 72u);
		TS_ASSERT(out.initiallyHidden);
		TS_ASSERT_EQUALS(out.opaqueField.size(), 17u);
		TS_ASSERT_EQUALS(out.agents[0].recordFields[0], 1u);
		TS_ASSERT_EQUALS(out.agents[0].inlineBytes.size(), 8u);
		TS_ASSERT_SAME_DATA(out.typeHeaderBytes.data(), b.data() + 8, 72);
		TS_ASSERT_SAME_DATA(out.opaqueField.data(), b.data() + 100, 17);
		TS_ASSERT_SAME_DATA(out.agents[0].inlineBytes.data(), b.data() + 174, 8);
		b.push_back(0);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.agents.size(), 2u);
	}
	void test_visible_scene_clears_initial_hidden_flag() {
		SceneDefinition out;
		out.initiallyHidden = true;
		Diagnostic error;
		ByteBuffer b = scene();
		b[80] = '0';
		TS_ASSERT(SceneReader::parse(b, out, error));
		TS_ASSERT(!out.initiallyHidden);
	}
	void test_child_repeats_inherited_names() {
		SceneDefinition parent, child;
		Diagnostic error;
		TS_ASSERT(SceneReader::parse(scene("ui_dialog_base.scene", nullptr, "dialog_repeat"), parent, error));
		TS_ASSERT(SceneReader::parse(scene("ui_dialog.scene", "ui_dialog_base.scene", "dialog_repeat"), child, error));
		TS_ASSERT_EQUALS(child.parentFilenames[0], parent.filename);
		TS_ASSERT_EQUALS(child.agents.size(), 2u);
		TS_ASSERT_EQUALS(child.agents[0].name, parent.agents[0].name);
		TS_ASSERT_EQUALS(child.agents[1].name, parent.agents[1].name);
		TS_ASSERT(child.agents[1].propertyResources.empty());
	}
	void test_two_compact_records_fit_declared_body() {
		SceneDefinition out;
		Diagnostic error;
		ByteBuffer b = scene();
		b.resize(125);
		compactRecord(b, "a");
		compactRecord(b, "b");
		WRITE_LE_UINT32(b.data() + 117, b.size() - 117);
		TS_ASSERT_EQUALS(b.size() - 125, 42u);
		TS_ASSERT(SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.agents.size(), 2u);
		if (out.agents.size() == 2) {
			TS_ASSERT_EQUALS(out.agents[0].name, "a");
			TS_ASSERT_EQUALS(out.agents[1].name, "b");
		}
	}
	void test_invalid_visibility_flag_preserves_previous_scene() {
		SceneDefinition out;
		Diagnostic error;
		TS_ASSERT(SceneReader::parse(scene("previous.scene", "parent.scene", "previous_agent"), out, error));
		ByteBuffer b = scene();
		const byte invalidFlags[] = {0, 1, '2', 0xff};
		for (byte flag : invalidFlags) {
			b[80] = flag;
			TS_ASSERT(!SceneReader::parse(b, out, error));
			TS_ASSERT_EQUALS(error.code, "invalid_scene_visibility");
			TS_ASSERT(out.initiallyHidden);
			TS_ASSERT_EQUALS(out.filename, "previous.scene");
			TS_ASSERT_EQUALS(out.parentFilenames[0], "parent.scene");
			TS_ASSERT_EQUALS(out.agents.size(), 2u);
			if (out.agents.size() == 2)
				TS_ASSERT_EQUALS(out.agents[1].name, "previous_agent");
		}
	}
	void test_missing_visibility_flag_preserves_previous_scene() {
		SceneDefinition out;
		Diagnostic error;
		TS_ASSERT(SceneReader::parse(scene("previous.scene"), out, error));
		ByteBuffer b = scene();
		b.resize(80);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(error.code, "truncated_scene");
		TS_ASSERT_DIFFERS(error.detail.find("visibility"), Common::String::npos);
		TS_ASSERT(out.initiallyHidden);
		TS_ASSERT_EQUALS(out.filename, "previous.scene");
	}
	void test_truncated_field_and_header_name_scan_fail() {
		SceneDefinition out;
		Diagnostic error;
		ByteBuffer b = scene();
		b.resize(6);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		b = ByteBuffer((const byte *)"NOPElogic_game", 14);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT(out.agents.empty());
	}
	void test_length_mismatches_fail_transactionally() {
		SceneDefinition out;
		Diagnostic error;
		ByteBuffer good = scene();
		TS_ASSERT(SceneReader::parse(good, out, error));
		ByteBuffer b = good;
		WRITE_LE_UINT32(b.data() + 117, 8);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.agents.size(), 2u);
		b = good;
		WRITE_LE_UINT32(b.data() + 170, 0xffffffff);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.agents.size(), 2u);
		b = good;
		b.resize(b.size() - 1);
		TS_ASSERT(!SceneReader::parse(b, out, error));
		TS_ASSERT_EQUALS(out.agents.size(), 2u);
	}
	void test_duplicate_and_embedded_nul_names_fail() {
		SceneDefinition out;
		Diagnostic error;
		ByteBuffer b = scene("logic.scene", nullptr, "LOGIC_GAME");
		TS_ASSERT(!SceneReader::parse(b, out, error));
		b = scene();
		b[129 + 5] = 0;
		TS_ASSERT(!SceneReader::parse(b, out, error));
	}
	void test_invalid_utf8_agent_name_fails() {
		SceneDefinition out;
		Diagnostic error;
		ByteBuffer b = scene();
		b[134] = 0xff;
		TS_ASSERT(!SceneReader::parse(b, out, error));
	}
	void test_load_checks_internal_filename_and_preserves_result() {
		class Store : public Telltale::ResourceStore {
		public:
			using ResourceStore::mount;
		} store;
		Diagnostic error;
		ByteBuffer payload = scene("Other.scene");
		ByteBuffer archive = TelltaleFixtures::fixture("logic.scene", "empty", 0, payload.size());
		archive.resize(archive.size() - 3);
		archive.push_back(payload);
		WRITE_LE_UINT32(archive.data() + 20, payload.size());
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(archive, error), error));
		SceneDefinition out;
		out.filename = "previous.scene";
		TS_ASSERT(!SceneReader::load(store, "logic", out, error));
		TS_ASSERT_EQUALS(error.code, "scene_name_mismatch");
		TS_ASSERT_EQUALS(out.filename, "previous.scene");
		store.close();
		payload = scene("LoGiC.ScEnE");
		archive = TelltaleFixtures::fixture("logic.scene", "empty", 0, payload.size());
		archive.resize(archive.size() - 3);
		archive.push_back(payload);
		WRITE_LE_UINT32(archive.data() + 20, payload.size());
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(archive, error), error));
		TS_ASSERT(SceneReader::load(store, "logic", out, error));
		TS_ASSERT_EQUALS(out.filename, "LoGiC.ScEnE");
	}
};
