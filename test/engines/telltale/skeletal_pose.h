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
#include "telltale/preferences.h"
#include "telltale/skeletal_pose.h"

class TelltaleSkeletalPoseTestSuite : public CxxTest::TestSuite {
	using Mesh = Telltale::WorldMesh;
	using Vertices = Common::Array<Telltale::WorldVertex>;
	using Pose = Telltale::SkeletalPose;
	using Error = Telltale::Diagnostic;
	using Layer = Common::Array<Telltale::AnimationPose>;

	static Telltale::CinematicWeight mask(const char *name, float value) {
		Telltale::CinematicWeight w;
		w.name = name;
		w.value = value;
		return w;
	}

	static Telltale::Skeleton rig() {
		Telltale::Skeleton result;
		for (uint i = 0; i < 3; ++i) {
			Telltale::SkeletonJoint joint;
			joint.name = 10 + i;
			joint.parentIndex = (int)i - 1;
			joint.parent = i ? 9 + i : 0x7dc5f26128ec8012ULL;
			joint.components[i] = i + 1;
			joint.components[6] = joint.components[10] = 1;
			for (uint k = 14; k < 23; ++k)
				joint.components[k] = 1;
			joint.groups.resize(i ? 2 : 1);
			joint.groups[0].name = "Body";
			joint.groups[0].weight = 1;
			if (i) {
				joint.groups[1].name = "Arm";
				joint.groups[1].weight = i == 1 ? 0.5f : 1;
			}
			result.joints.push_back(joint);
		}
		return result;
	}

	static Mesh mesh() {
		Mesh m;
		m.palettes.push_back({10, 11, 12});
		m.batches.resize(1);
		m.batches[0].triangleCount = 1;
		m.batches[0].maxVertex = 2;
		m.indices = {0, 1, 2};
		m.vertices.resize(3);
		for (auto &v : m.vertices) {
			v.x = 1;
			v.nx = 1;
			v.weights[0] = 1;
			v.joints[2] = 2;
		}
		m.vertices[1].y = 3;
		m.vertices[1].joints[0] = 1;
		m.vertices[2].x = 2;
		m.vertices[2].y = 2;
		m.vertices[2].weights[0] = 0.25f;
		m.vertices[2].weights[1] = 0.75f;
		m.vertices[2].joints[1] = 1;
		m.vertices[2].u = 0.125f;
		m.vertices[2].alpha = 0.875f;
		return m;
	}

	static Mesh shared() {
		Mesh m = mesh();
		m.palettes.push_back({10, 12, 11});
		Telltale::WorldBatch b = m.batches[0];
		b.palette = 1;
		b.startIndex = 3;
		b.triangleCount = 2;
		m.batches.push_back(b);
		m.indices = {0, 1, 2, 0, 1, 2, 2, 1, 0};
		return m;
	}

	static Telltale::AnimationPose key(uint64 joint, float x, float y, float z) {
		Telltale::AnimationPose k;
		k.joint = joint;
		k.position.x = x;
		k.position.y = y;
		k.position.z = z;
		k.rotation.w = 1;
		return k;
	}

	static float raw(uint32 bits) {
		float value;
		memcpy(&value, &bits, sizeof(bits));
		return value;
	}

	void bindFace(Pose &pose, Mesh &m, Error &e) {
		auto s = rig();
		const char *names[] = {"root", "head", "test_eye_L"};
		for (uint i = 0; i < 3; ++i) {
			const uint64 id = Telltale::Preferences::hash(names[i], strlen(names[i]));
			m.palettes[0][i] = s.joints[i].name = id;
			if (i)
				s.joints[i].parent = s.joints[i - 1].name;
		}
		TS_ASSERT(pose.bind(s, m, e));
	}

public:
	void testLookAtDefaultsAndAnimatedParent() {
		Pose pose;
		Error e;
		Mesh m = mesh();
		bindFace(pose, m, e);
		// Rotate the actor's root by 90 degrees about Y. The target is
		// 45 degrees to the left of forward in the animated parent frame.
		auto parent = key(m.palettes[0][0], 1, 0, 0);
		parent.rotation.y = parent.rotation.w = 0.70710678f;
		TS_ASSERT(pose.apply({parent}, 1, {}, e));
		const Math::Vector3d target(2, 2, -1);
		TS_ASSERT(!pose.lookAt("", target, {}, 1, e));
		TS_ASSERT(pose.finish(e));
		TS_ASSERT(pose.lookAt("", target, {}, 1, e));
		// A second full contribution must still respect the neutral limit.
		TS_ASSERT(pose.lookAt("head", target, {}, 1, e));
		Telltale::AgentPose head, eye;
		TS_ASSERT(pose.joint(m.palettes[0][1], head));
		TS_ASSERT(pose.joint(m.palettes[0][2], eye));
		TS_ASSERT_DELTA(head.position.x(), 1, 0.00001f);
		TS_ASSERT_DELTA(head.position.y(), 2, 0.00001f);
		TS_ASSERT_DELTA(eye.position.x(), 1 + 3 * 0.8660254f, 0.00001f);
		TS_ASSERT_DELTA(eye.position.z(), -1.5f, 0.00001f);
		Vertices out;
		TS_ASSERT(pose.skin(m, out, e));
		TS_ASSERT_EQUALS(out.size(), 3u);
		if (out.size() == 3) {
			TS_ASSERT_DELTA(out[1].nx, -0.5f, 0.00001f);
			TS_ASSERT_DELTA(out[1].nz, -0.8660254f, 0.00001f);
		}
	}

