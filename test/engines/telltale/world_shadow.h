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
#include "telltale/cinematic.h"
#include "telltale/preferences.h"
#include "telltale/world_shadow.h"

namespace Telltale {

struct WorldShadowTestAccess {
	static bool cacheShape(WorldShadow::Cache &cache, const PropertySet &settings, const WorldMesh &mesh) {
		Common::SharedPtr<WorldShadow::Shape> shape(new WorldShadow::Shape);
		shape->mesh = mesh;
		if (!shape->prepare(settings))
			return false;
		cache["disc.prop"] = shape;
		return true;
	}
};

} // End of namespace Telltale

class TelltaleWorldShadowTestSuite : public CxxTest::TestSuite {
	using Value = Telltale::PropertyValue;
	struct Fixture {
		Telltale::ResourceStore store;
		Telltale::Diagnostic error;
		Telltale::PropertySet actor, settings;
		Telltale::WorldMesh mesh;
		Telltale::WorldShadow::Cache cache;

		Value &set(const char *name, Value::Type type) {
			Value &v = settings.entries[Telltale::Preferences::hash(name, strlen(name))];
			v.type = type;
			return v;
		}

		Fixture() {
			Value &ref = actor.entries[0x8334b10b895f9c71ULL];
			ref.type = Value::kPropertySetHandle;
			ref.string = "Disc.prop";
			set("Render Depth Test", Value::kBool).integer = 1;
			set("Render Depth Write", Value::kBool);
			set("Render Color Write", Value::kBool).integer = 1;
			set("Camera Facing", Value::kBool);
			set("Render Layer", Value::kInt);
			set("Render Texture Overrides", Value::kEmptyStringMap);
			set("Render Constant Alpha", Value::kFloat).components[0] = -1;
			set("Render Global Scale", Value::kFloat).components[0] = 2;
			auto &axis = set("Render Axis Scale", Value::kVector3);
			axis.components[0] = axis.components[2] = .25f;
			set("Shadow Offset", Value::kVector3).components[1] = .125f;
			mesh.batches.emplace_back();
			mesh.batches[0].materialMode = 1;
			mesh.batches[0].textures[0] = "mask.d3dtx";
			mesh.batches[0].triangleCount = 1;
			mesh.batches[0].maxVertex = 2;
			mesh.vertices.resize(3);
			mesh.vertices[0].x = -1;
			mesh.vertices[1].x = 1;
			mesh.vertices[2].z = 1;
			for (uint i = 0; i < 3; ++i) {
				mesh.vertices[i].y = -.75f;
				mesh.indices.push_back(i);
			}
		}

