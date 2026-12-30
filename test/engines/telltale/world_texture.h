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
#include "telltale/world_mesh.h"
#include "telltale/world_raster.h"
#include "telltale/world_texture.h"

class TelltaleWorldTextureTestSuite : public CxxTest::TestSuite {
	// Construct decoded tracks on a mutable clip. Serialization and channel
	// validation are covered separately in the cinematic reader tests.
	struct Fixture {
		Telltale::Cinematic clip;

		Fixture() {
			auto &targets = const_cast<Common::Array<Telltale::CinematicTarget> &>(clip.targets());
			auto &resources = const_cast<Common::Array<Telltale::CinematicResource> &>(clip.resources());
			targets.resize(2);
			resources.resize(2);
			for (uint i = 0; i < 2; ++i) {
				targets[i].name = i ? "other" : "default";
				targets[i].resources.push_back(i);
				resources[i].type = Telltale::CinematicResource::kTexture;
			}
		}

		Telltale::CinematicChannel &channel(uint32 flags, uint index = 0) {
			auto &resource = const_cast<Telltale::CinematicResource &>(clip.resources()[index]);
			resource.channels.emplace_back();
			auto &track = resource.channels.back();
			track.flags = flags;
			track.property = 42;
			return track;
		}

		void scalar(uint32 flags, float from, float to, uint tangent = 2, uint index = 0) {
			auto &track = channel(flags, index);
			for (uint i = 0; i < 2; ++i) {
				track.keys.emplace_back();
				auto &key = track.keys.back();
				key.time = i + 1;
				key.tangent = tangent;
				key.value.components[0] = i ? to : from;
			}
		}
	};

public:
	void testOffsetsHoldAndTileWithoutChangingTheLightmap() {
		Fixture f;
		f.scalar(0x11000000, 0, 0.5f, 1);
		f.scalar(0x12000000, 3, -1);
		f.scalar(0x12000000, 7, 8, 2, 1);
		Telltale::WorldVertex v;
		v.u = -0.25f;
		v.v = 1.75f;
		Telltale::WorldPoint p(1, 2, 3, 0, 0);
		p.u1 = .25f;
		p.v1 = .75f;
		Telltale::WorldTexture material;
		TS_ASSERT(!material.transformsUV());
		TS_ASSERT(!material.layer(f.clip, 0, 43, 0));
		TS_ASSERT(!material.layer(f.clip, 2, 42, 0));
		for (float time : {0.0f, 1.5f, 2.0f, 8.0f, 0.0f}) {
			TS_ASSERT(material.layer(f.clip, 0, 42, time));
			TS_ASSERT(material.transformsUV());
			material.map(v, p);
			TS_ASSERT_EQUALS(p.u, time < 2 ? -0.25f : .25f);
			TS_ASSERT_EQUALS(p.v, time < 1 ? 4.75f : time < 2 ? 2.75f : .75f);
			TS_ASSERT_EQUALS(p.u1, .25f);
			TS_ASSERT_EQUALS(p.v1, .75f);
			TS_ASSERT_EQUALS(p.z, 3);
		}
	}

	void testRotateScaledCoordinatesBeforeAddingTheOffset() {
		Fixture f;
		f.scalar(0x11000000, 1, 1);
		f.scalar(0x12000000, 2, 2);
		f.scalar(0x13000000, 2, 2);
		f.scalar(0x14000000, 3, 3);
		f.scalar(0x15000000, -90, 90);
		Telltale::WorldTexture material;
		Telltale::WorldVertex v;
		v.u = .5f;
		v.v = .75f;
		Telltale::WorldPoint p;
		TS_ASSERT(material.layer(f.clip, 0, 42, 1));
		material.map(v, p);
		TS_ASSERT_DELTA(p.u, 3.25f, .00001f);
		TS_ASSERT_DELTA(p.v, 1.0f, .00001f);
		TS_ASSERT(material.layer(f.clip, 0, 42, 2));
		material.map(v, p);
		material.map(v, p);
		TS_ASSERT_DELTA(p.u, -1.25f, .00001f);
		TS_ASSERT_DELTA(p.v, 3.0f, .00001f);
	}

	void testUnkeyedAndBooleanControlsDoNotOverrideDiffuseUVs() {
		Fixture f;
		f.channel(0x11000000);
		auto &enabled = f.channel(0x17000000);
		enabled.keys.emplace_back();
		enabled.keys.back().value.type = Telltale::MenuValue::kBool;
		Telltale::WorldTexture material;
		TS_ASSERT(!material.layer(f.clip, 0, 42, 0));
		TS_ASSERT(!material.transformsUV());
		TS_ASSERT(material.name.empty());
	}

	void testNameAndScrollingAreIndependentLayers() {
		Fixture scroll, swap;
		scroll.scalar(0x12000000, 0, 1);
		auto &names = swap.channel(0x16000000);
		for (uint i = 0; i < 2; ++i) {
			names.keys.emplace_back();
			auto &key = names.keys.back();
			key.time = i;
			key.tangent = 1;
			key.value.type = Telltale::MenuValue::kString;
			key.value.string = i ? "paper.d3dtx" : "cloth.d3dtx";
		}
		Telltale::WorldTexture material;
		TS_ASSERT(material.layer(swap.clip, 0, 42, .5f));
		TS_ASSERT_EQUALS(material.name, "cloth.d3dtx");
		TS_ASSERT(!material.transformsUV());
		TS_ASSERT(material.layer(scroll.clip, 0, 42, 1.5f));
		TS_ASSERT(material.layer(swap.clip, 0, 42, 1));
		TS_ASSERT(!material.layer(swap.clip, 1, 42, 4));
		TS_ASSERT_EQUALS(material.name, "paper.d3dtx");
		Telltale::WorldPoint p;
		material.map(Telltale::WorldVertex(), p);
		TS_ASSERT_EQUALS(p.u, 0);
		TS_ASSERT_EQUALS(p.v, .5f);
	}
};