	void testLookAtOffsetsLimitsAndEyeFollow() {
		Pose pose;
		Error e;
		Mesh m = mesh();
		bindFace(pose, m, e);
		const Math::Vector3d forward(1, 2, 1);
		const Common::Array<float> limits = {35, -25, 30, -15, -25, 40};
		TS_ASSERT(pose.lookAt("HEAD", forward, limits, 1, e));
		Telltale::AgentPose eye;
		TS_ASSERT(pose.joint(m.palettes[0][2], eye));
		TS_ASSERT_DELTA(eye.position.x(), 1 - 3 * 0.36599815f, 0.00001f);
		TS_ASSERT_DELTA(eye.position.y(), 3.5f, 0.00001f);
		TS_ASSERT_DELTA(eye.position.z(), 3 * 0.78488557f, 0.00001f);
		const Math::Vector3d target = eye.position + Math::Vector3d(0, 0, 5);
		TS_ASSERT(pose.lookAt("test_eye_L", target, {45, -45, 45, -45, 0, 0}, 1, e));
		Telltale::AgentPose aimed;
		TS_ASSERT(pose.joint(m.palettes[0][2], aimed));
		TS_ASSERT_DELTA((aimed.position - eye.position).getMagnitude(), 0, 0.00001f);
		Math::Vector3d direction(0, 0, 1);
		aimed.rotation.transform(direction);
		TS_ASSERT_DELTA(direction.x(), 0, 0.00001f);
		TS_ASSERT_DELTA(direction.y(), 0, 0.00001f);
		TS_ASSERT_DELTA(direction.z(), 1, 0.00001f);
	}

	void testLookAtBlendsFromAnimationAndHandlesVerticalTargets() {
		Pose pose;
		Error e;
		Mesh m = mesh();
		bindFace(pose, m, e);
		const uint64 head = m.palettes[0][1];
		auto turn = key(head, 0, 1, 0);
		turn.rotation.y = -0.70710678f;
		turn.rotation.w = 0.70710678f;
		TS_ASSERT(pose.apply({turn}, 1, {}, e));
		TS_ASSERT(pose.finish(e));
		TS_ASSERT(pose.lookAt("head", Math::Vector3d(2, 2, 0), {}, 0.5f, e));
		Telltale::AgentPose p;
		TS_ASSERT(pose.joint(head, p));
		TS_ASSERT_DELTA(p.rotation.y(), -0.25881905f, 0.00001f);
		pose.reset();
		TS_ASSERT(pose.lookAt("head", Math::Vector3d(1, 1, 0), {}, 1, e));
		TS_ASSERT(pose.joint(head, p));
		TS_ASSERT_DELTA(p.rotation.x(), 0.17364818f, 0.00001f);
		TS_ASSERT_DELTA(p.rotation.y(), 0, 0.00001f);
		TS_ASSERT(pose.lookAt("head", Math::Vector3d(1, 3, 0), {}, 1, e));
		TS_ASSERT(pose.joint(head, p));
		TS_ASSERT_DELTA(p.rotation.x(), -0.3007058f, 0.00001f);
	}

