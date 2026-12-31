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
#include "telltale/script_scheduler.h"
#include "telltale/world_motion.h"
#include "telltale/world_view.h"

namespace Telltale {
struct CinematicTestAccess {
	static void makeTerminalAnimation(Cinematic &clip) {
		clip._duration = 2;
		clip._targets.resize(1);
		clip._targets[0].name = "Guybrush";
		clip._targets[0].resources.push_back(0);
		clip._resources.resize(1);
		auto &resource = clip._resources[0];
		resource.type = CinematicResource::kAnimation;
		resource.duration = 1;
		resource.reference = "getup.anm";
		resource.intervals.emplace_back();
		resource.intervals.back().start = 1;
		resource.intervals.back().end = 2;
		resource.channels.emplace_back();
		resource.channels.back().property = CinematicChannel::kTime;
		resource.channels.back().keys.emplace_back();
	}
	static void addFadingContribution(Cinematic &clip) {
		auto &resource = clip._resources[0];
		resource.channels.emplace_back();
		auto &channel = resource.channels.back();
		channel.property = 0x9bd341586e7fb5f6ULL;
		for (const auto &entry : {std::pair<float, float>(1, 0), {1.25f, 1}, {1.75f, 1}, {2, 0}}) {
			channel.keys.emplace_back();
			channel.keys.back().time = entry.first;
			channel.keys.back().value.components[0] = entry.second;
		}
	}
	static void addSecondFadingTerminalAnimation(Cinematic &clip) {
		clip._resources.push_back(clip._resources[0]);
		clip._resources[1].reference = "getup-second.anm";
		clip._resources[1].channels.back().keys[2].time = 1.6f;
		clip._targets[0].resources.push_back(1);
	}
	static void addNonterminalAnimation(Cinematic &clip) {
		clip._resources.emplace_back();
		auto &resource = clip._resources.back();
		resource.type = CinematicResource::kAnimation;
		resource.duration = .5f;
		resource.reference = "gesture.anm";
		resource.intervals.emplace_back();
		resource.intervals.back().start = 0;
		resource.intervals.back().end = 1.5f;
		resource.channels.emplace_back();
		resource.channels.back().property = CinematicChannel::kTime;
		resource.channels.back().keys.emplace_back();
		clip._targets[0].resources.push_back(1);
	}
	static void makeHeldAnimation(Cinematic &clip) {
		clip._duration = .4f;
		clip._targets.resize(1);
		clip._targets[0].name = "default";
		clip._targets[0].resources.push_back(0);
		clip._resources.resize(1);
		auto &resource = clip._resources[0];
		resource.type = CinematicResource::kAnimation;
		resource.duration = 1.5667f;
		resource.intervals.emplace_back();
		resource.intervals.back().start = 0;
		resource.intervals.back().end = .4f;
		resource.channels.emplace_back();
		resource.channels.back().property = CinematicChannel::kTime;
		resource.channels.back().keys.emplace_back();
		resource.reference = "wheelA.anm";
		clip._resources.emplace_back();
		clip._resources.back().type = CinematicResource::kSound;
		clip._resources.back().reference = "sample.wav";
		clip._targets[0].resources.push_back(1);
	}
	static void addWeight(Cinematic &clip) { clip._resources[0].weights.emplace_back(); }
	static void clearWeights(Cinematic &clip) { clip._resources[0].weights.clear(); }
	static void setLooping(Cinematic &clip, bool value) { clip._resources[0].intervals[0].looping = value; }
	static void setStart(Cinematic &clip, float value) { clip._resources[0].intervals[0].start = value; }
	static void setEnd(Cinematic &clip, float value) { clip._resources[0].intervals[0].end = value; }
	static void setDuration(Cinematic &clip, float value) { clip._resources[0].duration = value; }
	static void setTarget(Cinematic &clip, const Common::String &name) { clip._targets[0].name = name; }
	static void duplicateResource(Cinematic &clip) { clip._targets[0].resources.push_back(0); }
	static void removeLastResource(Cinematic &clip) { clip._targets[0].resources.pop_back(); }
	static void addInlineResource(Cinematic &clip) {
		clip._resources.emplace_back();
		clip._resources.back().type = CinematicResource::kInline;
		clip._targets[0].resources.push_back(2);
	}
};
}