		bool prepare() {
			return Telltale::WorldShadowTestAccess::cacheShape(cache, settings, mesh);
		}
	};

public:
	void testLocalPlaneAndOffsetFollowAnimatedParent() {
		using namespace Telltale;
		Fixture f;
		WorldShadow shadow;
		AgentPose pose, out;
		pose.position.set(3, 5, 7);
		pose.rotation = Math::Quaternion::zAxis(90);
		TS_ASSERT(f.prepare());
		TS_ASSERT(shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		f.cache.clear();
		if (!shadow.sample(nullptr, 0, pose, out)) {
			TS_FAIL("Expected a visible shadow");
			return;
		}
		TS_ASSERT_DELTA(out.position.x(), 2.875f, .0001f);
		TS_ASSERT_DELTA(out.position.y(), 5, .0001f);
		TS_ASSERT_EQUALS(out.position.z(), 7);
		TS_ASSERT_EQUALS(out.rotation.z(), pose.rotation.z());
		TS_ASSERT_EQUALS(shadow.mesh().vertices[0].x, -.5f);
		TS_ASSERT_EQUALS(shadow.mesh().vertices[0].y, 0);
		TS_ASSERT_EQUALS(shadow.mesh().vertices[2].z, .5f);
	}

	void testVirtualTargetVisibilityIsPerActorAndRewinds() {
		using namespace Telltale;
		Fixture f;
		Cinematic clip;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(clip.resources());
		targets.emplace_back();
		targets[0].name = "First_Shadow";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &track = resources[0].channels[0];
		track.property = 0x9c3c5c9dcb9e790eULL;
		for (uint i = 0; i < 2; ++i) {
			track.keys.emplace_back();
			track.keys[i].time = i + 1;
			track.keys[i].tangent = 1;
			track.keys[i].value.type = MenuValue::kBool;
			track.keys[i].value.boolean = i == 1;
		}
		WorldShadow first, second;
		AgentPose body, out;
		out.position.set(1, 2, 3);
		TS_ASSERT(f.prepare());
		TS_ASSERT(first.load(f.store, "first", &f.actor, f.cache, f.error));
		TS_ASSERT(second.load(f.store, "second", &f.actor, f.cache, f.error));
		TS_ASSERT(!first.sample(&clip, 0, body, out));
		TS_ASSERT_EQUALS(out.position.y(), 2);
		TS_ASSERT(second.sample(&clip, 0, body, out));
		TS_ASSERT(first.sample(&clip, 2, body, out));
		TS_ASSERT(!first.sample(&clip, 1.9f, body, out));
		f.settings.entries[0x2aa2de83fb51649cULL].integer = 0;
		TS_ASSERT(f.prepare());
		TS_ASSERT(first.load(f.store, "first", &f.actor, f.cache, f.error));
		TS_ASSERT(!first.sample(nullptr, 0, body, out));
		TS_ASSERT(first.sample(&clip, 3, body, out));
	}

	void testMissingAndMalformedHandlesPreservePriorBindingUntilCleared() {
		using namespace Telltale;
		Fixture f;
		WorldShadow shadow;
		AgentPose body, out;
		TS_ASSERT(shadow.empty());
		TS_ASSERT(f.prepare());
		TS_ASSERT(shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		TS_ASSERT(!shadow.empty());
		auto &ref = f.actor.entries[0x8334b10b895f9c71ULL];
		ref.type = Value::kString;
		TS_ASSERT(!shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		ref.type = Value::kPropertySetHandle;
		ref.string = "missing.prop";
		TS_ASSERT(!shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		TS_ASSERT_EQUALS(f.error.code, "missing_resource");
		TS_ASSERT(shadow.sample(nullptr, 0, body, out));
		ref.string.clear();
		TS_ASSERT(shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		TS_ASSERT(shadow.empty());
		TS_ASSERT(!shadow.sample(nullptr, 0, body, out));
		TS_ASSERT(shadow.load(f.store, "actor", nullptr, f.cache, f.error));
	}

	void testShapeSizeLimitsAndCacheHitsAtCapacity() {
		using namespace Telltale;
		Fixture f;
		f.mesh.vertices.resize(512);
		for (auto &vertex : f.mesh.vertices)
			vertex.y = -.75f;
		f.mesh.indices.resize(1536);
		TS_ASSERT(f.prepare());
		f.mesh.indices.push_back(0);
		TS_ASSERT(!f.prepare());
		f.mesh.indices.resize(1536);
		f.mesh.vertices.emplace_back();
		f.mesh.vertices.back().y = -.75f;
		TS_ASSERT(!f.prepare());

		const auto shape = f.cache["disc.prop"];
		for (uint i = 1; i < 16; ++i)
			f.cache[Common::String::format("disc%u.prop", i)] = shape;
		TS_ASSERT_EQUALS(f.cache.size(), 16U);
		WorldShadow shadow;
		TS_ASSERT(shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		f.actor.entries[0x8334b10b895f9c71ULL].string = "another.prop";
		TS_ASSERT(!shadow.load(f.store, "actor", &f.actor, f.cache, f.error));
		TS_ASSERT_EQUALS(f.error.code, "world_shadow");
		TS_ASSERT(!shadow.empty());
		TS_ASSERT_EQUALS(f.cache.size(), 16U);
	}

	void testRejectsUnsupportedProfiles() {
		Fixture f;
		TS_ASSERT(f.prepare());
		f.mesh.batches[0].materialMode = 5;
		TS_ASSERT(!f.prepare());
		f.mesh.batches[0].materialMode = 1;
		f.mesh.batches[0].textures[3] = "light.d3dtx";
		TS_ASSERT(!f.prepare());
		f.mesh.batches[0].textures[3].clear();
		f.mesh.vertices[1].y = .75f;
		TS_ASSERT(!f.prepare());
		f.mesh.vertices[1].y = -.75f;
		f.set("Render Global Scale", Value::kFloat).components[0] = 0;
		TS_ASSERT(!f.prepare());
		f.set("Render Global Scale", Value::kFloat).components[0] = 2;
		f.set("Render Depth Write", Value::kBool).integer = 1;
		TS_ASSERT(!f.prepare());
		f.set("Render Depth Write", Value::kBool).integer = 0;
		f.set("Render Axis Scale", Value::kVector3).components[1] = 1;
		TS_ASSERT(!f.prepare());
		f.set("Render Axis Scale", Value::kVector3).components[1] = 0;
		f.set("Shadow Offset", Value::kFloat);
		TS_ASSERT(!f.prepare());
	}
};