	void testLookAtSkipsAndFailuresPreservePose() {
		Pose pose;
		Error e;
		Mesh m = mesh();
		const Math::Vector3d target(2, 4, 5);
		TS_ASSERT(!pose.lookAt("", target, {}, 1, e));
		bindFace(pose, m, e);
		TS_ASSERT(pose.lookAt("root", target, {}, 1, e));
		TS_ASSERT(pose.lookAt("missing_eye_R", target, {}, 1, e));
		TS_ASSERT(pose.lookAt("head", Math::Vector3d(1, 2, 0), {}, 1, e));
		TS_ASSERT(pose.lookAt("head", target, {}, 0, e));
		TS_ASSERT(!pose.lookAt("head", target, {}, -0.5f, e));
		TS_ASSERT(!pose.lookAt("head", target, {}, 1.01f, e));
		TS_ASSERT(!pose.lookAt("head", target, {10, -10}, 1, e));
		TS_ASSERT(!pose.lookAt("head", target, {200, -10, 10, -10, 0, 0}, 1, e));
		TS_ASSERT(!pose.lookAt("head", target, {20, -10, 100, 95, 0, 0}, 1, e));
		TS_ASSERT(!pose.lookAt("head", target, {-20, 10, 10, -10, 0, 0}, 1, e));
		TS_ASSERT(!pose.lookAt("head", target, {20, -10, -20, -10, 0, 0}, 1, e));
		for (uint32 bits : {0x7fc00000u, 0x7f800000u, 0xff800000u, 0x80000001u}) {
			const float value = raw(bits);
			TS_ASSERT(!pose.lookAt("head", Math::Vector3d(1, value, 2), {}, 1, e));
			TS_ASSERT(!pose.lookAt("head", target, {}, value, e));
			TS_ASSERT(!pose.lookAt("head", target, {20, -10, 10, -10, 0, value}, 1, e));
		}
		Telltale::AgentPose p;
		TS_ASSERT(pose.joint(m.palettes[0][2], p));
		TS_ASSERT_EQUALS(p.position.x(), 1);
		TS_ASSERT_EQUALS(p.position.y(), 2);
		TS_ASSERT_EQUALS(p.position.z(), 3);
		TS_ASSERT_EQUALS(p.rotation.w(), 1);
	}

	void testInvalidBindAndLayersKeepFinishedPose() {
		Error e;
		Pose pose;
		Telltale::AgentPose tip;
		TS_ASSERT(!pose.finish(e));
		TS_ASSERT(!pose.joint(10, tip));
		const Mesh m = mesh();
		TS_ASSERT(pose.bind(rig(), m, e));
		TS_ASSERT(pose.apply({key(12, 0, 0, 2)}, 1, {}, e));
		TS_ASSERT(pose.finish(e));
		auto bad = rig();
		bad.joints[1].parentIndex = 1;
		TS_ASSERT(!pose.bind(bad, m, e));
		bad = rig();
		bad.joints[1].components[20] = 0;
		TS_ASSERT(!pose.bind(bad, m, e));
		bad = rig();
		bad.joints[1].components[14] = 2;
		TS_ASSERT(!pose.bind(bad, m, e));
		bad = rig();
		bad.joints[2].components[6] = 0;
		TS_ASSERT(!pose.bind(bad, m, e));
		Mesh missing = m;
		missing.palettes[0][2] = 99;
		TS_ASSERT(!pose.bind(rig(), missing, e));
		const auto a = key(10, 5, 0, 0);
		TS_ASSERT(!pose.apply({a, a}, 1, {}, e));
		TS_ASSERT(!pose.apply({key(101, 0, 0, 1)}, 1, {}, e));
		const auto other = key(101, 0, 0, 1);
		TS_ASSERT(pose.apply({other}, 1, {}, e, Pose::kSharedLayer));
		TS_ASSERT(e.code.empty());
		TS_ASSERT(!pose.apply({other, other}, 1, {}, e, Pose::kSharedLayer));
		TS_ASSERT(!pose.apply({a}, 1, {mask("arm", 1), mask("ARM", -1)}, e));
		for (uint32 bits : {0x7fc00000u, 0x7f800000u, 0xff800000u, 0x80000001u}) {
			const float value = raw(bits);
			bad = rig();
			bad.joints[2].components[1] = value;
			TS_ASSERT(!pose.bind(bad, m, e));
			TS_ASSERT(!pose.apply({a}, value, {}, e));
			TS_ASSERT(!pose.apply({a}, 1, {mask("Arm", value)}, e));
			TS_ASSERT(!pose.apply({a, key(11, 0, value, 0)}, 1, {}, e));
		}
		TS_ASSERT(!e.code.empty());
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT(pose.finish(e));
		TS_ASSERT(e.code.empty());
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_EQUALS(tip.position.x(), 1);
		TS_ASSERT_EQUALS(tip.position.z(), 6);
	}