namespace Telltale {

struct WorldMotionTestAccess {
	static bool attachedAssemblyPickThrough() {
		WorldView view;
		view._attachmentParents = {1, 0xffffffff, 1, 1, 1, 5};
		view._jointAttached = {0, 0, 1, 0, 1, 1};
		view._selectable = {1, 0, 0, 0, 1, 0};
		view._transparentPickDepth = {0, 1, 0, 0, 0, 0};
		view.markJointAttachedPickThrough();
		return view._transparentPickDepth[0] == 0 && view._transparentPickDepth[1] == 1 &&
		       view._transparentPickDepth[2] == 1 && view._transparentPickDepth[3] == 0 &&
		       view._transparentPickDepth[4] == 0 && view._transparentPickDepth[5] == 0;
	}

	static bool overlayPassOrder() {
		WorldView view;
		view._actors.resize(2);
		view._actors[0].agent = 3; // Near, depth-tested object is stored first.
		view._actors[0].testDepth = true;
		view._actors[1].agent = 7; // Flat map plate shares the layer.
		view._actors[1].testDepth = false;
		Common::Array<uint> overlayActors, overlayModes, worldActors;
		for (uint pass = 0; pass < WorldView::drawPassCount(true); ++pass) {
			for (const auto &actor : view._actors) {
				if (WorldView::inDrawPass(actor, true, pass)) {
					overlayActors.push_back(actor.agent);
					overlayModes.push_back(pass % 2);
				}
			}
		}
		for (uint pass = 0; pass < WorldView::drawPassCount(false); ++pass)
			for (const auto &actor : view._actors)
				if (WorldView::inDrawPass(actor, false, pass))
					worldActors.push_back(actor.agent);
		static const uint expectedOverlay[] = {7, 7, 3, 3};
		static const uint expectedModes[] = {0, 1, 0, 1};
		static const uint expectedWorld[] = {3, 7, 3, 7};
		if (overlayActors.size() != ARRAYSIZE(expectedOverlay) || overlayModes.size() != ARRAYSIZE(expectedModes) ||
		    worldActors.size() != ARRAYSIZE(expectedWorld))
			return false;
		for (uint i = 0; i < ARRAYSIZE(expectedOverlay); ++i)
			if (overlayActors[i] != expectedOverlay[i] || overlayModes[i] != expectedModes[i] || worldActors[i] != expectedWorld[i])
				return false;
		return true;
	}

	static bool add(WorldMotion &motion, const Cinematic &clip, float time, float weight, int priority, uint depth) {
		motion._agents.resize(1);
		Diagnostic error;
		return motion.add(0, clip, 0, time, weight, priority, depth, error);
	}

	static void useStore(WorldMotion &motion, const ResourceStore &store) {
		motion._store = &store;
	}

	static void prepareIdle(WorldMotion &motion, const ResourceStore &store) {
		motion._store = &store;
		motion._agents.resize(1);
	}

	static bool idleClip(WorldMotion &motion, const Common::String &file, Diagnostic &error) {
		return motion.idleClip(0, file, 0, -1000000, error);
	}

	static uint missingCount(const WorldMotion &motion) {
		return motion._missingLayers.size();
	}

	static bool attach(WorldMotion &motion, Cinematic &clip, bool ambiguous) {
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(clip.targets());
		targets.resize(ambiguous ? 3 : 2);
		targets[0].name = "Rope";
		targets[0].parent = targets[0].joint = "Vessel";
		targets[1].name = "VesselA";
		if (ambiguous)
			targets[2].name = "VesselB";
		motion._agents.resize(3);
		motion._agents[0].name = "Rope";
		motion._agents[1].name = "VesselA";
		motion._agents[2].name = "VesselB";
		motion._agents[1].mesh = motion._agents[2].mesh = "vessel.d3dmesh";
		Diagnostic error;
		return motion.add(0, clip, 0, 0, 1, 0, 1, error);
	}

	static bool usesBounds(const PropertySet &props, bool rendered) {
		WorldView::SelectionBox box;
		return box.read(&props, rendered);
	}

	static bool hold(const CinematicResource &resource, float time, float length) {
		return WorldMotion::holdIdlePose(resource, time, length);
	}

	static bool changeModelAndRestore(const Cinematic &clip) {
		WorldView view;
		ScriptScheduler scheduler;
		ResourceStore store;
		Diagnostic error;
		view._actors.resize(2);
		view._actors[1].agent = 1;
		view._meshes.resize(2);
		view._meshes[0].filename = "first.d3dmesh";
		view._meshes[1].filename = "second.d3dmesh";
		view._meshes[0].batches.resize(1);
		view._meshes[1].batches.resize(2);
		if (!add(view._motion, clip, 1, 1, 1, 0) || !view.updateActors(store, scheduler, error))
			return false;
		const auto &moved = view._actors[1];
		if (moved.agent != 0 || moved.mesh != 1 || moved.groups.size() != 2 || moved.layer != 5)
			return false;
		view._motion._agents[0].tracks.clear();
		if (!view.updateActors(store, scheduler, error))
			return false;
		const auto &reset = view._actors[0];
		return !reset.agent && !reset.mesh && !reset.layer && reset.groups.size() == 1;
	}

	static float ambient(const Cinematic &clip) {
		WorldMotion motion;
		WorldLighting lights;
		lights._sceneAgent = 0;
		lights._groups.resize(1);
		lights._sources.emplace_back();
		auto &source = lights._sources.back();
		source.groups.push_back(0);
		source.type = 2;
		source.color.set(1, 1, 1);
		Diagnostic error;
		ScriptScheduler scheduler;
		AgentPose camera;
		if (!add(motion, clip, 1, 1, 1, 0) || !lights.sample(scheduler, motion, camera, error))
			return -1;
		return lights._groups[0].ambient.x();
	}

	static bool sampleVoice(const char *mesh) {
		WorldMotion motion;
		motion._agents.resize(1);
		motion._agents[0].mesh = mesh;
		PropertySet props;
		CinematicCue cue;
		cue.target = "offstage";
		Diagnostic error;
		return motion.speak(0, props, cue, error);
	}

	static bool apply(WorldMotion &motion) {
		Diagnostic error;
		return motion.apply(motion._agents[0], error);
	}
};

} // End of namespace Telltale

class TelltaleWorldMotionTestSuite : public CxxTest::TestSuite {
	struct Fixture {
		Telltale::Cinematic clip;

		Fixture(bool blocking = false) {
			auto &targets = const_cast<Common::Array<Telltale::CinematicTarget> &>(clip.targets());
			auto &resources = const_cast<Common::Array<Telltale::CinematicResource> &>(clip.resources());
			targets.emplace_back();
			targets[0].name = "default";
			targets[0].resources.push_back(0);
			resources.emplace_back();
			resources[0].priority = 100000;
			resources[0].flags = blocking ? 16 : 8;
		}

		void channel(uint64 property, Telltale::MenuValue::Type type, float x, float y = 0, float z = 0, float w = 0) {
			auto &r = const_cast<Telltale::CinematicResource &>(clip.resources()[0]);
			r.channels.emplace_back();
			auto &c = r.channels.back();
			c.property = property;
			c.keys.emplace_back();
			c.keys[0].tangent = 1;
			auto &value = c.keys[0].value;
			value.type = type;
			value.components[0] = x;
			value.components[1] = y;
			value.components[2] = z;
			value.components[3] = w;
		}