	void testSkinFailureDoesNotPublishPartialVertices() {
		Error e;
		Pose pose;
		Mesh m = mesh();
		TS_ASSERT(pose.bind(rig(), m, e));
		Vertices out(1);
		out[0].x = 123;
		m.vertices[2].weights[0] = raw(0x7fc00000);
		TS_ASSERT(!pose.skin(m, out, e));
		m = mesh();
		m.palettes[0][1] = 99;
		TS_ASSERT(!pose.skin(m, out, e));
		m = mesh();
		m.vertices[2].nx = 0;
		TS_ASSERT(!pose.skin(m, out, e));
		m = mesh();
		m.indices[2] = 9;
		TS_ASSERT(!pose.skin(m, out, e));
		m = mesh();
		m.vertices[1].v = raw(0x7fc00000);
		TS_ASSERT(!pose.skin(m, out, e));
		TS_ASSERT_EQUALS(out.size(), 1u);
		TS_ASSERT(!out.empty() && out[0].x == 123);
	}

	void testOpposingInfluencesCannotPublishAZeroNormal() {
		Error e;
		Pose pose;
		Mesh m = mesh();
		m.vertices[2].weights[0] = m.vertices[2].weights[1] = 0.5f;
		TS_ASSERT(pose.bind(rig(), m, e));
		auto k = key(11, 0, 1, 0);
		k.rotation.z = 1;
		k.rotation.w = 0;
		TS_ASSERT(pose.apply({k}, 1, {}, e));
		TS_ASSERT(pose.finish(e));
		Vertices out;
		TS_ASSERT(!pose.skin(m, out, e));
		TS_ASSERT(out.empty());
	}

	void testSplitRespects16BitVertexLimit() {
		Error e;
		for (uint count : {65535u, 65536u}) {
			Mesh m = shared();
			m.vertices[2] = m.vertices[0];
			m.vertices.resize(count, m.vertices[0]);
			m.indices.clear();
			for (uint i = 0; i < 65535; ++i)
				m.indices.push_back(i);
			if (count == 65536) {
				m.indices.push_back(0);
				m.indices.push_back(1);
				m.indices.push_back(65535);
			}
			m.batches[0].maxVertex = count - 1;
			m.batches[0].triangleCount = m.indices.size() / 3;
			auto &second = m.batches[1];
			second.startIndex = m.indices.size();
			second.triangleCount = 1;
			for (uint i = 0; i < 3; ++i)
				m.indices.push_back(i);
			TS_ASSERT_EQUALS(Pose::splitPalettes(m, e), count == 65535);
			TS_ASSERT_EQUALS(m.vertices.size(), 65536u);
			TS_ASSERT_EQUALS(second.maxVertex, count == 65535 ? 65535u : 2u);
			TS_ASSERT_EQUALS(m.indices[second.startIndex + 1], count == 65535 ? 65535u : 1u);
		}
	}

	void testPaletteConflictsSplitOnceAndPreserveAttributes() {
		Error e;
		Mesh m = shared();
		Pose pose;
		TS_ASSERT(!pose.bind(rig(), m, e));
		TS_ASSERT(Pose::splitPalettes(m, e));
		TS_ASSERT_EQUALS(m.vertices.size(), 5u);
		const uint16 indices[] = {0, 1, 2, 0, 3, 4, 4, 3, 0};
		TS_ASSERT_SAME_DATA(m.indices.data(), indices, sizeof(indices));
		TS_ASSERT_EQUALS(m.batches[0].maxVertex, 2u);
		TS_ASSERT_EQUALS(m.batches[1].minVertex, 0u);
		TS_ASSERT_EQUALS(m.batches[1].maxVertex, 4u);
		TS_ASSERT_EQUALS(m.vertices.back().u, 0.125f);
		TS_ASSERT_EQUALS(m.vertices.back().alpha, 0.875f);
		TS_ASSERT(Pose::splitPalettes(m, e));
		TS_ASSERT_EQUALS(m.vertices.size(), 5u);
		TS_ASSERT(pose.bind(rig(), m, e));
		TS_ASSERT(pose.apply({key(12, 0, 0, 2)}, 1, {}, e));
		TS_ASSERT(pose.finish(e));
		Vertices out;
		TS_ASSERT(pose.skin(m, out, e));
		if (out.size() == 5) {
			TS_ASSERT_EQUALS(out[1].z, 0);
			TS_ASSERT_EQUALS(out[3].z, 3);
			TS_ASSERT_EQUALS(out[4].z, 2.25f);
		}
	}