		void block(float x, float weight, float qy = 0, float qw = 1) {
			channel(0x9bd341586e7fb5f6ULL, Telltale::MenuValue::kFloat, weight);
			channel(0x53f29be330d2d613ULL, Telltale::MenuValue::kQuaternion, 0, qy, 0, qw);
			channel(0xa1fb3b4404d8c439ULL, Telltale::MenuValue::kVector, x);
		}
	};

public:
	void testOnlyJointAttachedUnselectableAssemblySiblingsPassThePickDepth() {
		TS_ASSERT(Telltale::WorldMotionTestAccess::attachedAssemblyPickThrough());
	}

	void testAnimatedOverlayDrawsFlatAndDepthTestedActorsInSeparatePasses() {
		TS_ASSERT(Telltale::WorldMotionTestAccess::overlayPassOrder());
	}

	void testSmallPropUsesItsInteractionBoxWithoutCoveringLargeMeshes() {
		using namespace Telltale;
		PropertySet props;
		auto &name = props.entries[Preferences::hash("Useable - Name", 14)];
		name.type = PropertyValue::kString;
		name.string = "key";
		TS_ASSERT(!WorldMotionTestAccess::usesBounds(props, false));
		props.entries[Preferences::hash("Extents Min", 11)].type = PropertyValue::kVector3;
		const uint64 extent = Preferences::hash("Extents Max", 11);
		props.entries[extent].type = PropertyValue::kVector3;
		props.entries[extent].components[2] = .25f;
		TS_ASSERT(WorldMotionTestAccess::usesBounds(props, false));
		TS_ASSERT(!WorldMotionTestAccess::usesBounds(props, true));
		auto &radius = props.entries[Preferences::hash("Walk Radius", 11)];
		radius.type = PropertyValue::kFloat;
		radius.components[0] = .5f;
		TS_ASSERT(WorldMotionTestAccess::usesBounds(props, true));
		props.entries[extent].components[2] = 2;
		TS_ASSERT(!WorldMotionTestAccess::usesBounds(props, true));
		TS_ASSERT(WorldMotionTestAccess::usesBounds(props, false));
	}

	void testOffstageVoiceNeedsNoMouthRig() {
		TS_ASSERT(Telltale::WorldMotionTestAccess::sampleVoice(""));
		TS_ASSERT(!Telltale::WorldMotionTestAccess::sampleVoice("actor.d3dmesh"));
	}

	void testAbsentNestedClipsDoNotInterruptOtherTracksOrMaskInvalidNames() {
		using namespace Telltale;
		ResourceStore store;
		for (const char *file : {"absent.anm", "absent.chore", "../bad.anm", "../bad.chore"}) {
			WorldMotion motion;
			WorldMotionTestAccess::useStore(motion, store);
			Fixture track(true);
			track.block(5, 1);
			auto &resources = const_cast<Common::Array<CinematicResource> &>(track.clip.resources());
			auto &targets = const_cast<Common::Array<CinematicTarget> &>(track.clip.targets());
			resources.emplace_back();
			auto &r = resources.back();
			r.reference = file;
			r.type = r.reference.hasSuffix(".anm") ? CinematicResource::kAnimation : CinematicResource::kChore;
			r.duration = 1;
			r.intervals.emplace_back();
			r.intervals.back().end = 1;
			r.channels.emplace_back();
			r.channels.back().property = 0x4bd6a30fa6dcd355ULL;
			r.channels.back().keys.emplace_back();
			r.channels.back().keys.back().value.type = MenuValue::kFloat;
			targets[0].resources.push_back(1);
			const bool absent = *file == 'a';
			TS_ASSERT_EQUALS(WorldMotionTestAccess::add(motion, track.clip, .25f, 1, 1, 0), absent);
			if (absent) {
				TS_ASSERT(WorldMotionTestAccess::add(motion, track.clip, .5f, 1, 1, 0));
				TS_ASSERT(WorldMotionTestAccess::apply(motion));
				AgentPose pose;
				motion.local(0, pose);
				TS_ASSERT_EQUALS(pose.position.x(), 5);
			}
		}
	}

	void testMissingIdleLayersAreOptionalButInvalidIdleNamesStayStrict() {
		using namespace Telltale;
		ResourceStore store;
		WorldMotion motion;
		WorldMotionTestAccess::prepareIdle(motion, store);
		Diagnostic error;
		TS_ASSERT(WorldMotionTestAccess::idleClip(motion, "absent.chore", error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(WorldMotionTestAccess::missingCount(motion), 1U);
		TS_ASSERT(WorldMotionTestAccess::idleClip(motion, "absent.chore", error));
		TS_ASSERT_EQUALS(WorldMotionTestAccess::missingCount(motion), 1U);
		TS_ASSERT(WorldMotionTestAccess::idleClip(motion, "absent.anm", error));
		TS_ASSERT_EQUALS(WorldMotionTestAccess::missingCount(motion), 2U);
		TS_ASSERT(!WorldMotionTestAccess::idleClip(motion, "../bad.chore", error));
		TS_ASSERT_EQUALS(error.code, "invalid_chore_name");
	}

	void testAttachedEffectKeepsItsOffsetWhileVisibilityChanges() {
		using namespace Telltale;
		WorldMotion motion;
		Fixture track;
		track.channel(0x9c3c5c9dcb9e790eULL, MenuValue::kBool, 0);
		auto &binding = const_cast<CinematicTarget &>(track.clip.targets()[0]);
		binding.offset.z = .25f;
		binding.rotation.w = 1;
		TS_ASSERT(WorldMotionTestAccess::attach(motion, track.clip, false));
		AgentPose pose;
		pose.position.set(1, 2, 3);
		motion.local(0, pose);
		TS_ASSERT_EQUALS(pose.position.z(), .25f);
		TS_ASSERT_EQUALS(pose.position.x(), 0);
	}

	void testModelAndLayerFollowActiveKeysAndReleaseTogether() {
		using namespace Telltale;
		Fixture track;
		track.channel(CinematicChannel::kMesh, MenuValue::kString, 0);
		track.channel(CinematicChannel::kLayer, MenuValue::kInt, 0);
		auto &r = const_cast<CinematicResource &>(track.clip.resources()[0]);
		r.channels[0].keys[0].value.string = "second.d3dmesh";
		r.channels[1].keys[0].value.integer = 5;
		TS_ASSERT(WorldMotionTestAccess::changeModelAndRestore(track.clip));
	}

	void testAmbientScaleUsesTheSceneAgent() {
		using namespace Telltale;
		Fixture track;
		track.channel(0xe41fc30dd3a33f09ULL, MenuValue::kFloat, .375f);
		TS_ASSERT_EQUALS(WorldMotionTestAccess::ambient(track.clip), .375f);
	}

	void testSamplingIncludesEffectsCreatedAfterTheFirstFrame() {
		using namespace Telltale;
		ScriptScheduler scheduler;
		auto &scenes = const_cast<Common::Array<ScriptScheduler::SceneRegistration> &>(scheduler.scenes());
		scenes.resize(1);
		auto &agents = scenes[0].definition.agents;
		agents.resize(1);
		agents[0].name = "Actor";
		ResourceStore store;
		WorldMotion motion;
		Diagnostic error;
		TS_ASSERT(motion.load(store, scheduler, 0, error));
		TS_ASSERT(motion.sample(scheduler, error));
		agents.resize(2);
		agents[1].name = "AttachedEffect";
		TS_ASSERT(motion.sample(scheduler, error));
		TS_ASSERT_EQUALS(motion.agentCount(), 2u);
		agents.resize(1);
		TS_ASSERT(!motion.sample(scheduler, error));
	}

	void testTemplateParentResolvesOnlyTheInstanceInTheSameAction() {
		using namespace Telltale;
		Cinematic clip, other;
		WorldMotion motion;
		TS_ASSERT(WorldMotionTestAccess::attach(motion, clip, false));
		int parent = -1;
		uint64 joint = 0;
		TS_ASSERT(motion.attachment(0, parent, joint));
		TS_ASSERT_EQUALS(parent, 1);
		TS_ASSERT_EQUALS(joint, 0u);
		WorldMotion ambiguous;
		TS_ASSERT(!WorldMotionTestAccess::attach(ambiguous, other, true));
	}

	void testRepeatingIdleHoldsThroughItsShortLeadInOnly() {
		using namespace Telltale;
		CinematicResource base;
		base.type = CinematicResource::kAnimation;
		base.priority = 1;
		base.duration = 2;
		base.intervals.emplace_back();
		auto &interval = base.intervals.back();
		interval.start = .25f;
		interval.end = 8;
		interval.looping = true;
		base.channels.emplace_back();
		auto &weight = base.channels.back();
		weight.property = 0x9bd341586e7fb5f6ULL;
		weight.keys.resize(2);
		for (auto &k : weight.keys)
			k.value.components[0] = 1;
		TS_ASSERT(WorldMotionTestAccess::hold(base, 0, 8));
		TS_ASSERT(WorldMotionTestAccess::hold(base, .2f, 8));
		TS_ASSERT(!WorldMotionTestAccess::hold(base, .25f, 8));
		TS_ASSERT(!WorldMotionTestAccess::hold(base, -.1f, 8));
		TS_ASSERT(!WorldMotionTestAccess::hold(base, 0, 9));
		interval.looping = false;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, 0, 8));
		interval.looping = true;
		base.priority = 2;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, 0, 8));
		base.priority = 1;
		base.weights.emplace_back();
		TS_ASSERT(!WorldMotionTestAccess::hold(base, 0, 8));
		base.weights.clear();
		weight.keys[1].value.components[0] = .4f;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, 0, 8));
	}

	void testFullBodyIdleHoldsItsLastPoseUntilTheChoreLoops() {
		using namespace Telltale;
		CinematicResource base;
		base.type = CinematicResource::kAnimation;
		base.priority = 1;
		base.duration = .25f;
		base.intervals.emplace_back();
		auto &span = base.intervals.back();
		span.start = 0;
		span.end = base.duration;
		span.looping = false;
		base.channels.emplace_back();
		auto &weight = base.channels.back();
		weight.property = 0x9bd341586e7fb5f6ULL;
		weight.keys.emplace_back();
		weight.keys.back().value.components[0] = 1;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, .1f, 1));
		TS_ASSERT(WorldMotionTestAccess::hold(base, .25f, 1));
		TS_ASSERT(WorldMotionTestAccess::hold(base, .9f, 1));
		TS_ASSERT(!WorldMotionTestAccess::hold(base, 1, 1));
		span.start = .1f;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, .9f, 1));
		span.start = 0;
		span.end = .2f;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, .9f, 1));
		span.end = base.duration;
		weight.keys.back().value.components[0] = 0;
		TS_ASSERT(!WorldMotionTestAccess::hold(base, .9f, 1));
	}

	void testSimpleCompletedControllerHoldsOnlyItsUnweightedTerminalAnimation() {
		using namespace Telltale;
		Cinematic clip;
		CinematicTestAccess::makeHeldAnimation(clip);
		TS_ASSERT(clip.heldAnimation() != nullptr);
		TS_ASSERT_EQUALS(clip.heldAnimation()->reference, "wheelA.anm");
		CinematicTestAccess::setStart(clip, -.000001f);
		TS_ASSERT(clip.heldAnimation() != nullptr);
		CinematicTestAccess::setStart(clip, -.001f);
		TS_ASSERT(clip.heldAnimation() == nullptr);
		CinematicTestAccess::setStart(clip, 0);
		CinematicTestAccess::addWeight(clip);
		TS_ASSERT(clip.heldAnimation() == nullptr);
		CinematicTestAccess::clearWeights(clip);
		CinematicTestAccess::setLooping(clip, true);
		TS_ASSERT(clip.heldAnimation() == nullptr);
		CinematicTestAccess::setLooping(clip, false);
		CinematicTestAccess::setTarget(clip, "wheelA");
		TS_ASSERT(clip.heldAnimation() == nullptr);
		CinematicTestAccess::setTarget(clip, "default");
		CinematicTestAccess::duplicateResource(clip);
		TS_ASSERT(clip.heldAnimation() == nullptr);
		CinematicTestAccess::removeLastResource(clip);
		CinematicTestAccess::addInlineResource(clip);
		TS_ASSERT(clip.heldAnimation() == nullptr);
	}

	void testChoreTerminalPoseRequiresAFullWeightAnimationEndingAtClipEnd() {
		using namespace Telltale;
		Cinematic clip;
		CinematicTestAccess::makeTerminalAnimation(clip);
		TS_ASSERT(clip.terminalAnimation(0));
		TS_ASSERT(clip.targetHasPose(0));
		TS_ASSERT_EQUALS(clip.terminalAnimation(1), false);
		CinematicTestAccess::setStart(clip, .5f);
		TS_ASSERT(clip.terminalAnimation(0));
		CinematicTestAccess::setEnd(clip, 1.999f);
		TS_ASSERT(!clip.terminalAnimation(0));
		CinematicTestAccess::setEnd(clip, 2);
		CinematicTestAccess::setLooping(clip, true);
		TS_ASSERT(!clip.terminalAnimation(0));
		CinematicTestAccess::setLooping(clip, false);
		CinematicTestAccess::addWeight(clip);
		TS_ASSERT(!clip.terminalAnimation(0));
		CinematicTestAccess::clearWeights(clip);
		CinematicTestAccess::setDuration(clip, 2.1f);
		TS_ASSERT(!clip.terminalAnimation(0));
	}

	void testTerminalPoseUsesLastFullContributionKeyBeforeFadeOut() {
		using namespace Telltale;
		Cinematic clip;
		CinematicTestAccess::makeTerminalAnimation(clip);
		CinematicTestAccess::addFadingContribution(clip);
		CinematicTestAccess::addSecondFadingTerminalAnimation(clip);
		float time = -1;
		TS_ASSERT(clip.terminalAnimation(0));
		TS_ASSERT(clip.terminalPoseTime(0, time));
		TS_ASSERT_DELTA(time, 1.75f, .0001f);
		TS_ASSERT(clip.terminalAnimation(1));
		TS_ASSERT(clip.terminalPoseTime(1, time));
		TS_ASSERT_DELTA(time, 1.6f, .0001f);

		// A malformed envelope must not leave a partially weighted pose behind.
		CinematicTestAccess::setEnd(clip, 1.9f);
		TS_ASSERT(!clip.terminalAnimation(0));
		TS_ASSERT(!clip.terminalPoseTime(0, time));
	}

	void testTerminalPoseSnapshotDropsNonterminalResources() {
		using namespace Telltale;
		Cinematic clip;
		CinematicTestAccess::makeTerminalAnimation(clip);
		CinematicTestAccess::addNonterminalAnimation(clip);
		const Cinematic snapshot = clip.terminalPoseSnapshot(0);
		TS_ASSERT_EQUALS(snapshot.resources().size(), 1u);
		TS_ASSERT_EQUALS(snapshot.targets().size(), 1u);
		TS_ASSERT_EQUALS(snapshot.targets()[0].resources.size(), 1u);
		TS_ASSERT(snapshot.terminalAnimation(snapshot.targets()[0].resources[0]));
	}

	void testBlockingReleasesToIdleAtZeroContribution() {
		using namespace Telltale;
		WorldMotion motion;
		Fixture idle(true), control(true);
		idle.block(2, 1);
		control.block(13, 0);
		TS_ASSERT(WorldMotionTestAccess::add(motion, idle.clip, 0, 1, -50, 1));
		TS_ASSERT(WorldMotionTestAccess::add(motion, control.clip, 0, 1, 0, 0));
		TS_ASSERT(WorldMotionTestAccess::apply(motion));
		AgentPose pose;
		motion.local(0, pose);
		TS_ASSERT_DELTA(pose.position.x(), 2, .0001f);
	}

	void testParentBlockingOutranksNestedMovementAndBlendsRotation() {
		using namespace Telltale;
		WorldMotion motion;
		Fixture control(true), movement(true);
		control.block(6, .5f, .70710678f, .70710678f);
		movement.block(2, 1);
		TS_ASSERT(WorldMotionTestAccess::add(motion, control.clip, 0, 1, 0, 0));
		TS_ASSERT(WorldMotionTestAccess::add(motion, movement.clip, 0, 1, 1, 1));
		TS_ASSERT(WorldMotionTestAccess::apply(motion));
		AgentPose pose;
		motion.local(0, pose);
		TS_ASSERT_DELTA(pose.position.x(), 4, .0001f);
		TS_ASSERT_DELTA(pose.rotation.y(), .38268343f, .0001f);
		TS_ASSERT_DELTA(pose.rotation.w(), .92387953f, .0001f);
	}

	void testHigherPriorityLightFadesOverBaseInEitherFileOrder() {
		using namespace Telltale;
		const uint64 key = 0x9bf739c3aa0cb52dULL;
		Fixture flash, base;
		flash.channel(key, MenuValue::kFloat, 5);
		base.channel(key, MenuValue::kFloat, 1);
		for (int first = 0; first < 2; ++first) {
			WorldMotion motion;
			for (int i = 0; i < 2; ++i) {
				if (i == first) {
					TS_ASSERT(WorldMotionTestAccess::add(motion, flash.clip, 0, .25f, 2, 1));
				} else {
					TS_ASSERT(WorldMotionTestAccess::add(motion, base.clip, 0, 1, 1, 1));
				}
			}
			TS_ASSERT(WorldMotionTestAccess::apply(motion));
			TS_ASSERT_DELTA(motion.scalar(0, key, 10), 2, .0001f);
		}
	}

	void testAxisScaleCanMirrorAndChangesIndependentlyOfSceneColor() {
		using namespace Telltale;
		const uint64 scale = 0x8535a38d15763109ULL;
		const uint64 color = 0x2718db2f25907aeeULL;
		WorldMotion motion;
		Fixture effect, flash;
		effect.channel(scale, MenuValue::kVector, -1, .25f, .75f);
		flash.channel(color, MenuValue::kColor, 1, .25f, .5f, 1);
		TS_ASSERT(WorldMotionTestAccess::add(motion, effect.clip, 0, 1, 0, 0));
		TS_ASSERT(WorldMotionTestAccess::add(motion, flash.clip, 0, .25f, 2, 1));
		TS_ASSERT(WorldMotionTestAccess::apply(motion));
		const auto axis = motion.vector(0, scale, Math::Vector3d(1, 1, 1));
		TS_ASSERT_DELTA(axis.x(), -1, .0001f);
		TS_ASSERT_DELTA(axis.y(), .25f, .0001f);
		TS_ASSERT_DELTA(axis.z(), .75f, .0001f);
		const auto tint = motion.vector(0, color, Math::Vector3d(0, .25f, 1));
		TS_ASSERT_DELTA(tint.x(), .25f, .0001f);
		TS_ASSERT_DELTA(tint.y(), .25f, .0001f);
		TS_ASSERT_DELTA(tint.z(), .875f, .0001f);
	}

	void testPartiallyWeightedLightRetainsUnanimatedSceneIntensity() {
		using namespace Telltale;
		const uint64 key = 0x9bf739c3aa0cb52dULL;
		WorldMotion motion;
		Fixture flash;
		flash.channel(key, MenuValue::kFloat, 6);
		TS_ASSERT(WorldMotionTestAccess::add(motion, flash.clip, 0, .25f, 2, 1));
		TS_ASSERT(WorldMotionTestAccess::apply(motion));
		TS_ASSERT_DELTA(motion.scalar(0, key, 2), 3, .0001f);
	}
};