	void testSplitUpdatesBothBoundsAndRejectsBrokenRangesAtomically() {
		Error e;
		Mesh m = shared();
		m.vertices[0].joints[0] = 1;
		TS_ASSERT(Pose::splitPalettes(m, e));
		TS_ASSERT_EQUALS(m.batches[1].minVertex, 3u);
		TS_ASSERT_EQUALS(m.batches[1].maxVertex, 5u);
		m = shared();
		m.indices.back() = 9;
		TS_ASSERT(!Pose::splitPalettes(m, e));
		TS_ASSERT_EQUALS(m.indices[4], 1);
		TS_ASSERT_EQUALS(m.vertices.size(), 3u);
		TS_ASSERT_EQUALS(m.batches[1].maxVertex, 2u);
		m = shared();
		m.batches[1].triangleCount = 0xffffffffu;
		TS_ASSERT(!Pose::splitPalettes(m, e));
		m = shared();
		m.batches[1].palette = 2;
		TS_ASSERT(!Pose::splitPalettes(m, e));
		m = shared();
		m.vertices[1].joints[0] = 3;
		TS_ASSERT(!Pose::splitPalettes(m, e));
		m = shared();
		m.indices[1] = 0;
		TS_ASSERT(!Pose::splitPalettes(m, e));
	}

	void testRestUsesParentRotationBeforeLocalRotation() {
		Error e;
		Pose pose;
		auto s = rig();
		// Quarter turns around Z at the root and X at the middle joint.
		s.joints[0].components[5] = s.joints[0].components[6] = 0.70710678f;
		s.joints[1].components[3] = s.joints[1].components[6] = 0.70710678f;
		const Mesh m = mesh();
		TS_ASSERT(pose.bind(s, m, e));
		Telltale::AgentPose tip;
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_DELTA(tip.position.x(), 2, 0.00001f);
		TS_ASSERT_DELTA(tip.position.y(), 0, 0.00001f);
		TS_ASSERT_DELTA(tip.rotation.y(), 0.5f, 0.00001f);
		TS_ASSERT(!pose.joint(13, tip));
		TS_ASSERT_DELTA(tip.position.x(), 2, 0.00001f);
		Vertices out;
		TS_ASSERT(pose.skin(m, out, e));
		TS_ASSERT_EQUALS(out.size(), 3u);
		for (uint i = 0; i < out.size(); ++i) {
			TS_ASSERT_DELTA(out[i].x, m.vertices[i].x, 0.00001f);
			TS_ASSERT_DELTA(out[i].y, m.vertices[i].y, 0.00001f);
			TS_ASSERT_DELTA(out[i].nx, 1, 0.00001f);
		}
		TS_ASSERT(pose.apply({key(10, 1, 0, 0)}, 1, {}, e));
		TS_ASSERT(!pose.joint(12, tip));
		TS_ASSERT(!pose.skin(m, out, e));
		TS_ASSERT(pose.finish(e));
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_DELTA(tip.position.x(), 1, 0.00001f);
		TS_ASSERT_DELTA(tip.position.y(), -1, 0.00001f);
		pose.reset();
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_DELTA(tip.position.x(), 2, 0.00001f);
	}

	void testTranslationUsesAxisScaleAndUnscaledRestLength() {
		Error e;
		Pose pose;
		auto s = rig();
		auto &c = s.joints[1].components;
		// Rest (6, 4, 0) divided by (2, 1, 1) has length five.
		c[0] = 6;
		c[1] = 4;
		c[17] = c[20] = 2;
		s.joints[2].components[2] = 0;
		TS_ASSERT(pose.bind(s, mesh(), e));
		TS_ASSERT(pose.apply({key(11, 0.25f, -0.5f, 0.125f), key(12, 0.001f, 0, 0)}, 1, {}, e));
		TS_ASSERT(pose.finish(e));
		Telltale::AgentPose tip;
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_DELTA(tip.position.x(), 3.5f, 0.00001f);
		TS_ASSERT_DELTA(tip.position.y(), -2.5f, 0.00001f);
		TS_ASSERT_DELTA(tip.position.z(), 0.625f, 0.00001f);
	}

	void testStrongGroupMasksStillClampTheBlendedPose() {
		Error e;
		Pose pose;
		TS_ASSERT(pose.bind(rig(), mesh(), e));
		const Layer layer = {key(11, 0, 2, 0)};
		TS_ASSERT(pose.apply(layer, .5f, {mask("Arm", 20), mask("body", -10)}, e));
		TS_ASSERT(pose.apply(layer, .5f, {mask("Arm", -20)}, e));
		TS_ASSERT(pose.apply(layer, .5f, {mask("Arm", -30)}, e));
		TS_ASSERT(!pose.apply(layer, .5f, {mask("Arm", 101)}, e));
	}

	void testSignedGroupWeightsAndOrderedPartialLayers() {
		Error e;
		Pose pose;
		TS_ASSERT(pose.bind(rig(), mesh(), e));
		TS_ASSERT_EQUALS(pose.jointWeight(10, {}), 1.f);
		TS_ASSERT_EQUALS(pose.jointWeight(99, {}), 0.f);
		TS_ASSERT_EQUALS(pose.jointWeight(11, {mask("body", 1), mask("Arm", -1)}), .5f);
		TS_ASSERT_EQUALS(pose.jointWeight(12, {mask("body", 1), mask("Arm", -1)}), 0.f);
		TS_ASSERT_EQUALS(pose.jointWeight(11, {mask("Arm", 10)}), 1.f);
		const Layer layer = {key(10, 2, 0, 0), key(11, 0, 2, 0), key(12, 0, 0, 2)};
		TS_ASSERT(pose.apply(layer, 0.5f, {mask("body", 1), mask("Arm", -1)}, e));
		TS_ASSERT(pose.finish(e));
		Telltale::AgentPose tip;
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_DELTA(tip.position.x(), 1.5f, 0.00001f);
		TS_ASSERT_DELTA(tip.position.y(), 2.5f, 0.00001f);
		TS_ASSERT_DELTA(tip.position.z(), 3, 0.00001f);
		// Saturate the mask before applying the layer's contribution.
		TS_ASSERT(pose.apply(layer, 0.5f, {mask("Body", 10), mask("Arm", -10)}, e));
		TS_ASSERT(pose.apply({key(13, 1, 1, 1), key(12, 0, 0, 0)}, 0.25f, {}, e));
		TS_ASSERT(pose.finish(e));
		TS_ASSERT(pose.joint(12, tip));
		TS_ASSERT_DELTA(tip.position.x(), 1.75f, 0.00001f);
		TS_ASSERT_DELTA(tip.position.y(), 3.25f, 0.00001f);
		TS_ASSERT_DELTA(tip.position.z(), 2.25f, 0.00001f);
	}

	void testBlendUsesShortestArcAndSkinsNormalsWithoutTranslation() {
		Error e;
		Pose pose;
		const Mesh m = mesh();
		TS_ASSERT(pose.bind(rig(), m, e));
		auto k = key(11, 0, 1, 0);
		k.rotation.z = -0.70710678f;
		k.rotation.w = -0.70710678f;
		TS_ASSERT(pose.apply({k}, 0.5f, {}, e));
		TS_ASSERT(pose.finish(e));
		Telltale::AgentPose p;
		TS_ASSERT(pose.joint(11, p));
		TS_ASSERT_DELTA(p.rotation.z(), 0.38268343f, 0.00001f);
		TS_ASSERT_DELTA(p.rotation.w(), 0.92387953f, 0.00001f);
		TS_ASSERT(pose.apply({k}, 1, {}, e));
		TS_ASSERT(pose.finish(e));
		Vertices out;
		TS_ASSERT(pose.skin(m, out, e));
		TS_ASSERT_EQUALS(out.size(), 3u);
		if (out.size() != 3)
			return;
		TS_ASSERT_DELTA(out[1].x, 0, 0.00001f);
		TS_ASSERT_DELTA(out[1].y, 2, 0.00001f);
		TS_ASSERT_DELTA(out[2].x, 1.25f, 0.00001f);
		TS_ASSERT_DELTA(out[2].y, 2.75f, 0.00001f);
		TS_ASSERT_DELTA(out[2].nx, 0.31622777f, 0.00001f);
		TS_ASSERT_DELTA(out[2].ny, 0.94868330f, 0.00001f);
		TS_ASSERT_EQUALS(out[2].u, m.vertices[2].u);
		TS_ASSERT_EQUALS(out[2].alpha, m.vertices[2].alpha);
		TS_ASSERT_EQUALS(out[2].weights[1], m.vertices[2].weights[1]);
	}
};
