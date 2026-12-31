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
#include "fixtures.h"
#include "test/engines/telltale/font_fixture.h"
#include "test/engines/telltale/input_fixture.h"
#include "telltale/preferences.h"
#include "telltale/game.h"
#include "telltale/lua50/lstate.h"
#include "telltale/agent_pose.h"
#include <limits>

namespace Telltale {
Common::Array<Common::String> registeredCallbackNames(const ScriptScheduler &scheduler);
struct CursorStateTestAccess {
	static void cursorProperty(ScriptScheduler &scheduler) {
		scheduler._scenes.emplace_back();
		auto &scene = scheduler._scenes.back();
		scene.name = "room";
		scene.active = true;
		scene.definition.agents.emplace_back();
		scene.definition.agents[0].name = "lever";
		auto *lever = scheduler.agentObject(0, 0);
		lever->loaded = true;
		auto &entry = lever->properties.entries[Preferences::hash("Cursor", 6)];
		entry.type = PropertyValue::kPropertySetHandle;
		entry.string = "cursor_on.prop";
		auto &other = lever->properties.entries[Preferences::hash("Other", 5)];
		other.type = PropertyValue::kPropertySetHandle;
		other.string = "character.prop";
		auto &icon = lever->properties.entries[Preferences::hash("Item - Texture", 14)];
		icon.type = PropertyValue::kTextureHandle;
		icon.string = "icon.d3dtx";
		auto &cursor = lever->properties.entries[Preferences::hash("Cursor Texture", 14)];
		cursor.type = PropertyValue::kTextureHandle;
		auto &size = lever->properties.entries[Preferences::hash("Cursor Size", 11)];
		size.type = PropertyValue::kFloat;
		size.components[0] = 48;
	}
	static const char *name(const ScriptScheduler &scheduler) { return scheduler._cursorName; }
	static bool hidden(const ScriptScheduler &scheduler) { return scheduler._cursorHidden; }
};
struct DialogCallbackTestAccess {
	static ByteBuffer rootPropInline() {
		ByteBuffer bytes;
		auto symbol = [&](const char *name) {
			const uint64 hash = Preferences::hash(name, strlen(name));
			TelltaleFixtures::word(bytes, uint32(hash));
			TelltaleFixtures::word(bytes, uint32(hash >> 32));
		};
		TelltaleFixtures::word(bytes, 3);
		symbol("Symbol"); TelltaleFixtures::word(bytes, 1);
		TelltaleFixtures::word(bytes, 0x5fe50803); TelltaleFixtures::word(bytes, 0x99022105);
		TelltaleFixtures::word(bytes, 0); TelltaleFixtures::word(bytes, 0);
		symbol("Vector3"); TelltaleFixtures::word(bytes, 1);
		TelltaleFixtures::word(bytes, 0x04d8c439); TelltaleFixtures::word(bytes, 0xa1fb3b44);
		TelltaleFixtures::word(bytes, 0); TelltaleFixtures::word(bytes, 0); TelltaleFixtures::word(bytes, 0);
		symbol("Quaternion"); TelltaleFixtures::word(bytes, 1);
		TelltaleFixtures::word(bytes, 0x30d2d613); TelltaleFixtures::word(bytes, 0x53f29be3);
		TelltaleFixtures::word(bytes, 0); TelltaleFixtures::word(bytes, 0); TelltaleFixtures::word(bytes, 0);
		TelltaleFixtures::word(bytes, 0x3f800000);
		return bytes;
	}
	static bool setSpeech(ScriptScheduler &scheduler, uint count, Diagnostic &error) {
		scheduler._activeCues.clear();
		for (uint i = 0; i < count; ++i) {
			auto &cues = scheduler._activeCues;
			cues.emplace_back();
			auto &cue = cues.back();
			cue.id = i + 1;
			cue.playback = 8;
			cue.type = CinematicCue::kSpeech;
			cue.age = cue.elapsed = 2 - i;
			cue.end = 4;
			cue.subtitle = cue.target = i ? "B" : "A";
		}
		return scheduler.updateSubtitles(500, error);
	}
	static bool returnToNavigation(ScriptScheduler &scheduler) {
		scheduler._scenes.emplace_back();
		auto &world = scheduler._scenes.back();
		world.cameras = {0, 1, 2};
		world.cameraStack = {0, 1};
		ScriptScheduler::DialogPlayback dialog;
		dialog.scene = scheduler._scenes.size() - 1;
		Diagnostic error;
		if (!scheduler.selectDialogCamera(dialog, 2) ||
		    !scheduler.selectDialogCamera(dialog, "- underlying camera -", error) ||
		    world.cameraStack.size() != 2 || world.cameraStack.back() != 1 || dialog.camera != -1 ||
		    scheduler.selectDialogCamera(dialog, "missing camera", error))
			return false;
		// The final key of an exchange may already select the underlying
		// navigation camera. Ending the dialog must leave that push intact.
		return scheduler.selectDialogCamera(dialog, 2) && world.cameraStack.size() == 3 &&
		       scheduler.selectDialogCamera(dialog, 1) && world.cameraStack.size() == 2 &&
		       scheduler.selectDialogCamera(dialog, -1) && world.cameraStack.size() == 2 &&
		       world.cameraStack.back() == 1;
	}

	static bool placeDialogActor(ScriptScheduler &scheduler, Diagnostic &error) {
		uint scene, actor;
		if (!scheduler.activeAgent("other", 5, scene, actor))
			return false;
		Cinematic clip;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(clip.resources());
		targets.emplace_back();
		targets[0].name = "other";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &channel = resources[0].channels[0];
		channel.property = 0xa1fb3b4404d8c439ULL;
		channel.keys.emplace_back();
		channel.keys[0].time = .25f;
		auto &value = channel.keys[0].value;
		value.type = MenuValue::kVector;
		value.components[0] = 7;
		value.components[1] = 3;
		value.components[2] = -4;
		return scheduler.applyDialogBlocking(scene, clip, error);
	}

	static bool stageBlocking(ScriptScheduler &scheduler, const char *name, const char *parent, Diagnostic &error) {
		uint scene, actor;
		if (!scheduler.activeAgent(name, strlen(name), scene, actor))
			return false;
		auto &child = *scheduler.agentObject(scene, actor);
		return scheduler.stageDialogAttachment(scheduler._dialogs.back(), child, parent, true, error);
	}

	static bool stageJointAttachment(ScriptScheduler &scheduler, const char *name, const char *parent, Diagnostic &error) {
		uint scene, actor;
		if (!scheduler.activeAgent(name, strlen(name), scene, actor))
			return false;
		auto &child = *scheduler.agentObject(scene, actor);
		return scheduler.stageDialogAttachment(scheduler._dialogs.back(), child, parent, false, error);
	}

	static bool finish(ScriptScheduler &scheduler, bool cancelled, Diagnostic &error) {
		auto &dialog = scheduler._dialogs.back();
		dialog.cancelled = cancelled;
		const bool ok = scheduler.finishExchange(dialog, 1000, error);
		scheduler._dialogs.pop_back();
		return ok;
	}

	static bool visibilityLifecycle(ScriptScheduler &scheduler, bool initiallyHidden,
	                                bool animatedVisibility, bool explicitVisibility, bool expectedHidden,
	                                bool temporaryProp = true) {
		uint scene, agent;
		if (!scheduler.activeAgent("logic_hints", 11, scene, agent))
			return false;
		scheduler._scenes[scene].world = true;
		scheduler._scenes[scene].definition.agents[agent].inlineBytes = rootPropInline();
		auto *object = scheduler.agentObject(scene, agent);
		object->loaded = true;
		const uint64 meshKey = Preferences::hash("D3D Mesh", 8);
		const uint64 useableKey = Preferences::hash("Useable - Name", 14);
		if (temporaryProp) {
			auto &mesh = object->properties.entries[meshKey];
			mesh.type = PropertyValue::kD3DMeshHandle;
			mesh.string = "temporary-prop.d3dmesh";
			auto &useable = object->properties.entries[useableKey];
			useable.type = PropertyValue::kString;
			useable.string = "temporaryProp";
		} else {
			object->properties.entries.erase(meshKey);
			object->properties.entries.erase(useableKey);
		}
		object->hidden = initiallyHidden;
		ScriptScheduler::DialogPlayback dialog;
		dialog.plan.actions.clear();
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(dialog.timeline.clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(dialog.timeline.clip.resources());
		targets.emplace_back();
		targets[0].name = "logic_hints";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].type = CinematicResource::kChore;
		if (animatedVisibility) {
			targets[0].resources.push_back(1);
			resources.emplace_back();
			resources[1].type = CinematicResource::kInline;
			resources[1].channels.emplace_back();
			auto &channel = resources[1].channels.back();
			channel.property = ScriptScheduler::kActionVisible;
			channel.keys.emplace_back();
			channel.keys[0].value.type = MenuValue::kBool;
			channel.keys[0].value.boolean = true;
		}
		dialog.timeline.bindings.push_back({0, object});
		if (explicitVisibility) {
			DialogProperty action;
			action.agent = "logic_hints";
			action.key = ScriptScheduler::kActionVisible;
			action.value.type = PropertyValue::kBool;
			action.value.integer = 1;
			dialog.plan.actions.push_back(action);
		}
		scheduler.captureDialogVisibility(dialog);
		object->hidden = false; // The dialog's begin script reveals its temporary prop.
		scheduler.restoreDialogVisibility(dialog);
		return object->hidden == expectedHidden;
	}

	static void addPlayback(ScriptScheduler &scheduler) {
		scheduler._dialogs.emplace_back();
		auto &dialog = scheduler._dialogs.back();
		dialog.id = ++scheduler._lastDialogId;
		dialog.started = dialog.playing = true;
	}
	static const Common::String &name(const ScriptScheduler &scheduler, uint index) { return scheduler._eventCallbacks[index]; }
};
struct ProjectOptionTestAccess {
	static bool flag(const ScriptScheduler &scheduler, uint index) { return scheduler._projectOptionFlags[index]; }
	static uint quality(const ScriptScheduler &scheduler) { return scheduler._renderQualityLevel; }
	static void setMusic(ScriptScheduler &scheduler, float level) {
		Preference volume;
		volume.type = Preference::kFloat;
		volume.components[0] = level;
		scheduler._preferences.entries[Preferences::hash("Volume Music", 12)] = volume;
	}

	static void addProjectPreferences(ScriptScheduler &scheduler) {
		Preference idle;
		idle.type = Preference::kFloat;
		idle.components[0] = 0.5f;
		scheduler._preferences.entries[Preferences::hash("Style Idle Transition Time", 26)] = idle;
		Preference quality;
		quality.type = Preference::kInt;
		quality.integer = -1;
		scheduler._preferences.entries[Preferences::hash("Render Quality", 14)] = quality;
		Preference project;
		project.type = Preference::kString;
		project.string = "test";
		scheduler._preferences.entries[Preferences::hash("Project Registry Key", 20)] = project;
	}
};

struct PropertyHandleTestAccess {
	static uint inputMapperCount(const ScriptScheduler &scheduler) { return scheduler._mappers.size(); }
	static ByteBuffer inlineOnlyPropertyBytes() {
		ByteBuffer bytes = DialogCallbackTestAccess::rootPropInline();
		WRITE_LE_UINT32(bytes.data(), 4);
		TelltaleFixtures::word(bytes, 0x7575d6c0);
		TelltaleFixtures::word(bytes, 0x9004c558);
		TelltaleFixtures::word(bytes, 1);
		const uint64 key = Preferences::hash("Fixture Property", 16);
		TelltaleFixtures::word(bytes, uint32(key));
		TelltaleFixtures::word(bytes, uint32(key >> 32));
		bytes.push_back('1');
		return bytes;
	}
	static bool malformedInlineRejected() {
		SceneAgent agent;
		agent.name = "malformed_inline";
		agent.inlineBytes.push_back(0);
		PropertySet properties;
		Diagnostic error;
		return !SceneInlineReader::overrides(agent, properties, error) && !error.code.empty();
	}
	static bool addInlineOnlyAgent(ScriptScheduler &scheduler, const char *sceneName, const char *agentName,
	                               bool malformed = false) {
		for (auto &scene : scheduler._scenes) {
			if (!scene.active || !scene.name.equalsIgnoreCase(sceneName))
				continue;
			SceneAgent agent;
			agent.name = agentName;
			if (malformed)
				agent.inlineBytes.push_back(0);
			else
				agent.inlineBytes = inlineOnlyPropertyBytes();
			scene.definition.agents.push_back(Common::move(agent));
			return true;
		}
		return false;
	}

	static void rememberConversation(ScriptScheduler &scheduler) {
		auto &history = scheduler._dialogHistory["port.dlg"];
		history.exchanges[21] = 55;
		history.previous["look"] = 8;
	}

	static bool remembered(const ScriptScheduler &scheduler) {
		auto found = scheduler._dialogHistory.find("PORT.dlg");
		return found != scheduler._dialogHistory.end() && found->_value.exchanges.contains(21) &&
		       found->_value.exchanges[21] == 55 && found->_value.previous.contains("Look") &&
		       found->_value.previous["Look"] == 8 && !scheduler._dialogHistory.contains("other.dlg");
	}

	static bool hideProp(ScriptScheduler &scheduler, bool cancel, Diagnostic &error) {
		uint scene, agent;
		if (!scheduler.activeAgent("ui_cursor", 9, scene, agent))
			return false;
		scheduler._scenes[scene].world = true;
		auto &object = *scheduler.agentObject(scene, agent);
		if (!scheduler.resolveProperties(object, error))
			return false;
		ScriptScheduler::DialogPlayback dialog;
		dialog.cancelled = cancel;
		auto &timeline = dialog.timeline;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(timeline.clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(timeline.clip.resources());
		targets.emplace_back();
		targets[0].name = "ui_cursor";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &channel = resources[0].channels[0];
		channel.property = ScriptScheduler::kActionVisible;
		channel.keys.emplace_back();
		channel.keys[0].value.type = MenuValue::kBool;
		channel.keys[0].value.boolean = false;
		timeline.bindings.push_back({0, &object});
		scheduler.sampleTimeline(timeline, 0);
		return object.hidden && scheduler.finishExchange(dialog, 1000, error);
	}

	static bool propHidden(ScriptScheduler &scheduler, Diagnostic &error) {
		uint scene, agent;
		if (!scheduler.activeAgent("ui_cursor", 9, scene, agent))
			return false;
		auto &prop = scheduler._scenes[scene].definition.agents[agent];
		prop.propertyResources.push_back("authored.prop");
		auto &object = *scheduler.agentObject(scene, agent);
		return scheduler.resolveProperties(object, error) && object.hidden;
	}

	static bool finishWorldAction(ScriptScheduler &scheduler, Diagnostic &error, bool cancelled,
	                              const char *target = "ui_main.scene", bool invalid = false) {
		if (scheduler._scenes.size() > 1)
			scheduler._scenes[1].world = true;
		ScriptScheduler::DialogPlayback dialog;
		dialog.cancelled = cancelled;
		DialogProperty change;
		change.agent = target;
		change.key = Preferences::hash("bool", 4);
		change.value.type = PropertyValue::kBool;
		change.value.integer = 1;
		dialog.plan.actions.push_back(change);
		if (invalid) {
			change.key = Preferences::hash("bad", 3);
			dialog.plan.actions.push_back(change);
		}
		return scheduler.finishExchange(dialog, 1000, error);
	}

	static void addStepTrigger(ScriptScheduler &scheduler) {
		scheduler._scenes.emplace_back();
		auto &world = scheduler._scenes.back();
		world.name = "pier";
		world.active = true;
		auto &agents = world.definition.agents;
		agents.resize(3);
		agents[0].name = "sailor";
		agents[1].name = "sand";
		agents[2].name = "other";
		agents[1].propertyResources.push_back("surface_trigger.prop");
		scheduler._propertyFiles.emplace_back();
		auto &file = scheduler._propertyFiles.back();
		file.name = "surface_trigger.prop";
		file.values.sources.push_back("module_trigger.prop");
		auto *zone = scheduler.agentObject(0, 1);
		zone->loaded = true;
		auto set = [&](const char *name, PropertyValue::Type type, const char *text) {
			auto &entry = zone->properties.entries[Preferences::hash(name, strlen(name))];
			entry.type = type;
			entry.string = text;
		};
		set("Extents Min", PropertyValue::kVector3, "");
		set("Extents Max", PropertyValue::kVector3, "");
		set("Trigger Target Name", PropertyValue::kString, "");
		set("Trigger Entered Callback", PropertyValue::kString, "OnSurface");
		set("Trigger - Footstep Properties - sailor", PropertyValue::kPropertySetHandle, "sand.prop");
	}

	static bool prepareLookAt(ScriptScheduler &scheduler, const char *source, Diagnostic &error, bool authoredMarker = false,
	                          const ByteBuffer *markerInline = nullptr) {
		uint scene = scheduler._scenes.size(), actor = 0;
		for (uint i = 0; i < scheduler._scenes.size(); ++i) {
			for (uint j = 0; j < scheduler._scenes[i].definition.agents.size(); ++j) {
				if (scheduler._scenes[i].definition.agents[j].name == "actor") {
					scene = i;
					actor = j;
					scheduler._scenes[i].active = true;
					break;
				}
			}
		}
		if (scene == scheduler._scenes.size())
			return false;
		scheduler._scenes[scene].world = true;
		auto &object = *scheduler.agentObject(scene, actor);
		if (!scheduler.resolveProperties(object, error))
			return false;
		auto &file = object.properties.entries[Preferences::hash("Eye Look-At Properties", 22)];
		file.type = PropertyValue::kPropertySetHandle;
		file.string = source;
		auto &pos = object.properties.entries[Preferences::hash("Eye Look-At Position", 20)];
		pos.type = PropertyValue::kVector3;
		pos.components[1] = 2;
		pos.components[2] = 3;
		if (authoredMarker) {
			SceneAgent marker;
			marker.name = "obj_lookAtactor";
			if (markerInline)
				marker.inlineBytes = *markerInline;
			scheduler._scenes[scene].definition.agents.push_back(marker);
		}
		return scheduler.prepareWorld(scene, error);
	}

	static void addPathCamera(ScriptScheduler &scheduler, const char *path) {
		addStepTrigger(scheduler);
		auto &world = scheduler._scenes[0];
		world.definition.agents[2].propertyResources.push_back("camera.prop");
		scheduler._propertyFiles.emplace_back();
		auto &file = scheduler._propertyFiles.back();
		file.name = "camera.prop";
		file.values.sources.push_back("module_camera.prop");
		auto *camera = scheduler.agentObject(0, 2);
		camera->loaded = true;
		auto &mode = camera->properties.entries[Preferences::hash("NavCam - Mode", 13)];
		mode.type = PropertyValue::kNavMode;
		mode.integer = 4;
		auto &target = camera->properties.entries[Preferences::hash("NavCam - Target Agent", 21)];
		target.type = PropertyValue::kString;
		target.string = "sailor";
		auto &animation = camera->properties.entries[Preferences::hash("NavCam - Animation", 18)];
		animation.type = PropertyValue::kAnimOrChore;
		animation.secondary = path;
	}

	static bool prepareTriggers(ScriptScheduler &scheduler, Diagnostic &error) {
		return scheduler.prepareWorld(0, error);
	}

	static void addSurface(ScriptScheduler &scheduler) {
		auto *actor = scheduler.agentObject(0, 0);
		actor->loaded = true;
		const uint64 key = Preferences::hash("Steps", 5);
		auto &steps = actor->properties.entries[key];
		steps.type = PropertyValue::kSoundArray;
		steps.strings.push_back("deck.aud");
		auto &source = actor->properties.entries[Preferences::hash("Surface", 7)];
		source.type = PropertyValue::kPropertySetHandle;
		source.string = "surface.prop";
		actor->propertyDefaults = actor->properties;
		scheduler._propertyFiles.emplace_back();
		auto &file = scheduler._propertyFiles.back();
		file.name = "surface.prop";
		auto &sounds = file.values.entries[key];
		sounds.type = PropertyValue::kSoundArray;
		sounds.strings.push_back("sand1.aud");
		sounds.strings.push_back("sand2.aud");
	}

	static bool dispatchTrigger(ScriptScheduler &scheduler, Diagnostic &error, bool multiple = false) {
		ScriptScheduler::WorldEvent event;
		event.kind = ScriptScheduler::WorldEvent::kTrigger;
		event.scene = 0;
		if (multiple)
			event.target = 0;
		event.trigger = 1;
		return scheduler.callWorld("Entered", event, 500, error);
	}

	static bool preferencesExcluded(const ScriptScheduler &scheduler) {
		return scheduler._preferences.excludeFromSaveGames;
	}

	static void deactivateFirstScene(ScriptScheduler &scheduler) { scheduler._scenes[0].active = false; }

	static bool hasUnpublishedProperties(const ScriptScheduler &scheduler) {
		return scheduler._agentObjects.size() == 1 && !scheduler._agentObjects.back().loaded &&
			scheduler._agentObjects.back().properties.entries.empty();
	}

	static int associationCount(ScriptScheduler &scheduler, bool chore = false) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		lua_pushlightuserdata(state, chore ? &ScriptScheduler::choreHandleMapKey : &ScriptScheduler::propertyHandleMapKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		int count = 0;
		lua_pushnil(state);
		while (lua_next(state, -2)) {
			++count;
			lua_pop(state, 1);
		}
		lua_pop(state, 1);
		return count;
	}
	static int meshCount(ScriptScheduler &scheduler) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		const int top = lua_gettop(state);
		lua_pushlightuserdata(state, &ScriptScheduler::meshHandleMapKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		int count = 0;
		lua_pushnil(state);
		while (lua_next(state, -2)) { ++count; lua_pop(state, 1); }
		lua_settop(state, top);
		return count;
	}
	static bool meshName(ScriptScheduler &scheduler, const char *name, const char *expected) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		const int top = lua_gettop(state);
		lua_pushlightuserdata(state, &ScriptScheduler::meshHandleMapKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		lua_pushstring(state, name);
		lua_rawget(state, -2);
		lua_pushliteral(state, "__ScriptObject");
		lua_rawget(state, -2);
		const char *actual = static_cast<const char *>(lua_touserdata(state, -1));
		const bool match = actual && !strcmp(actual, expected);
		lua_settop(state, top);
		return match;
	}
	static void setMeshName(ScriptScheduler &scheduler, const char *name) {
		for (auto &object : scheduler._agentObjects) {
			if (object.agent == 0 && object.loaded) {
				auto it = object.properties.entries.find(Preferences::hash("D3D Mesh", 8));
				if (it != object.properties.entries.end()) it->_value.string = name;
				return;
			}
		}
	}

	static bool choreRecordMatches(ScriptScheduler &scheduler, int index, const char *name) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		const int top = lua_gettop(state);
		lua_pushlightuserdata(state, &ScriptScheduler::choreHandleMapKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		lua_getglobal(state, index ? "handles" : "fake");
		if (index) {
			lua_rawgeti(state, -1, index);
			lua_remove(state, -2);
		}
		lua_rawget(state, -2);
		bool matches = lua_isnil(state, -1) && !name;
		if (name && lua_istable(state, -1)) {
			lua_rawgeti(state, -1, 1);
			lua_rawgeti(state, -2, 2);
			const size_t length = lua_strlen(state, -1);
			const char *bytes = lua_tostring(state, -1);
			matches = lua_isstring(state, -2) && !strcmp(lua_tostring(state, -2), name) &&
				bytes && length == 25 + strlen(name) && !memcmp(bytes, "ERTM", 4) &&
				!memcmp(bytes + 24, name, strlen(name)) && bytes[length - 1] == index - 1;
		}
		lua_settop(state, top);
		return matches;
	}

	static size_t limitHeadroom(ScriptScheduler &scheduler, size_t bytes) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		lua_setgcthreshold(state, -1);
		size_t previous = G(state)->memoryLimit;
		G(state)->memoryLimit = G(state)->nblocks + bytes;
		return previous;
	}

	static size_t limitForGrowth(ScriptScheduler &scheduler, bool allowCopy) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		lua_setgcthreshold(state, -1);
		size_t previous = G(state)->memoryLimit;
		G(state)->memoryLimit = G(state)->nblocks + sizeof(Table) + sizeof(Udata) + 2 * sizeof(Node);
		if (allowCopy)
			G(state)->memoryLimit += sizeof(Table) + 2 * sizeof(Node);
		return previous;
	}

	static const PropertyValue *lookup(ScriptScheduler &scheduler, int index) {
		using namespace Lua50;
		auto *state = scheduler._tasks.back().thread;
		lua_getglobal(state, index ? "handles" : "fake");
		if (index)
			lua_rawgeti(state, -1, index);
		const PropertyValue *value = ScriptScheduler::propertyHandle(state, -1);
		lua_pop(state, index ? 2 : 1);
		return value;
	}
};
struct ScriptSchedulerTestAccess {
	static void duplicateSelectableScenes(ScriptScheduler &scheduler) {
		for (bool enabled : {true, false}) {
			scheduler._scenes.emplace_back();
			auto &scene = scheduler._scenes.back();
			scene.name = enabled ? "world" : "overlay";
			scene.active = true;
			scene.definition.agents.emplace_back();
			scene.definition.agents.back().name = "shared_agent";
			auto *object = scheduler.agentObject(scheduler._scenes.size() - 1, 0);
			object->loaded = true;
			object->selectable = enabled ? 1 : 0;
			auto &property = object->properties.entries[Preferences::hash("Game Selectable", 15)];
			property.type = PropertyValue::kBool;
			property.integer = enabled;
		}
	}
	static Cinematic cameraPath(bool moving, bool wrongFov = false, bool missingFov = false, bool outOfRangeFov = false) {
		Cinematic clip;
		clip._targets.emplace_back();
		clip._targets.back().name = "camera";
		clip._targets.back().resources.push_back(0);
		clip._resources.emplace_back();
		auto add = [&](uint64 property, MenuValue::Type type, float first, float last) {
			clip._resources[0].channels.emplace_back();
			auto &channel = clip._resources[0].channels.back();
			channel.property = property;
			for (float value : {first, last}) {
				channel.keys.emplace_back();
				channel.keys.back().value.type = type;
				channel.keys.back().value.components[0] = value;
			}
		};
		add(0xa1fb3b4404d8c439ULL, MenuValue::kVector, 0, moving ? 1 : 0);
		add(0x53f29be330d2d613ULL, MenuValue::kQuaternion, 0, 0);
		clip._resources[0].channels.back().keys[0].value.components[3] = 1;
		clip._resources[0].channels.back().keys[1].value.components[3] = 1;
		if (!missingFov)
			add(Preferences::hash("Field of View", 13), wrongFov ? MenuValue::kColor : MenuValue::kFloat, outOfRangeFov ? 170 : 54, outOfRangeFov ? 170 : 54);
		return clip;
	}
	static bool idleAudioIsCachedSilence(ScriptScheduler &scheduler, const Common::String &file, Diagnostic &error) {
		const auto *first = scheduler.idleAudio(file, error);
		const auto *second = scheduler.idleAudio(file, error);
		return first && first == second && first->duration == 0 && error.code.empty();
	}
	static void addHeldController(ScriptScheduler &scheduler, uint scene, uint agent, const Common::String &animation,
	                              float time, bool stopped = false, bool paused = false, int32 priority = 100) {
		scheduler._agentObjects.emplace_back();
		auto &object = scheduler._agentObjects.back();
		object.scene = scene;
		object.agent = agent;
		ScriptScheduler::Timeline timeline;
		auto &clip = timeline.clip;
		clip._duration = .4f;
		clip._targets.resize(1);
		clip._targets[0].name = "default";
		clip._targets[0].resources.push_back(0);
		clip._targets[0].resources.push_back(1);
		clip._resources.resize(2);
		auto &resource = clip._resources[0];
		resource.type = CinematicResource::kAnimation;
		resource.reference = animation;
		resource.duration = 1.5667f;
		resource.intervals.emplace_back();
		resource.intervals.back().start = -.000001f;
		resource.intervals.back().end = clip._duration;
		resource.channels.emplace_back();
		resource.channels.back().property = CinematicChannel::kTime;
		resource.channels.back().keys.emplace_back();
		clip._resources[1].type = CinematicResource::kSound;
		clip._resources[1].reference = "sample.wav";
		timeline.bindings.push_back({0, &object});
		scheduler._controllers.emplace_back();
		auto &controller = scheduler._controllers.back();
		controller.timeline = Common::move(timeline);
		controller.targetScene = scene;
		controller.targetAgent = agent;
		controller.length = .4f;
		controller.time = time;
		controller.priority = priority;
		controller.stopped = stopped;
		controller.paused = paused;
	}
	static void addTerminalController(ScriptScheduler &scheduler, uint scene, uint agent, float time,
	                                  bool terminal = true, bool stopped = false) {
		ScriptScheduler::AgentObject *object = nullptr;
		for (auto &existing : scheduler._agentObjects)
			if (existing.scene == scene && existing.agent == agent) {
				object = &existing;
				break;
			}
		if (!object) {
			scheduler._agentObjects.emplace_back();
			object = &scheduler._agentObjects.back();
			object->scene = scene;
			object->agent = agent;
		}
		if (scheduler._scenes.size() <= scene)
			scheduler._scenes.resize(scene + 1);
		auto &slots = scheduler._scenes[scene].agentSlots;
		if (slots.size() <= agent)
			slots.resize(agent + 1);
		slots[agent].object = object;
		++object->poseEpoch;
		ScriptScheduler::Timeline timeline;
		auto &clip = timeline.clip;
		clip._duration = 1;
		clip._targets.resize(1);
		clip._targets[0].name = "Guybrush";
		clip._targets[0].resources.push_back(0);
		clip._resources.resize(1);
		auto &resource = clip._resources[0];
		resource.type = CinematicResource::kAnimation;
		resource.reference = "getup.anm";
		resource.duration = .5f;
		resource.intervals.emplace_back();
		resource.intervals.back().start = .5f;
		resource.intervals.back().end = terminal ? 1 : .9f;
		resource.channels.emplace_back();
		resource.channels.back().property = CinematicChannel::kTime;
		resource.channels.back().keys.emplace_back();
		timeline.bindings.push_back({0, object, object->poseEpoch});
		scheduler._controllers.emplace_back();
		auto &controller = scheduler._controllers.back();
		controller.timeline = Common::move(timeline);
		controller.targetScene = scene;
		controller.targetAgent = agent;
		controller.length = 1;
		controller.time = time;
		controller.stopped = stopped;
	}
	static void setLastControllerTime(ScriptScheduler &scheduler, float time) {
		scheduler._controllers.back().time = time;
	}
	static void setLastAgentPoseEpoch(ScriptScheduler &scheduler, uint32 epoch) {
		scheduler._agentObjects.back().poseEpoch = epoch;
	}
	static void addRetainedTerminalPose(ScriptScheduler &scheduler, uint scene, uint agent) {
		addTerminalController(scheduler, scene, agent, 1);
		auto &controller = scheduler._controllers.back();
		const auto &binding = controller.timeline.bindings.front();
		ScriptScheduler::TerminalPose pose;
		pose.scene = scene;
		pose.agent = agent;
		pose.poseEpoch = binding.object->poseEpoch;
		pose.clip = controller.timeline.clip.terminalPoseSnapshot(binding.target);
		pose.target = 0;
		scheduler._terminalPoses[(uint64(scene) << 32) | agent] = Common::move(pose);
		controller.stopped = true;
		controller.timeline = ScriptScheduler::Timeline();
	}
	static Common::Array<ScriptScheduler::Motion> motions(const ScriptScheduler &scheduler, uint scene) {
		Common::Array<ScriptScheduler::Motion> result;
		scheduler.motions(scene, result);
		return result;
	}
	static bool cameraPoseAndFov(ScriptScheduler &scheduler, const Common::String &name, AgentPose &pose, float &fov) {
		uint scene = 0xffffffff, agent = 0xffffffff;
		for (uint i = 0; i < scheduler._scenes.size() && scene == 0xffffffff; ++i)
			for (uint j = 0; j < scheduler._scenes[i].definition.agents.size(); ++j)
				if (scheduler._scenes[i].definition.agents[j].name.equalsIgnoreCase(name)) {
					scene = i;
					agent = j;
					break;
				}
		if (scene == 0xffffffff)
			return false;
		auto *object = scheduler.agentObject(scene, agent);
		Diagnostic error;
		if (!scheduler.loadProperties(*object))
			return false;
		const auto *props = scheduler.agentProperties(scene, agent);
		if (!props)
			return false;
		const auto found = props->entries.find(Preferences::hash("Field of View", 13));
		if (found == props->entries.end() || found->_value.type != PropertyValue::kFloat)
			return false;
		fov = found->_value.components[0];
		return scheduler.worldPose(scene, agent, pose, error);
	}
	static bool mirroredTarget(const CinematicTarget &target, const CinematicTarget &bound,
	                           const Common::Array<CinematicResource> &resources) {
		return ScriptScheduler::mirroredTimelineTarget(target, bound, resources);
	}
	static void setDialogHistory(ScriptScheduler &scheduler, const Common::String &filename,
	                             const Common::String &item, uint32 exchange) {
		scheduler._dialogHistory[filename].previous[item] = exchange;
	}
	static uint32 previousDialogExchange(const ScriptScheduler &scheduler, const Common::String &filename,
	                                    const Common::String &item) {
		return scheduler.previousDialogExchange(filename, item);
	}
	static bool setSelectableProperty(ScriptScheduler &scheduler, bool enabled) {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		auto *actor = scheduler.agentObject(scene, index);
		Diagnostic error;
		if (!scheduler.resolveProperties(*actor, error))
			return false;
		auto &property = actor->properties.entries[Preferences::hash("Game Selectable", 15)];
		property.type = PropertyValue::kBool;
		property.integer = enabled;
		return true;
	}
	static bool setAnimOrChore(ScriptScheduler &scheduler, const char *key, const char *animation,
	                          const char *chore) {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		auto *actor = scheduler.agentObject(scene, index);
		Diagnostic error;
		if (!scheduler.resolveProperties(*actor, error))
			return false;
		auto &property = actor->properties.entries[Preferences::hash(key, strlen(key))];
		property.type = PropertyValue::kAnimOrChore;
		property.string = animation;
		property.secondary = chore;
		return true;
	}
	static bool animOrChoreMatches(const ScriptScheduler &scheduler, const char *key,
	                              const char *animation, const char *chore) {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		const auto *actor = scheduler.existingAgent(scene, index);
		if (!actor)
			return false;
		const auto found = actor->properties.entries.find(Preferences::hash(key, strlen(key)));
		return found != actor->properties.entries.end() && found->_value.type == PropertyValue::kAnimOrChore &&
		       found->_value.string == animation && found->_value.secondary == chore;
	}
	static bool setSound(ScriptScheduler &scheduler, const char *name, const char *key = "effect") {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		MenuValue value;
		value.type = MenuValue::kString;
		value.string = name;
		scheduler.queueTimelineProperty(*scheduler.agentObject(scene, index), Preferences::hash(key, strlen(key)), value);
		return true;
	}
	static bool setFlag(ScriptScheduler &scheduler, bool value) {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		ScriptScheduler::Timeline timeline;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(timeline.clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(timeline.clip.resources());
		targets.emplace_back();
		targets[0].name = "logic_hints";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &channel = resources[0].channels[0];
		channel.property = Preferences::hash("bool", 4);
		channel.keys.emplace_back();
		auto &flag = channel.keys[0].value;
		flag.type = MenuValue::kBool;
		flag.boolean = value;
		timeline.bindings.push_back({0, scheduler.agentObject(scene, index)});
		scheduler.sampleTimeline(timeline, 0);
		return true;
	}
	static bool sampleFaceIdle(ScriptScheduler &scheduler) {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		const uint64 face = 0x066fa99e785587beULL;
		ScriptScheduler::Timeline timeline;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(timeline.clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(timeline.clip.resources());
		targets.emplace_back();
		targets[0].name = "logic_hints";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &channel = resources[0].channels[0];
		channel.property = face;
		for (const char *value : {"blink.anm", "squint.chore", ""}) {
			channel.keys.emplace_back();
			auto &key = channel.keys.back();
			key.time = channel.keys.size() - 1;
			key.value.type = MenuValue::kString;
			key.value.string = value;
		}
		auto *object = scheduler.agentObject(scene, index);
		timeline.bindings.push_back({0, object});
		object->idleClock.restart(3);
		scheduler._scenes[scene].elapsed = 8;
		scheduler.sampleTimeline(timeline, .5f);
		const auto &current = object->properties.entries[face];
		if (current.type != PropertyValue::kAnimOrChore || current.string != "blink.anm" || !current.secondary.empty())
			return false;
		scheduler._scenes[scene].elapsed = 9;
		scheduler.sampleTimeline(timeline, 1.5f);
		if (current.secondary != "squint.chore" || !current.string.empty() ||
		    scheduler.idleClock(scene, index, face).elapsed(9, 1) != .5f)
			return false;
		scheduler._scenes[scene].elapsed = 10;
		scheduler.sampleTimeline(timeline, 2.5f);
		return current.string.empty() && current.secondary.empty() && object->idleClock.elapsed(10, 1) == 7;
	}
	static bool sampleCommands(ScriptScheduler &scheduler, bool sound = false) {
		uint scene, index;
		if (!scheduler.activeAgent("logic_hints", 11, scene, index))
			return false;
		ScriptScheduler::Timeline timeline;
		auto &targets = const_cast<Common::Array<CinematicTarget> &>(timeline.clip.targets());
		auto &resources = const_cast<Common::Array<CinematicResource> &>(timeline.clip.resources());
		targets.emplace_back();
		targets[0].name = "logic_hints";
		targets[0].resources.push_back(0);
		resources.emplace_back();
		resources[0].channels.emplace_back();
		auto &channel = resources[0].channels[0];
		channel.property = sound ? Preferences::hash("Sound - Play", 12) : Preferences::hash("Script - Command", 16);
		for (const char *command : {"first()", "", "next()", ""}) {
			channel.keys.emplace_back();
			auto &key = channel.keys.back();
			key.time = (channel.keys.size() - 1) * .1f;
			key.value.type = MenuValue::kString;
			key.value.string = sound && *command ? "tap.wav" : command;
		}
		timeline.bindings.push_back({0, scheduler.agentObject(scene, index)});
		scheduler.sampleTimeline(timeline, 0);
		scheduler.sampleTimeline(timeline, .4f);
		scheduler.sampleTimeline(timeline, .4f);
		return true;
	}
	static void addActiveSceneAliases(ScriptScheduler &scheduler, uint count) {
		for (uint i = 0; i < count; ++i) {
			ScriptScheduler::SceneRegistration scene = scheduler._scenes[0];
			scene.name = Common::String::format("alias%u", i);
			scheduler._scenes.push_back(scene);
		}
	}
	static void deactivateScene(ScriptScheduler &scheduler, const Common::String &name) {
		for (auto &scene : scheduler._scenes) {
			if (scene.name == name) {
				scene.active = false;
				return;
			}
		}
	}
};
struct ControllerTestAccess {
	static uint count(const ScriptScheduler &scheduler) { return scheduler._controllers.size(); }
	static void setByteLimit(ScriptScheduler &scheduler, size_t limit) { scheduler._controllerByteLimit = limit; }
	static size_t retainedBytes(const ScriptScheduler &scheduler) { return scheduler._controllerRetainedBytes; }
	static bool allFourMatch(const ScriptScheduler &scheduler) {
		if (scheduler._controllers.size() != 4)
			return false;
		uint i = 0;
		for (const auto &controller : scheduler._controllers) {
			if (controller.chore.filename != "fixture.chore" || controller.chore.bytes.size() != 553 ||
					controller.targetScene != 0 || controller.targetAgent != 0 || controller.priority != 100 ||
					controller.length != 1.25f || controller.time != (i + 1) * 0.25f || !controller.handle)
				return false;
			++i;
		}
		return true;
	}
};
bool installSchedulerLimit(ScriptScheduler &scheduler);
size_t constrainScheduler(ScriptScheduler &scheduler, size_t limit);
}

class TelltaleScriptSchedulerTestSuite : public CxxTest::TestSuite {
	Telltale::ScriptScheduler scheduler;
	class Store : public Telltale::ResourceStore {
	public:
		using ResourceStore::mount;
	} store;
	Telltale::ByteBuffer mountedData;
	Telltale::ByteBuffer mountedPlayableChore;
	static void appendAgent(Telltale::ByteBuffer &b, const char *agent, const char *prop, const Telltale::ByteBuffer *inlineBytes, const char *secondProp = nullptr) {
		using namespace TelltaleFixtures;
		word(b, strlen(agent));
		b.push_back(ByteBuffer((const byte *)agent, strlen(agent)));
		word(b, 1); word(b, 1); word(b, (prop ? 1 : 0) + (secondProp ? 1 : 0));
		for (const char *name : {prop, secondProp}) {
			if (!name) continue;
			word(b, strlen(name));
			b.push_back(ByteBuffer((const byte *)name, strlen(name)));
		}
		word(b, 4 + (inlineBytes ? inlineBytes->size() : 0));
		if (inlineBytes) b.push_back(*inlineBytes);
	}
	static Telltale::ByteBuffer sceneHeader(const char *filename, byte visibility = '1', const char *parent = nullptr) {
		using namespace TelltaleFixtures;
		ByteBuffer b((const byte *)"ERTM", 4);
		word(b, 6);
		for (int i = 0; i < 72; ++i) b.push_back(i + 1);
		b.push_back(visibility);
		word(b, strlen(filename));
		b.push_back(ByteBuffer((const byte *)filename, strlen(filename)));
		word(b, parent ? 1 : 0);
		if (parent) {
			word(b, strlen(parent));
			b.push_back(ByteBuffer((const byte *)parent, strlen(parent)));
		}
		for (int i = 0; i < 17; ++i) b.push_back(0x80 + i);
		return b;
	}
	static Telltale::ByteBuffer authoredScene(const char *filename, const char *agent, const char *prop = nullptr, bool uiAgents = false, const Telltale::ByteBuffer *inlineBytes = nullptr, const char *parent = nullptr, const char *secondProp = nullptr) {
		using namespace TelltaleFixtures;
		ByteBuffer b = sceneHeader(filename, '1', parent);
		const uint body = b.size();
		word(b, 0);
		word(b, uiAgents ? 5 : 1);
		if (uiAgents) {
			for (const char *name : {"button", "label", "cursor", "frame"}) {
				word(b, strlen(name));
				b.push_back(ByteBuffer((const byte *)name, strlen(name)));
				word(b, 1); word(b, 1); word(b, 0); word(b, 4);
			}
		}
		appendAgent(b, agent, prop, inlineBytes, secondProp);
		WRITE_LE_UINT32(b.data() + body, b.size() - body);
		return b;
	}
	static Telltale::ByteBuffer hideInline(const char *parent = nullptr) {
		using namespace TelltaleFixtures;
		ByteBuffer b;
		word(b, parent ? 4 : 3);
		if (parent) {
			symbol(b, "String"); word(b, 1);
			word(b, 0x1e37a541); word(b, 0x42bf5bf7);
			word(b, strlen(parent)); b.push_back(ByteBuffer((const byte *)parent, strlen(parent)));
		}
		symbol(b, "Symbol"); word(b, 1);
		word(b, 0x5fe50803); word(b, 0x99022105);
		const uint64 parentHash = parent ? Telltale::Preferences::hash(parent, strlen(parent)) : 0;
		word(b, parentHash); word(b, parentHash >> 32);
		symbol(b, "Vector3"); word(b, 1);
		word(b, 0x04d8c439); word(b, 0xa1fb3b44);
		for (uint i = 0; i < 3; ++i) word(b, 0);
		symbol(b, "Quaternion"); word(b, 1);
		word(b, 0x30d2d613); word(b, 0x53f29be3);
		for (uint i = 0; i < 3; ++i) word(b, 0);
		word(b, 0x3f800000);
		return b;
	}
	static Telltale::ByteBuffer hideScene(bool malformedLast = false, const char *otherParent = nullptr) {
		using namespace TelltaleFixtures;
		ByteBuffer b = sceneHeader("logic.scene");
		const uint body = b.size();
		word(b, 0); word(b, 4);
		ByteBuffer root = hideInline(), child = hideInline("parent"), other = hideInline(otherParent);
		ByteBuffer grandchild = hideInline("child");
		if (malformedLast) other[0] = 255;
		appendAgent(b, "parent", nullptr, &root);
		appendAgent(b, "grandchild", nullptr, &grandchild);
		appendAgent(b, "child", nullptr, &child);
		appendAgent(b, "other", nullptr, &other);
		WRITE_LE_UINT32(b.data() + body, b.size() - body);
		return b;
	}
	static Telltale::ByteBuffer hideCycleScene() {
		using namespace TelltaleFixtures;
		ByteBuffer b = sceneHeader("logic.scene");
		const uint body = b.size();
		word(b, 0); word(b, 4);
		ByteBuffer root = hideInline(), child = hideInline("parent");
		ByteBuffer cycleA = hideInline("cycleB"), cycleB = hideInline("cycleA");
		appendAgent(b, "parent", nullptr, &root);
		appendAgent(b, "child", nullptr, &child);
		appendAgent(b, "cycleA", nullptr, &cycleA);
		appendAgent(b, "cycleB", nullptr, &cycleB);
		WRITE_LE_UINT32(b.data() + body, b.size() - body);
		return b;
	}
	void mountScenes(bool malformed = false, const char *logicAgent = "logic_hints", bool uiAgents = false,
	                 const char *sceneProp = "authored.prop", const Telltale::ByteBuffer *inlineBytes = nullptr, bool inherited = false, const Telltale::ByteBuffer *logicOverride = nullptr, bool color = false, bool range = false) {
		using namespace TelltaleFixtures;
		ByteBuffer logic = authoredScene("logic.scene", logicAgent, "authored.prop", false, inlineBytes);
		ByteBuffer ui = authoredScene("ui_main.scene", uiAgents ? "ui_main.scene" : "ui_cursor", uiAgents ? sceneProp : nullptr, uiAgents);
		if (inherited) {
			logic = authoredScene("logic.scene", logicAgent, nullptr, false, nullptr, "ui_main.scene");
			ui = authoredScene("ui_main.scene", logicAgent, "authored.prop");
		}
		if (logicOverride) logic = *logicOverride;
		if (malformed) logic[0] = 'X';
		ByteBuffer table;
		ByteBuffer props = preferenceMember("Hints - Scenes Entered");
		if (color || range) {
			WRITE_LE_UINT32(props.data() + 4, 4);
			ByteBuffer descriptor;
			if (range) {
				word(descriptor, 0xd4c83ebc); word(descriptor, 0xf0205400); word(descriptor, 0x0c60b735);
			} else {
				symbol(descriptor, "Color"); word(descriptor, 0xbda12e25);
			}
			ByteBuffer withColor(props.data(), 44);
			withColor.push_back(descriptor);
			withColor.push_back(ByteBuffer(props.data() + 44, props.size() - 44));
			props = withColor;
		}
		const uint block = (color || range) ? 68 : 56;
		WRITE_LE_UINT32(props.data() + block + 16, 2);
		symbol(props, "Hints - Dialog Repeats"); word(props, 12);
		WRITE_LE_UINT32(props.data() + block + 4, (color || range) ? 13 : 12);
		const char *types[] = {"bool", "float", "String", "DCArray<String>", "Handle<SoundData>", "Vector3"};
		for (const char *type : types) {
			symbol(props, type); word(props, 1); symbol(props, type);
			if (!strcmp(type, "bool")) props.push_back('0');
			else if (!strcmp(type, "float")) word(props, 0x3e800000);
			else if (!strcmp(type, "String")) { word(props, 1); props.push_back('Q'); }
			else if (!strcmp(type, "Vector3")) { word(props, 0); word(props, 0); word(props, 0); }
			else word(props, 0);
		}
		symbol(props, "Handle<T3Texture>"); word(props, 3);
		symbol(props, "Item - Texture"); word(props, 10);
		props.push_back(ByteBuffer((const byte *)"item.d3dtx", 10));
		for (const char *key : {"Button - Texture Select", "Button - Texture Deselect"}) {
			symbol(props, key); word(props, 0);
		}
		const char *handleTypes[] = {"Handle<Chore>", "Handle<InputMapper>", "Handle<WalkBoxes>", "Handle<DialogResource>"};
		const char *resources[] = {"fixture.chore", "fixture.imap", "fixture.wbox", "fixture.dlg"};
		for (uint i = 0; i < ARRAYSIZE(handleTypes); ++i) {
			symbol(props, handleTypes[i]); word(props, 2);
			symbol(props, handleTypes[i]); word(props, strlen(resources[i]));
			props.push_back(ByteBuffer((const byte *)resources[i], strlen(resources[i])));
			Common::String empty = Common::String("empty") + handleTypes[i];
			symbol(props, empty.c_str()); word(props, 0);
		}
		if (range) {
			word(props, 0xd4c83ebc); word(props, 0xf0205400); word(props, 1); symbol(props, "Range");
			word(props, 0x3f000000); word(props, 0x3fc00000);
		} else if (color) {
			symbol(props, "Color"); word(props, 1); symbol(props, "Text Color");
			for (uint32 bits : {0x3f800000u, 0x3f000000u, 0x3e800000u, 0x3d800000u}) word(props, bits);
		}
		WRITE_LE_UINT32(props.data() + block, props.size() - block);
		const auto input = inputFixture("fixture.imap");
		word(table, 0); word(table, 4);
		record(table, "logic.scene", 0, logic.size());
		record(table, "ui_main.scene", logic.size(), ui.size());
		record(table, "authored.prop", logic.size() + ui.size(), props.size());
		record(table, "fixture.imap", logic.size() + ui.size() + props.size(), input.size());
		mountedData.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(logic.size() + ui.size() + props.size() + input.size()),
			0u, 0u, 1u, 1u, 1u, uint32(table.size())}) word(mountedData, value);
		mountedData.push_back(table);
		mountedData.push_back(logic);
		mountedData.push_back(ui);
		mountedData.push_back(props);
		mountedData.push_back(input);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("fixture", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
	}
	static Telltale::ByteBuffer projectNumericProperty(bool camera, bool integerCamera = false) {
		using namespace TelltaleFixtures;
		ByteBuffer b((const byte *)"ERTM", 4);
		word(b, 3);
		for (const auto &descriptor : {"PropertySet", "Flags", "Symbol"}) {
			symbol(b, descriptor); word(b, !strcmp(descriptor, "PropertySet") ? 0x4a2ac9d7 :
				!strcmp(descriptor, "Flags") ? 0x1d4adba7 : 0x8472f3d3);
		}
		word(b, 1); word(b, 0); word(b, 0);
		const uint block = b.size(); word(b, 0); word(b, 1);
		symbol(b, integerCamera ? "int" : "float"); word(b, camera ? 1 : 10);
		if (camera) {
			symbol(b, "Clip Plane - Far"); word(b, integerCamera ? 350 : 0x43af0000);
		} else {
			const char *keys[] = {"Volume Master", "Volume Music", "Volume Sound", "Volume Voice", "Volume Ambient",
				"Audio Mix Master", "Audio Mix Music", "Audio Mix Sound", "Audio Mix Voice", "Audio Mix Ambient"};
			const uint32 values[] = {0x3f800000, 0x3f800000, 0x3f800000, 0x3f800000, 0x3f800000,
				0x3f800000, 0x3e19999a, 0x3f4ccccd, 0x3f800000, 0x3f000000};
			for (uint i = 0; i < ARRAYSIZE(keys); ++i) { symbol(b, keys[i]); word(b, values[i]); }
		}
		WRITE_LE_UINT32(b.data() + block, b.size() - block);
		return b;
	}
	void mountProjectNumeric(bool integerCamera = false) {
		using namespace TelltaleFixtures;
		ByteBuffer camera = projectNumericProperty(true, integerCamera);
		ByteBuffer audio = projectNumericProperty(false);
		ByteBuffer table;
		word(table, 0); word(table, 2);
		record(table, "module_camera.prop", 0, camera.size());
		record(table, "prefs_audio.prop", camera.size(), audio.size());
		mountedData.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(camera.size() + audio.size()),
			0u, 0u, 1u, 1u, 1u, uint32(table.size())}) word(mountedData, value);
		mountedData.push_back(table); mountedData.push_back(camera); mountedData.push_back(audio);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("project-numeric", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
	}
	void mountMeshScenes(const char *first = "UI_Arrow.d3dmesh", const char *second = "ui_arrow.d3dmesh") {
		using namespace TelltaleFixtures;
		ByteBuffer scene = sceneHeader("logic.scene");
		const uint body = scene.size(); word(scene, 0); word(scene, 2);
		appendAgent(scene, "up", "up.prop", nullptr);
		appendAgent(scene, "down", "down.prop", nullptr);
		WRITE_LE_UINT32(scene.data() + body, scene.size() - body);
		ByteBuffer up = meshProperty(first), down = meshProperty(second), table, payload = scene;
		word(table, 0); word(table, 3);
		record(table, "logic.scene", 0, scene.size());
		record(table, "up.prop", payload.size(), up.size()); payload.push_back(up);
		record(table, "down.prop", payload.size(), down.size()); payload.push_back(down);
		mountedData.clear();
		for (uint32 v : {7u, 0u, 2u, 1u, 0u, payload.size(), 0u, 0u, 1u, 1u, 1u, table.size()}) word(mountedData, v);
		mountedData.push_back(table); mountedData.push_back(payload);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("mesh", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
	}
	static const char *choreName(uint index) {
		static const char *const names[] = {"ui_overlay_fadeIn.chore", "ui_overlay_fadeOut.chore",
			"ui_inventory_rollReveal_on.chore", "ui_inventory_rollReveal_off.chore", "wrong.chore"};
		return names[index];
	}
	void mountChores() {
		using namespace TelltaleFixtures;
		ByteBuffer table, payload;
		word(table, 0);
		word(table, 5);
		for (uint i = 0; i < 5; ++i) {
			const char *name = choreName(i);
			ByteBuffer member((const byte *)"ERTM", 4);
			word(member, 1);
			word(member, 0x2ab65857);
			word(member, 0x72b05ee5);
			word(member, i == 4 ? 0 : 0xe7dd4b2e);
			word(member, strlen(name));
			member.push_back(ByteBuffer((const byte *)name, strlen(name)));
			member.push_back(i);
			record(table, name, payload.size(), member.size());
			payload.push_back(member);
		}
		mountedData.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, payload.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
			word(mountedData, value);
		mountedData.push_back(table);
		mountedData.push_back(payload);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("chores", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
	}
	void mountPlayableChore(uint32 lengthBits = 0x3fa00000, bool empty = false) {
		using namespace TelltaleFixtures;
		static const struct { uint64 hash; uint32 fingerprint; } descriptors[] = {
			{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
			{0x84283cb979d71641ULL, 0x1d4adba7}, {0x4f023463d89fb0ULL, 0x8472f3d3},
			{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
			{0xcd9b448f1003e791ULL, 0x87b9d52b}, {0xca874e09192e2598ULL, 0x303ea0ee},
			{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xc16762f7763d62abULL, 0xbda12e25},
			{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
			{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4}
		};
		const char *name = "fixture.chore";
		ByteBuffer member((const byte *)"ERTM", 4);
		const uint count = empty ? 4 : ARRAYSIZE(descriptors);
		word(member, count);
		for (uint i = 0; i < count; ++i) {
			const auto &descriptor = descriptors[i];
			word(member, descriptor.hash);
			word(member, descriptor.hash >> 32);
			word(member, descriptor.fingerprint);
		}
		word(member, strlen(name));
		member.push_back(ByteBuffer((const byte *)name, strlen(name)));
		member.push_back('0');
		word(member, lengthBits);
		word(member, empty ? 0 : 1);
		word(member, empty ? 0 : 1);
		word(member, 1);
		if (empty) {
			for (uint value : {0u, 0u, 8u, 0u})
				word(member, value);
			member.push_back('0');
			member.push_back('1');
			const char *scene = "logic.scene";
			word(member, strlen(scene));
			member.push_back(ByteBuffer((const byte *)scene, strlen(scene)));
			member.push_back('0');
			word(member, 0);
			word(member, 0x74762518);
			word(member, 0x87148a6c);
		} else {
			member.resize(member.size() + 343);
		}
		ByteBuffer table;
		word(table, 0);
		word(table, 1);
		record(table, name, 0, member.size());
		mountedPlayableChore.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(member.size()), 0u, 0u, 1u, 1u, 1u, uint32(table.size())})
			word(mountedPlayableChore, value);
		mountedPlayableChore.push_back(table);
		mountedPlayableChore.push_back(member);
		Telltale::Diagnostic error;
		TS_ASSERT(store.mount("playable", open(mountedPlayableChore, error), error));
	}
	static Telltale::ByteBuffer legalChore(uint32 lengthBits = 0x40e2e719) {
		// Synthetic body with the observed Legal type metadata; no asset bytes are copied.
		static const struct { uint64 hash; uint32 fingerprint; } descriptors[] = {
			{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
			{0x84283cb979d71641ULL, 0x1d4adba7}, {0x4f023463d89fb0ULL, 0x8472f3d3},
			{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
			{0x6b070125830ef084ULL, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
			{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
			{0x2e6fe36f92e0e957ULL, 0xb25d00a7}, {0xd713bf2f0eef6fe0ULL, 0x34f09fe2},
			{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
			{0xe98036e69062c8f4ULL, 0xb6ddbd8b}, {0x0d5642485492311fULL, 0xf87b5377},
			{0x849bd029b8fb3c04ULL, 0x973dc2c4}
		};
		Telltale::ByteBuffer bytes((const byte *)"ERTM", 4);
		TelltaleFixtures::word(bytes, ARRAYSIZE(descriptors));
		for (const auto &entry : descriptors) {
			byte encoded[12];
			WRITE_LE_UINT64(encoded, entry.hash);
			WRITE_LE_UINT32(encoded + 8, entry.fingerprint);
			bytes.push_back(Telltale::ByteBuffer(encoded, sizeof(encoded)));
		}
		const Common::String name = "ui_legal.chore";
		TelltaleFixtures::word(bytes, name.size());
		bytes.push_back(Telltale::ByteBuffer((const byte *)name.c_str(), name.size()));
		const uint body = bytes.size();
		bytes.resize(body + 722);
		bytes[body] = 0x30;
		WRITE_LE_UINT32(bytes.data() + body + 1, lengthBits);
		WRITE_LE_UINT32(bytes.data() + body + 5, 2);
		WRITE_LE_UINT32(bytes.data() + body + 9, 2);
		WRITE_LE_UINT32(bytes.data() + body + 13, 1);
		return bytes;
	}

	void mountLegalChore(uint32 lengthBits = 0x40e2e719, bool corruptLayout = false) {
		using namespace TelltaleFixtures;
		Telltale::ByteBuffer member = legalChore(lengthBits);
		if (corruptLayout)
			member[20] ^= 1;
		Telltale::ByteBuffer table;
		word(table, 0); word(table, 1);
		record(table, "ui_legal.chore", 0, member.size());
		mountedPlayableChore.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(member.size()), 0u, 0u, 1u, 1u, 1u, uint32(table.size())})
			word(mountedPlayableChore, value);
		mountedPlayableChore.push_back(table);
		mountedPlayableChore.push_back(member);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("legal", open(mountedPlayableChore, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
	}
	void mountImports(bool corrupt = false) {
		using namespace TelltaleFixtures;
		// Independently encrypted authored chunk calling guestBody() once.
		static const byte encrypted[] = {
			0x55, 0x68, 0xd5, 0x12, 0x9f, 0x35, 0xee, 0xd5, 0x36, 0xc5, 0x9f, 0x2b,
			0xf2, 0x0d, 0x2f, 0x06, 0x6b, 0xcf, 0x4f, 0x30, 0x0c, 0x00, 0x42, 0xca,
			0x8e, 0xe2, 0xb9, 0xe3, 0x9b, 0x0e, 0xb0, 0x8b, 0x0d, 0xa3, 0x95, 0x68,
			0xdc, 0x87, 0x86, 0xbc, 0x6f, 0x1c, 0x27, 0x97, 0x16, 0x55, 0x41, 0xcc,
			0x9e, 0x10, 0xd4, 0xe4, 0x7b, 0x01, 0x65, 0xd0, 0x0b, 0xd3, 0x5e, 0x60,
			0x99, 0x3b, 0xb8, 0x09, 0xe4, 0x6e, 0x6a, 0x89, 0x22, 0x1c, 0x01, 0xf6,
			0xe4, 0xb0, 0xc8, 0xaa, 0x30, 0x01, 0x8b, 0xfd, 0x00,
		};
		ByteBuffer table;
		word(table, 0);
		word(table, 2);
		record(table, "First.lenc", 0, sizeof(encrypted));
		record(table, "Second.lenc", sizeof(encrypted), sizeof(encrypted));
		mountedData.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(2 * sizeof(encrypted)), 0u, 0u, 1u, 1u, 1u, table.size()})
			word(mountedData, value);
		mountedData.push_back(table);
		mountedData.push_back(ByteBuffer(encrypted, sizeof(encrypted)));
		if (corrupt)
			mountedData.back() ^= 0xff;
		mountedData.push_back(ByteBuffer(encrypted, sizeof(encrypted)));
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("fixture", TelltaleFixtures::open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
	}
	using Status = Telltale::ScriptStatus;
	uint32 id = 0;
	static void stringConstant(Telltale::ByteBuffer &out, const char *name) {
		out.push_back(4);
		uint32 size = strlen(name) + 1;
		TelltaleFixtures::word(out, size);
		for (uint32 i = 0; i < size; ++i)
			out.push_back(name[i]);
	}
	static Telltale::ByteBuffer crossResourceChunk(bool define, bool child = false, const char *callee = nullptr) {
		using namespace TelltaleFixtures;
		ByteBuffer out = guestChunk();
		out.resize(18);
		prototypeHeader(out);
		if (define) {
			const byte embeddedName[] = "@other.lua";
			WRITE_LE_UINT32(out.data() + 18, sizeof(embeddedName));
			out.insert_at(22, ByteBuffer(embeddedName, sizeof(embeddedName)));
		}
		word(out, child ? 2 : 1);
		stringConstant(out, "spin");
		if (child)
			stringConstant(out, "ThreadStart");
		word(out, define ? 1 : 0);
		if (define) {
			prototypeHeader(out);
			word(out, callee ? 1 : 0);
			if (callee)
				stringConstant(out, callee);
			word(out, 0); // nested prototypes
			word(out, callee ? 3 : 2);
			if (callee) {
				word(out, 6); // GETGLOBAL r0, callee
				word(out, 30 | (1 << 15) | (1 << 6)); // CALL r0
			} else {
				word(out, 25 | (131070U << 6)); // JMP to self
			}
			word(out, 31 | (1 << 15));
			word(out, 3);
			word(out, 41); // CLOSURE r0, p0
			word(out, 9);  // SETGLOBAL r0, spin
		} else {
			word(out, child ? 4 : 3);
			if (child) {
				word(out, 6 | (1 << 6));  // GETGLOBAL r0, ThreadStart
				word(out, 6 | (1 << 24)); // GETGLOBAL r1, spin
			} else {
				word(out, 6); // GETGLOBAL r0, spin
			}
			word(out, 30 | ((child ? 2 : 1) << 15) | (1 << 6));
		}
		word(out, 31 | (1 << 15));
		return out;
	}
	static size_t event(const Common::String &log, const char *name) {
		return log.find(Common::String("|") + name + "|");
	}

	static bool before(const Common::String &log, const char *first, const char *second) {
		const size_t after = event(log, second);
		return after != Common::String::npos && event(log, first) < after;
	}

	static const char *activeTraceMismatch(const Common::String &log) {
		const char *edges[][2] = {
			{"parent-enter:0", "A-enter:2:A:17"},
			{"A-enter:2:A:17", "A-handle:1:table"},
			{"A-handle:1:table", "B-enter:2:B:23"},
			{"B-enter:2:B:23", "B-handle:1:table"},
			{"B-handle:1:table", "victim-enter:0"},
			{"victim-enter:0", "victim-handle:1:table"},
			{"victim-handle:1:table", "parent-handle:1:table"},
			{"parent-handle:1:table", "parent-yield:0"},
			{"parent-yield:0", "victim-before:1:true"},
			{"victim-before:1:true", "kill:0"},
			{"kill:0", "victim-after:1:false"},
			{"victim-after:1:false", "watch:1:true"},
			{"watch:1:true", "A-yield:0"},
			{"watch:1:true", "B-yield:0"},
			{"A-yield:0", "A-zero:0"},
			{"B-yield:0", "B-zero:0"},
			{"A-zero:0", "A-nested:0"},
			{"B-zero:0", "B-nested:0"},
			{"A-nested:0", "A-positive:0"},
			{"B-nested:0", "B-positive:0"},
			{"A-positive:0", "A-finished:0"},
			{"B-positive:0", "B-finished:0"},
			{"A-finished:0", "watch-done:0"},
			{"B-finished:0", "watch-done:0"},
			{"watch-done:0", "parent-positive:0"},
			{"parent-positive:0", "final:3:false:false:false"},
			{"final:3:false:false:false", "parent-stopped:1:false"}
		};
		if (!before(log, "victim-before:1:true", "victim-after:1:false") ||
				event(log, "victim-resumed:0") != Common::String::npos)
			return "victim cancellation";
		for (const auto &edge : edges)
			if (!before(log, edge[0], edge[1]))
				return edge[1];
		return nullptr;
	}

	static const char *traceRecorder() {
		return "trace='|' "
			"function mark(name, ...) "
			"  trace=trace..name..':'..arg.n "
			"  for i=1,arg.n do "
			"    local v=arg[i] "
			"    if type(v)=='table' then v=type(v) end "
			"    trace=trace..':'..tostring(v) "
			"  end "
			"  trace=trace..'|' "
			"end ";
	}

	Common::String replayActiveTrace(float base, float zeroResume, bool killVictim) {
		const char *source = R"lua(
			local function nested(lane)
				mark(lane..'-nested')
				_G[lane..'Start']=GetTotalTime()
				mark(lane..'-positive', Sleep(.12))
				_G[lane..'End']=GetTotalTime()
			end
			local function child(...)
				local lane=arg[1]
				mark(lane..'-enter', unpack(arg))
				mark(lane..'-yield', Yield())
				mark(lane..'-zero', Sleep(0))
				nested(lane)
				mark(lane..'-finished')
			end
			local function victim(...)
				mark('victim-enter', unpack(arg))
				Sleep(.5)
				mark('victim-resumed')
			end
			local function capture(name, ...)
				mark(name, unpack(arg))
				return arg[1]
			end
			local function parent(...)
				mark('parent-enter', unpack(arg))
				local a=capture('A-handle', ThreadStart(child, 'A', 17))
				local b=capture('B-handle', ThreadStart(child, 'B', 23))
				local v=capture('victim-handle', ThreadStart(victim))
				mark('parent-yield', Yield())
				mark('victim-before', ThreadIsRunning(v))
				if cancelVictim then mark('kill', ThreadKill(v)) end
				mark('victim-after', ThreadIsRunning(v))
				mark('watch', ThreadIsRunning(b))
				while ThreadIsRunning(b) do
					local startTime=GetTotalTime()
					mark('poll', Sleep(.03))
					pollElapsed=GetTotalTime()-startTime
				end
				mark('watch-done')
				parentStart=GetTotalTime()
				mark('parent-positive', Sleep(.8))
				parentEnd=GetTotalTime()
				mark('final', ThreadIsRunning(a), ThreadIsRunning(b), ThreadIsRunning(v))
			end
			parentHandle=capture('parent-handle', ThreadStart(parent))
		)lua";
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.dispatch(base, 5000).status == Status::Complete);
		const Common::String program = Common::String(traceRecorder()) +
			(killVictim ? "cancelVictim=true " : "cancelVictim=false ") + source;
		TS_ASSERT(scheduler.startAuthored(program, "active-probe", 5000, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(base, 5000).status == Status::Yielded);

		// Sample the zero waits in a later pass and poll in authored .03s steps.
		// The native observer sampled frame times, so replay the positive
		// waits at deadlines rounded by the scheduler's float32 clock.
		float poll = zeroResume;
		TS_ASSERT(scheduler.dispatch(poll, 5000).status == Status::Yielded);
		const float childDeadline = zeroResume + .12f;
		for (int i = 0; i < 4; ++i) {
			poll += .03f;
			TS_ASSERT(scheduler.dispatch(poll, 5000).status == Status::Yielded);
		}
		TS_ASSERT(scheduler.dispatch(MAX(poll, childDeadline), 5000).status == Status::Yielded);
		poll += .03f;
		TS_ASSERT(scheduler.dispatch(poll, 5000).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(base + .5f, 5000).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(poll + .8f, 5000).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("mark('parent-stopped', ThreadIsRunning(parentHandle))",
			"active-probe-check", 5000, id).status == Status::Complete);
		Common::String log;
		TS_ASSERT(scheduler.readString("trace", log));
		return log;
	}

public:
	void test_mirrored_nested_timeline_target_requires_exact_chore_schedule() {
		using namespace Telltale;
		CinematicTarget alias, actor;
		alias.name = "Guybrush_shadow";
		actor.name = "Guybrush";
		Common::Array<CinematicResource> resources;
		CinematicResource nested;
		nested.type = CinematicResource::kChore;
		nested.name = "landing.chore";
		nested.reference = "landing.chore";
		nested.priority = 30;
		nested.duration = 3.5667f;
		CinematicInterval interval;
		interval.start = 0;
		interval.end = 3.5667f;
		interval.offset = 1;
		nested.intervals.push_back(interval);
		resources.push_back(nested);
		CinematicResource inlineResource;
		inlineResource.type = CinematicResource::kInline;
		resources.push_back(inlineResource);
		CinematicResource sound;
		sound.type = CinematicResource::kSound;
		resources.push_back(sound); // Ancillary cue is collected independently of the actor binding.
		resources.push_back(nested); // Same bytes, but an independent resource record.
		CinematicResource unrelated;
		unrelated.type = CinematicResource::kAnimation;
		resources.push_back(unrelated);
		CinematicResource language;
		language.type = CinematicResource::kLanguage;
		resources.push_back(language);
		actor.resources.push_back(0);
		alias.resources.push_back(0);
		alias.resources.push_back(1);
		alias.resources.push_back(2);
		TS_ASSERT(ScriptSchedulerTestAccess::mirroredTarget(alias, actor, resources));

		alias.resources.clear();
		alias.resources.push_back(2);
		TS_ASSERT(!ScriptSchedulerTestAccess::mirroredTarget(alias, actor, resources));
		alias.resources.clear();
		alias.resources.push_back(3);
		TS_ASSERT(!ScriptSchedulerTestAccess::mirroredTarget(alias, actor, resources));
		alias.resources.clear();
		alias.resources.push_back(4);
		TS_ASSERT(!ScriptSchedulerTestAccess::mirroredTarget(alias, actor, resources));
		alias.resources.clear();
		alias.resources.push_back(5);
		TS_ASSERT(!ScriptSchedulerTestAccess::mirroredTarget(alias, actor, resources));
		alias.resources.clear();
		alias.resources.push_back(0);
		alias.offset.x = 0.25f;
		TS_ASSERT(!ScriptSchedulerTestAccess::mirroredTarget(alias, actor, resources));
	}

	void test_explicit_chore_play_still_rejects_an_absent_chore() {
		mountScenes();
		uint32 task;
		auto result = scheduler.startAuthored("SceneAdd('logic')", "scene setup", 100, task);
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
		result = scheduler.startAuthored("ChorePlay('absent.chore')", "explicit chore", 100, task);
		TS_ASSERT(result.status == Telltale::ScriptStatus::RuntimeError);
		TS_ASSERT(result.error.detail.contains("missing_resource"));
	}

	void test_missing_optional_idle_chore_audio_is_cached_as_silence() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::idleAudioIsCachedSilence(scheduler, "absent.chore", error));
	}

	static void symbol(Telltale::ByteBuffer &bytes, const char *name) {
		uint64 hash = Telltale::Preferences::hash(name, strlen(name));
		TelltaleFixtures::word(bytes, uint32(hash));
		TelltaleFixtures::word(bytes, uint32(hash >> 32));
	}
	static Telltale::ByteBuffer preferenceMember(const char *key, uint32 floatBits = 0x3e800000) {
		using namespace TelltaleFixtures;
		const byte magic[] = {'E','R','T','M'};
		ByteBuffer b(magic, 4);
		bool vector = !strcmp(key, "gamewindow");
		word(b, vector ? 4 : 3);
		symbol(b, "PropertySet"); word(b, 0x4a2ac9d7);
		symbol(b, "Flags"); word(b, 0x1d4adba7);
		symbol(b, "Symbol"); word(b, 0x8472f3d3);
		if (vector) {
			symbol(b, "Vector2");
			word(b, 0x6dfc6c4c);
		}
		word(b, 1); word(b, 0); word(b, 0);
		uint block = b.size();
		word(b, 0);
		word(b, 1);
		const char *type = "int";
		if (vector)
			type = "Vector2";
		else if (!strcmp(key, "dlg") || !strcmp(key, "Field of View"))
			type = "float";
		else if (!strcmp(key, "episode"))
			type = "String";
		else if (!strcmp(key, "general"))
			type = "DCArray<String>";
		symbol(b, type);
		word(b, 1);
		symbol(b, key);
		if (vector) {
			word(b, 0x40400000);
			word(b, 0x40000000);
		} else if (!strcmp(type, "float")) {
			word(b, floatBits);
		} else if (!strcmp(type, "String")) {
			word(b, 2);
			b.push_back('O');
			b.push_back('K');
		} else {
			word(b, !strcmp(type, "int") ? 17 : 0);
		}
		WRITE_LE_UINT32(b.data() + block, b.size() - block);
		return b;
	}
	void test_preference_parser_bounds_and_transaction() {
		using namespace TelltaleFixtures;
		TS_ASSERT_EQUALS(Preferences::hash("Render Quality", 14), 0x4344f72eaec1940eULL);
		ByteBuffer valid = preferenceMember("Example");
		for (uint i = 0; i < valid.size(); ++i) {
			ByteBuffer cut(valid.data(), i);
			Preferences::Entries entries;
			TS_ASSERT(!Preferences::parse(cut, entries));
			TS_ASSERT(entries.empty());
		}
		for (uint i : {0u, 4u, 8u, 16u, 44u, 48u, 52u, 56u, 60u, 64u, 72u}) {
			ByteBuffer changed = valid;
			changed[i] ^= 0x80;
			Preferences::Entries entries;
			TS_ASSERT(!Preferences::parse(changed, entries));
			TS_ASSERT(entries.empty());
		}
		Preferences::Entries entries;
		TS_ASSERT(Preferences::parse(valid, entries));
		TS_ASSERT(!Preferences::parse(valid, entries));
		TS_ASSERT_EQUALS(entries.size(), 1u);
		ByteBuffer nonempty = preferenceMember("general");
		nonempty.back() = 1;
		TS_ASSERT(!Preferences::parse(nonempty, entries));
		valid.push_back(0);
		TS_ASSERT(!Preferences::parse(valid, entries));
	}
	void test_missing_preference_member_stops_task() {
		mountImports();
		const auto result = scheduler.startAuthored("pcall(GetPreferences)", "prefs", 100, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.resource, "prefs");
		TS_ASSERT_EQUALS(result.error.detail, "prefs_audio.prop");
		TS_ASSERT_EQUALS(result.error.code, "missing_resource");
		TS_ASSERT(!scheduler.isRunning(id));
	}
	void mountPreferences() {
		using namespace TelltaleFixtures;
		const char *names[] = {"audio", "auto_acting", "control_mouse", "dlg", "episode", "gamewindow",
			"general", "lang", "language", "project", "treasure_hunt", "usage"};
		ByteBuffer table, payload;
		word(table, 0);
		word(table, ARRAYSIZE(names));
		for (const char *name : names) {
			const Common::String file = Common::String::format("prefs_%s.prop", name);
			ByteBuffer b = preferenceMember(name);
			record(table, file.c_str(), payload.size(), b.size());
			payload.push_back(b);
		}
		mountedData.clear();
		for (uint32 v : {7u, 0u, 2u, 1u, 0u, payload.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
			word(mountedData, v);
		mountedData.push_back(table);
		mountedData.push_back(payload);
		Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("fixture", TelltaleFixtures::open(mountedData, error), error));
	}
	void testPreferencesSaveScopeAndLocalArrays() {
		mountPreferences();
		Telltale::Diagnostic error;
		for (int pass = 0; pass < 2; ++pass) {
			TS_ASSERT(scheduler.initialize(error, &store));
			TS_ASSERT(!Telltale::PropertyHandleTestAccess::preferencesExcluded(scheduler));
			auto invalid = scheduler.startAuthored(R"lua(
				local p = GetPreferences()
				local copy = {__ScriptObject=p.__ScriptObject}
				assert(not pcall(PropertyDontSaveInSaveGames, copy))
				assert(not pcall(PropertyDontSaveInSaveGames, p, true))
				assert(not pcall(PropertyDontSaveInSaveGames))
				assert(not pcall(PropertyMakeLocal, copy, "general"))
				assert(not pcall(PropertyMakeLocal, p, "audio"))
				assert(not pcall(PropertyMakeLocal, p, "missing"))
			)lua", "bad prefs", 500, id);
			TS_ASSERT_EQUALS(invalid.error.detail, "");
			TS_ASSERT(invalid.status == Status::Complete);
			TS_ASSERT(!Telltale::PropertyHandleTestAccess::preferencesExcluded(scheduler));
			auto result = scheduler.startAuthored(R"lua(
				local p = GetPreferences()
				PropertyDontSaveInSaveGames(p)
				assert(PropertyMakeLocal(p, "general") == true)
				assert(PropertyMakeLocal(GetPreferences(), "GENERAL") == false)
				assert(rawget(p,"general")==nil and p.audio==17)
				assert(ContainerGetNumElements(p.general)==0)
				ContainerInsertElement(p.general, 'save')
				assert(ContainerGetElement(p.GENERAL, 0)=='save')
			)lua", "local prefs", 500, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Complete);
			TS_ASSERT(Telltale::PropertyHandleTestAccess::preferencesExcluded(scheduler));
		}
	}

	void test_archived_preference_proxy() {
		mountPreferences();
		Telltale::Diagnostic error;
		for (int pass = 0; pass < 2; ++pass) {
			TS_ASSERT(scheduler.initialize(error, &store));
			const char *script = "local p=GetPreferences() assert(rawequal(p,GetPreferences())) "
				"local k,v=next(p) assert(k=='__ScriptObject' and type(v)=='userdata' and next(p,k)==nil) "
				"assert(type(getmetatable(p))=='table' and p.audio==17 and rawget(p,'audio')==nil) "
				"assert(p.gamewindow.x==3 and p.gamewindow.y==2 and p.dlg==0.25 and p.episode=='OK') "
				"assert(p['Window Size X']==nil and ContainerGetNumElements(p.general)==0) "
				"p.dlg=0.75 p.episode='new' assert(p.dlg==0.75 and p.episode=='new') "
				"assert(not pcall(function() p.audio=2.5 end)) "
				"p.audio=21 assert(p.AUDIO==21 and rawget(p,'audio')==nil) "
				"assert(not pcall(function() return p.unknown end))";
			TS_ASSERT(scheduler.startAuthored(script, "prefs", 1000, id).status == Status::Complete);
		}
	}
	void testImportBindingReportsMissingResource() {
		store.close();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		const auto result = scheduler.startAuthored("require('Missing.lua')", "caller", 100, id);
		TS_ASSERT_EQUALS(result.error.code, "missing_resource");
		TS_ASSERT_EQUALS(result.error.resource, "caller");
		TS_ASSERT_EQUALS(result.error.pc, 2u);
	}

	void testLoadingHookUsesOnlyCompletedImportsAndFlatTextureNames() {
		mountImports();
		struct Frames : Telltale::ScriptScheduler::LoadingDisplay {
			Common::Array<Common::String> names;
			bool drawLoading(const Telltale::ResourceStore &, const Common::String &name, Telltale::Diagnostic &) override {
				names.push_back(name);
				return true;
			}
		} frames;
		scheduler.setLoadingDisplay(&frames);
		const auto result = scheduler.startAuthored(R"lua(
			ResourceSetLoadingCall("Spinner()")
			function guestBody() end
			require("First.lua")
			function Spinner() RenderFullscreenTexture("splash01",true) end
			assert(pcall(require,"Second.lua"))
			require("Second.lua")
			assert(not pcall(RenderFullscreenTexture,"../outside",true))
			assert(not pcall(RenderFullscreenTexture,"a/b",true))
			assert(not pcall(RenderFullscreenTexture,"a\000b",true))
			assert(not pcall(RenderFullscreenTexture,"image",1))
			assert(not pcall(ResourceSetLoadingCall,"Spinner();code()"))
			ResourceSetLoadingCall("")
		)lua", "loading", 2000, id);
		scheduler.setLoadingDisplay(nullptr);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT_EQUALS(frames.names.size(), 1u);
		if (frames.names.size() == 1)
			TS_ASSERT_EQUALS(frames.names[0], "splash01.d3dtx");
	}
	void testNestedImportsAndYieldingChild() {
		mountImports();
		const char *script =
			"local function one(...) assert(arg.n==1 and arg[1]==true) end "
			"log='' function guestBody() if log=='' then log='A' "
			"one(require('Second.lua')) log=log..'C' else log=log..'B' "
			"ThreadStart(function() Yield() log=log..'D' end) end end "
			"one(require('First.lua')) one(require('FIRST.LUA')) assert(log=='ABC')";
		TS_ASSERT(scheduler.startAuthored(script, "root", 2000, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.importedCount(), 2u);
		TS_ASSERT(scheduler.dispatch(0, 200).status == Status::Complete);
		Common::String log;
		TS_ASSERT(scheduler.readString("log", log));
		TS_ASSERT_EQUALS(log, "ABCD");
	}
	void testImportDirectYieldAndCancellation() {
		mountImports();
		const char *script = "function guestBody() Yield() end assert(require('First.lua'))";
		TS_ASSERT(scheduler.startAuthored(script, "root", 500, id).status == Status::Yielded);
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0u);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.cancel(id, error));
		TS_ASSERT(scheduler.startAuthored(script, "retry", 500, id).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.importedCount(), 1u);
	}
	void testPendingAliasStopsBothTasksAndAllowsRetry() {
		mountImports();
		uint32 owner, contender;
		const char *source = "function guestBody() Yield() end assert(require('First.lua'))";
		TS_ASSERT(scheduler.startAuthored(source, "owner", 500, owner).status == Status::Yielded);
		TS_ASSERT(scheduler.isRunning(owner));
		const auto result = scheduler.startAuthored("require('FIRST.LUA')", "contender", 500, contender);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.code, "scheduler.importBusy");
		TS_ASSERT_EQUALS(result.error.resource, "contender");
		TS_ASSERT_DIFFERS(owner, contender);
		TS_ASSERT(!scheduler.isRunning(owner));
		TS_ASSERT(!scheduler.isRunning(contender));
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0u);
		TS_ASSERT(scheduler.startAuthored(source, "retry", 500, id).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.importedCount(), 1u);
	}
	void testFailedImportCanRetry() {
		mountImports();
		auto result = scheduler.startAuthored("require('First.lua')", "missingFunction", 500, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.resource, "First.lua");
		TS_ASSERT_EQUALS(result.error.prototype, 0u);
		TS_ASSERT_EQUALS(result.error.pc, 1u);
		result = scheduler.startAuthored("function guestBody() require('FIRST.lua') end require('First.lua')", "cycle", 500, id);
		TS_ASSERT_EQUALS(result.error.code, "scheduler.importCycle");
		result = scheduler.startAuthored("function guestBody() error('failed') end pcall(require,'First.lua')", "caught", 500, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0u);
		result = scheduler.startAuthored("function guestBody() while true do end end require('First.lua')", "limit", 500, id);
		TS_ASSERT(result.status == Status::BudgetExceeded);
		result = scheduler.startAuthored("function guestBody() end assert(require('First.lua'))", "retry", 500, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.importedCount(), 1u);
	}
	void testPollingCancelsImportAndAllowsRetry() {
		mountImports();
		int polls = 0;
		scheduler.setCancelPoll([](void *context) { return ++*static_cast<int *>(context) == 2; }, &polls);
		auto result = scheduler.startAuthored("function guestBody() while true do end end require('First.lua')", "poll", 2000, id);
		scheduler.setCancelPoll(nullptr, nullptr);
		TS_ASSERT(result.status == Status::Cancelled);
		TS_ASSERT_EQUALS(result.error.resource, "poll");
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0u);
		TS_ASSERT(!scheduler.isRunning(id));
		result = scheduler.startAuthored("function guestBody() end assert(require('First.lua'))", "retry", 500, id);
		TS_ASSERT(result.status == Status::Complete);
	}
	void testSystemRegistration() {
		mountImports();
		const char *script =
			"local function zero(...) assert(arg.n==0) end "
			"assert(IsEngineWii()==false and IsRunningFromMaya()==false) zero(ResourceSetLoadingCall('callback()'))";
		TS_ASSERT(scheduler.startAuthored(script, "system", 500, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.loadingCallback(), "callback()");
		scheduler.reset();
		TS_ASSERT(scheduler.loadingCallback().empty());
	}
	void testDialogAndSubtitleRegistrationsReturnNothingWithoutDispatch() {
		const auto result = scheduler.startAuthored(R"lua(
			local function count(...) return arg.n end
			local function unexpected() error('registration invoked callback') end
			Dialog_OnBegin=unexpected Dialog_OnEnd=unexpected Dialog_OnChoice=unexpected
			Subtitle_OnCreate=unexpected Subtitle_OnDestroy=unexpected
			Subtitle_OnBeginSequence=unexpected Subtitle_OnEndSequence=unexpected
			assert(count(DialogUISetDlgBeginCallback('Dialog_OnBegin'))==0)
			assert(count(DialogUISetDlgEndCallback('Dialog_OnEnd'))==0)
			assert(count(DialogUISetNewChoiceCallback('Dialog_OnChoice'))==0)
			assert(count(SubtitleSetCreateCallback('Subtitle_OnCreate'))==0)
			assert(count(SubtitleSetDestroyCallback('Subtitle_OnDestroy'))==0)
			assert(count(SubtitleSetBeginSequenceCallback('Subtitle_OnBeginSequence'))==0)
			assert(count(SubtitleSetEndSequenceCallback('Subtitle_OnEndSequence'))==0)
		)lua", "callback registrations", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testDialogAndSubtitleRegistrationSlotsAreIndependentAndReset() {
		const auto result = scheduler.startAuthored(R"lua(
			SubtitleSetEndSequenceCallback('subtitle-end')
			DialogUISetNewChoiceCallback('choice')
			SubtitleSetCreateCallback('subtitle-create')
			DialogUISetDlgEndCallback('dialog-end')
			SubtitleSetBeginSequenceCallback('subtitle-begin')
			DialogUISetDlgBeginCallback('dialog-begin')
			SubtitleSetDestroyCallback('subtitle-destroy')
			DialogUISetDlgBeginCallback('replacement')
		)lua", "callback slots", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		const char *expected[] = {"replacement", "dialog-end", "choice", "subtitle-create", "subtitle-destroy", "subtitle-begin", "subtitle-end"};
		for (uint i = 0; i < 7; ++i)
			TS_ASSERT_EQUALS(Telltale::DialogCallbackTestAccess::name(scheduler, i), expected[i]);
		scheduler.reset();
		for (uint i = 0; i < 7; ++i)
			TS_ASSERT(Telltale::DialogCallbackTestAccess::name(scheduler, i).empty());
	}
	void testDialogAndSubtitleInvalidRegistrationsPreserveEverySlot() {
		const auto result = scheduler.startAuthored(R"lua(
			local setters={DialogUISetDlgBeginCallback,DialogUISetDlgEndCallback,DialogUISetNewChoiceCallback,
				SubtitleSetCreateCallback,SubtitleSetDestroyCallback,SubtitleSetBeginSequenceCallback,SubtitleSetEndSequenceCallback}
			for i,f in ipairs(setters) do
				f(string.rep('x',255))
				f('valid-'..i)
				assert(not pcall(f))
				assert(not pcall(f,nil))
				assert(not pcall(f,'valid',2))
				for _,bad in ipairs({false,42,{},'',string.char(0), 'ab'..string.char(0)..'cd',string.rep('x',256),string.rep('x',4097)}) do
					assert(not pcall(f,bad))
				end
			end
		)lua", "invalid callback slots", 9000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		for (uint i = 0; i < 7; ++i)
			TS_ASSERT_EQUALS(Telltale::DialogCallbackTestAccess::name(scheduler, i), Common::String::format("valid-%u", i + 1));
	}
	void testObservedLocalizationQueries() {
		mountImports();
		const char *source =
			"local function check(...) assert(arg.n==1 and arg[1]==false) end "
			"check(LocalizationGetEnabled('Wii')) check(LocalizationGetEnabled('XBox')) "
			"local function reject(kind,...) local ok,err=pcall(LocalizationGetEnabled,unpack(arg,1,arg.n)) "
			"assert(not ok and string.find(err,'Unsupported LocalizationGetEnabled '..kind)) end "
			"reject('arguments') reject('arguments',5) reject('arguments','Wii','XBox') "
			"reject('key','Xbox') reject('key','Wii'..string.char(0)) reject('key','')";
		TS_ASSERT(scheduler.startAuthored(source, "localization", 1500, id).status == Status::Complete);
	}
	void testNewGameRequestsFreshEnvironmentAfterScriptReturns() {
		mountProjectNumeric();
		const auto result = scheduler.startAuthored(R"lua(
			assert(not pcall(NewGame,"../bad.lua"))
			assert(not pcall(NewGame,"boot.lenc"))
			assert(not pcall(NewGame,"boot.lua",false))
			NewGame("start.lua")
			assert(not pcall(NewGame,"other.lua"))
			afterRequest=42
		)lua", "deferred new game", 800, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.scriptRequests().empty());
		TS_ASSERT_EQUALS(scheduler.newGameRequest(), "start.lua");
		float value;
		TS_ASSERT(scheduler.readNumber("afterRequest", value) && value == 42);
		scheduler.reset();
		TS_ASSERT(scheduler.newGameRequest().empty());
	}
	void testLoadScriptQueuesWithoutEvaluatingRetailScript() {
		mountProjectNumeric();
		const auto result = scheduler.startAuthored(R"lua(
			local function zero(...) assert(arg.n==0) end
			assert(Legal==nil)
			zero(LoadScript('Legal.lua'))
			assert(Legal==nil)
			zero(LoadScript('Menu.lua'))
			zero(LoadScript('Legal.lua'))
			assert(Legal==nil)
		)lua", "queued LoadScript", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		const auto &requests = scheduler.scriptRequests();
		TS_ASSERT_EQUALS(requests.size(), 3U);
		if (requests.size() == 3) {
			TS_ASSERT_EQUALS(requests[0], "Legal.lua");
			TS_ASSERT_EQUALS(requests[1], "Menu.lua");
			TS_ASSERT_EQUALS(requests[2], "Legal.lua");
		}
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0U);
		scheduler.reset();
		TS_ASSERT(scheduler.scriptRequests().empty());
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.scriptRequests().empty());
	}

	void testLoadScriptRejectsMalformedRequestsWithoutChangingQueue() {
		mountProjectNumeric();
		const auto result = scheduler.startAuthored(R"lua(
			local function zero(...) assert(arg.n==0) end
			zero(LoadScript('Legal.lua'))
			for _,name in ipairs({'', '../Legal.lua', 'sub/Legal.lua', 'sub\\Legal.lua',
				'C:Legal.lua', '.lua', 'Legal.lenc', 'Legal.lua'..string.char(0),
				string.rep('x',252)..'.lua'}) do
				assert(not pcall(LoadScript,name))
			end
			for _,name in ipairs({false, 42, {}}) do assert(not pcall(LoadScript,name)) end
			assert(not pcall(LoadScript))
			assert(not pcall(LoadScript,'Legal.lua',1))
			zero(LoadScript(string.rep('x',251)..'.lua'))
		)lua", "invalid queued LoadScript", 3000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		const auto &requests = scheduler.scriptRequests();
		TS_ASSERT_EQUALS(requests.size(), 2U);
		if (requests.size() == 2) {
			TS_ASSERT_EQUALS(requests[0], "Legal.lua");
			TS_ASSERT_EQUALS(requests[1].size(), 255U);
		}
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0U);
	}

	void testLoadScriptCapsQueueAndKeepsIsolatedDependency() {
		const auto legacy = scheduler.startAuthored("LoadScript('Legal.lua')", "isolated boot", 100, id);
		TS_ASSERT(legacy.status == Status::MissingDependency);
		TS_ASSERT_EQUALS(legacy.error.detail, "LoadScript");
		TS_ASSERT(scheduler.scriptRequests().empty());
		mountProjectNumeric();
		const auto queued = scheduler.startAuthored(R"lua(
			for i=1,32 do LoadScript('Script'..i..'.lua') end
			assert(not pcall(LoadScript,'overflow.lua'))
		)lua", "bounded queued LoadScript", 6000, id);
		TS_ASSERT_EQUALS(queued.error.detail, "");
		TS_ASSERT(queued.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.scriptRequests().size(), 32U);
		if (scheduler.scriptRequests().size() == 32) {
			TS_ASSERT_EQUALS(scheduler.scriptRequests()[0], "Script1.lua");
			TS_ASSERT_EQUALS(scheduler.scriptRequests()[31], "Script32.lua");
		}
	}

	void testSceneOpenQueuesWithoutInlineSceneOrCallback() {
		mountScenes();
		const auto result = scheduler.startAuthored(R"lua(
			called=0
			function Legal() called=called+1 end
			local function zero(...) assert(arg.n==0) end
			zero(SceneOpen('logic','Legal'))
			zero(SceneOpen('ui_main','Menu'))
			assert(called==0 and not AgentExists('logic_hints'))
		)lua", "open-request", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.sceneOpenRequests().size(), 2U);
		if (scheduler.sceneOpenRequests().size() == 2) {
			TS_ASSERT_EQUALS(scheduler.sceneOpenRequests()[0].scene, "logic");
			TS_ASSERT_EQUALS(scheduler.sceneOpenRequests()[0].callback, "Legal");
			TS_ASSERT_EQUALS(scheduler.sceneOpenRequests()[1].scene, "ui_main");
			TS_ASSERT_EQUALS(scheduler.sceneOpenRequests()[1].callback, "Menu");
		}
		TS_ASSERT(scheduler.scenes().empty());
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.realizeSceneOpen(0, error));
		TS_ASSERT_EQUALS(error.code, "");
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 1U);
		if (scheduler.scenes().size() == 1) {
			TS_ASSERT(scheduler.scenes()[0].active);
			TS_ASSERT_EQUALS(scheduler.scenes()[0].callback, "Legal");
			TS_ASSERT_EQUALS(scheduler.scenes()[0].definition.filename, "logic.scene");
		}
		TS_ASSERT(scheduler.startAuthored("assert(called==0 and AgentExists('logic_hints'))", "after-open", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.realizeSceneOpen(1, error));
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 2U);
		scheduler.reset();
		TS_ASSERT(scheduler.sceneOpenRequests().empty());
	}

	void testSceneRemoveDefersStateAndKeepsSceneHandlesStableUntilApply() {
		mountScenes(false, "logic.scene", true);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local function zero(...) assert(arg.n==0) end
			oldScene=SceneFind('ui_main')
			oldAgent=SceneGetSceneAgent(oldScene)
			assert(type(AgentGetProperties(oldAgent))=='table')
			zero(AgentHide(oldAgent,true))
			zero(GameLogicSetAgent(oldAgent))
			local hidden=SceneIsHidden(oldScene)
			zero(SceneRemove('ui_main'))
			assert(rawequal(oldScene,SceneFind('ui_main')))
			assert(rawequal(oldAgent,SceneGetSceneAgent(oldScene)))
			assert(SceneIsHidden(oldScene)==hidden)
			assert(SceneFind('logic'))
		)lua", "remove-deferred", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests().size(), 1U);
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests()[0], "ui_main");
		TS_ASSERT(scheduler.scenes()[0].active && scheduler.scenes()[1].active);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "ui_main.scene");
		TS_ASSERT(scheduler.isAgentHidden("ui_main.scene"));
		TS_ASSERT(scheduler.applySceneRemovals(error));
		TS_ASSERT_EQUALS(error.code, "");
		TS_ASSERT(scheduler.sceneRemoveRequests().empty());
		TS_ASSERT(scheduler.scenes()[0].active && !scheduler.scenes()[1].active);
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
		TS_ASSERT(!scheduler.isAgentHidden("ui_main.scene"));
		result = scheduler.startAuthored("assert(not pcall(SceneFind,'ui_main')) "
			"assert(not pcall(SceneGetSceneAgent,oldScene)) "
			"assert(not pcall(SceneIsHidden,oldScene)) "
			"assert(not pcall(AgentGetProperties,oldAgent)) "
			"SceneRemove('ui_main.scene') assert(SceneFind('logic'))", "remove-applied", 200, id);
		TS_ASSERT(scheduler.sceneRemoveRequests().empty());
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testSceneRemoveRejectsInvalidDuplicateAndOverflowWithoutPartialQueue() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local function reject(...) assert(not pcall(SceneRemove,unpack(arg,1,arg.n))) end
			reject() reject(nil) reject(1) reject('') reject('missing')
			reject('logic',nil) reject('../logic') reject('sub/logic')
			reject('logic'..string.char(0)) reject(string.rep('x',256))
			reject('.scene') reject('../logic.scene') reject('logic.scene.scene')
			SceneRemove('logic.scene') reject('logic') reject('logic.scene')
			assert(SceneFind('logic') and SceneFind('ui_main'))
		)lua", "remove-invalid", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests().size(), 1U);
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests()[0], "logic");
		Telltale::ScriptSchedulerTestAccess::addActiveSceneAliases(scheduler, 32);
		result = scheduler.startAuthored(R"lua(
			for i=0,30 do SceneRemove('alias'..i) end
			assert(not pcall(SceneRemove,'alias31'))
			assert(SceneFind('alias31'))
		)lua", "remove-overflow", 2000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests().size(), 32U);
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests()[31], "alias30");
		Telltale::ScriptSchedulerTestAccess::deactivateScene(scheduler, "alias30");
		TS_ASSERT(!scheduler.applySceneRemovals(error));
		TS_ASSERT_DIFFERS(error.code, "");
		TS_ASSERT_EQUALS(scheduler.sceneRemoveRequests().size(), 32U);
		TS_ASSERT(scheduler.scenes()[0].active && scheduler.scenes()[1].active && scheduler.scenes()[2].active);
		scheduler.reset();
		TS_ASSERT(scheduler.sceneRemoveRequests().empty());
	}

	void testSceneRemoveUnavailableWithoutResourceStore() {
		auto result = scheduler.startAuthored("assert(SceneRemove==nil)", "no-resources", 100, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testSceneOpenRejectsInvalidRequestsWithoutChangingQueue() {
		mountScenes();
		const auto result = scheduler.startAuthored(R"lua(
			local function reject(...) assert(not pcall(SceneOpen,unpack(arg,1,arg.n))) end
			SceneOpen('logic','Legal')
			reject() reject('logic') reject('logic','Legal',1)
			reject(4,'Legal') reject('logic',false)
			reject('', 'Legal') reject('../logic','Legal') reject('sub/logic','Legal')
			reject('logic','') reject('logic','../Legal')
			reject('logic'..string.char(0),'Legal') reject('logic','Legal'..string.char(0))
			reject(string.rep('x',256),'Legal') reject('logic',string.rep('x',256))
			reject('logic','Legal')
			SceneOpen(string.rep('x',255),'Callback')
		)lua", "invalid-open-request", 4000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.sceneOpenRequests().size(), 2U);
		if (scheduler.sceneOpenRequests().size() == 2) {
			TS_ASSERT_EQUALS(scheduler.sceneOpenRequests()[0].scene, "logic");
			TS_ASSERT_EQUALS(scheduler.sceneOpenRequests()[1].scene.size(), 255U);
		}
	}

	void testSceneOpenBoundsAndRealizationFailureRemainRecoverable() {
		mountScenes();
		const auto result = scheduler.startAuthored(R"lua(
			SceneOpen('absent','Missing')
			for i=1,31 do SceneOpen('scene'..i,'Callback') end
			assert(not pcall(SceneOpen,'overflow','Callback'))
		)lua", "bounded-open-request", 5000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.sceneOpenRequests().size(), 32U);
		Telltale::Diagnostic error;
		TS_ASSERT(!scheduler.realizeSceneOpen(32, error));
		TS_ASSERT_DIFFERS(error.code, "");
		TS_ASSERT(!scheduler.realizeSceneOpen(0, error));
		TS_ASSERT_EQUALS(error.code, "missing_resource");
		TS_ASSERT(scheduler.scenes().empty());
		TS_ASSERT_EQUALS(scheduler.sceneOpenRequests().size(), 32U);
		scheduler.reset();
		TS_ASSERT(scheduler.sceneOpenRequests().empty());
	}

	void testProjectOptionBindingsMatchRetailCallShapeAndState() {
		const auto result = scheduler.startAuthored(R"lua(
			local function zero(...) assert(arg.n==0) end
			local function pc(...) assert(arg.n==1 and type(arg[1])=='boolean' and arg[1]) end
			zero(DialogSetBGChoreBehaviorVersion2())
			zero(TextRenderEmptyChars(true))
			zero(WalkAnimatorUseCurrentPriorities())
			zero(RenderUseLightsRadiusForDistances(true))
			pc(IsEnginePC())
			assert(IsEditorMode()==false)
			zero(RenderForce_16_by_9_AspectRatio(true))
			local levels=RenderGetQualityLevels()
			assert(type(levels)=='table' and table.getn(levels)==9 and
				rawget(levels,'__ScriptObject')==nil and getmetatable(levels)==nil)
			for i=1,9 do assert(rawget(levels,i)==i) end
			zero(RenderSetCurQualityLevel(levels[9]))
		)lua", "project option calls", 2000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		for (uint i = 0; i < 5; ++i)
			TS_ASSERT(Telltale::ProjectOptionTestAccess::flag(scheduler, i));
		TS_ASSERT_EQUALS(Telltale::ProjectOptionTestAccess::quality(scheduler), 9u);
		scheduler.reset();
		for (uint i = 0; i < 5; ++i)
			TS_ASSERT(!Telltale::ProjectOptionTestAccess::flag(scheduler, i));
		TS_ASSERT_EQUALS(Telltale::ProjectOptionTestAccess::quality(scheduler), 0u);
	}
	void testProjectOptionInvalidCallsLeaveStateUnchanged() {
		const auto result = scheduler.startAuthored(R"lua(
			local function bad(f,...) assert(not pcall(f,unpack(arg,1,arg.n))) end
			DialogSetBGChoreBehaviorVersion2()
			WalkAnimatorUseCurrentPriorities()
			TextRenderEmptyChars(true)
			RenderUseLightsRadiusForDistances(true)
			RenderForce_16_by_9_AspectRatio(true)
			RenderSetCurQualityLevel(9)
			for _,f in ipairs({DialogSetBGChoreBehaviorVersion2,WalkAnimatorUseCurrentPriorities,
				IsEnginePC,IsEditorMode,RenderGetQualityLevels}) do bad(f,true) end
			for _,f in ipairs({TextRenderEmptyChars,RenderUseLightsRadiusForDistances,
				RenderForce_16_by_9_AspectRatio}) do
				bad(f) bad(f,1) bad(f,'true') bad(f,true,false)
			end
			for _,v in ipairs({0,10,1.5,false,'9',{},-1}) do bad(RenderSetCurQualityLevel,v) end
			bad(RenderSetCurQualityLevel) bad(RenderSetCurQualityLevel,9,9)
		)lua", "project option invalid", 3500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		for (uint i = 0; i < 5; ++i)
			TS_ASSERT(Telltale::ProjectOptionTestAccess::flag(scheduler, i));
		TS_ASSERT_EQUALS(Telltale::ProjectOptionTestAccess::quality(scheduler), 9u);
	}
	void testProjectPreferenceAssignmentsPreserveTypesAndRawProxy() {
		mountPreferences();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("p=GetPreferences()", "project prefs setup", 200, id).status == Status::Complete);
		Telltale::ProjectOptionTestAccess::addProjectPreferences(scheduler);
		const auto result = scheduler.startAuthored(R"lua(
			assert(p['Style Idle Transition Time']==0.5 and p['Render Quality']==-1)
			assert(rawget(p,'Style Idle Transition Time')==nil and rawget(p,'Render Quality')==nil)
			p['Style Idle Transition Time']=0.2
			p['Render Quality']=9
			assert(p['Style Idle Transition Time']>0.19 and p['Style Idle Transition Time']<0.21)
			assert(p['Render Quality']==9)
			for _,v in ipairs({false,'0.2',{},1e40}) do
				assert(not pcall(function() p['Style Idle Transition Time']=v end))
			end
			for _,v in ipairs({false,'9',{},9.5,1e40}) do
				assert(not pcall(function() p['Render Quality']=v end))
			end
			assert(p['Style Idle Transition Time']>0.19 and p['Style Idle Transition Time']<0.21)
			assert(p['Render Quality']==9)
			assert(rawget(p,'Style Idle Transition Time')==nil and rawget(p,'Render Quality')==nil)
		)lua", "project preferences", 3000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testMenuVolumeReachesTheLiveMixerWithoutChangingTheProjectMix() {
		mountProjectNumeric();
		TS_ASSERT(scheduler.startAuthored("PropertySet('prefs_audio','Audio Mix Music',0.3)", "mix", 500, id)
		          .status == Status::Complete);
		Telltale::ProjectOptionTestAccess::setMusic(scheduler, 0.8f);
		TS_ASSERT_DELTA(scheduler.audioLevels().music, 0.24f, 0.00001f);
		Telltale::ProjectOptionTestAccess::setMusic(scheduler, 0);
		TS_ASSERT_EQUALS(scheduler.audioLevels().music, 0.0f);
		TS_ASSERT(scheduler.startAuthored("assert(PropertyGet('prefs_audio','Volume Music')==1)", "source", 200, id)
		          .status == Status::Complete);
	}

	void testProjectMixSurvivesEnvironmentRestart() {
		mountProjectNumeric();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("PropertySet('prefs_audio','Volume Master',0.5) "
			"PropertySet('prefs_audio','Audio Mix Music',0.3) "
			"PropertySet('prefs_audio','Volume Music',0.8) "
			"PropertySet('prefs_audio','Volume Voice',0) "
			"PropertySet('prefs_audio','Volume Sound',0.25)", "mix", 2000, id).status == Status::Complete);
		TS_ASSERT(scheduler.restart(error));
		const auto levels = scheduler.audioLevels();
		TS_ASSERT_DELTA(levels.music, 0.12f, 0.00001f);
		TS_ASSERT_DELTA(levels.ambient, 0.25f, 0.00001f);
		TS_ASSERT_DELTA(levels.effects, 0.10f, 0.00001f);
		const auto mixed = scheduler.mixerLevels();
		TS_ASSERT_DELTA(mixed.effects, 0.1f * .42f * .8f, 0.00001f);
		TS_ASSERT_DELTA(mixed.music, 0.12f * .8f, 0.00001f);
		TS_ASSERT_DELTA(mixed.ambient, 0.25f * .8f, 0.00001f);
		TS_ASSERT_EQUALS(mixed.voice, 0.0f);
		TS_ASSERT_EQUALS(levels.voice, 0.0f);
		TS_ASSERT(scheduler.startAuthored("assert(PropertyGet('prefs_audio','Volume Voice')==0) "
			"PropertySet('prefs_audio','Volume Master',0)", "mute", 2000, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.audioLevels().music, 0.0f);
		TS_ASSERT_EQUALS(scheduler.mixerLevels().effects, 0.0f);
		scheduler.reset();
		TS_ASSERT(!scheduler.restart(error));
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("assert(PropertyGet('prefs_audio','Volume Voice')==1)", "initial", 500, id)
		          .status == Status::Complete);
		TS_ASSERT_DELTA(scheduler.audioLevels().music, 0.15f, 0.00001f);
	}

	void testLoadScriptKeepsLogicValuesButNewGameRestoresDefaults() {
		mountScenes();
		Telltale::Diagnostic error;
		for (uint step = 0; step < 3; ++step) {
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 200, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			const auto result = scheduler.startAuthored(step == 0 ? R"lua(
				local a=AgentFind('logic_hints')
				GameLogicSetAgent(a)
				a.mProps.bool=true
				a.mProps.String='port'
				LoadScript('next.lua')
			)lua" : step == 1 ? R"lua(
				local a=AgentFind('logic_hints')
				GameLogicSetAgent(a)
				assert(a.mProps.bool and a.mProps.String=='port')
				NewGame('start.lua')
			)lua" : "assert(AgentFind('logic_hints').mProps.bool==false)", "restart", 1200, id);
			TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
			if (step < 2)
				TS_ASSERT(scheduler.restart(error));
		}
	}

	void testActionsForClosedScenesAreCheckedAndAppliedWhenOpened() {
		typedef Telltale::PropertyHandleTestAccess Access;
		mountScenes(false, "logic_flag");
		Telltale::Diagnostic error;
		TS_ASSERT(!Access::finishWorldAction(scheduler, error, false, "logic_missing"));
		TS_ASSERT(!Access::finishWorldAction(scheduler, error, false, "logic_flag", true));
		TS_ASSERT(scheduler.scenes().empty());
		for (uint step = 0; step < 3; ++step) {
			if (step == 1)
				TS_ASSERT(Access::finishWorldAction(scheduler, error, false, "logic_flag"));
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 200, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			const char *check = step == 1 ? "assert(AgentFind('logic_flag').mProps.bool)" :
			                                "assert(not AgentFind('logic_flag').mProps.bool)";
			TS_ASSERT(scheduler.startAuthored(check, "check", 300, id).status == Status::Complete);
			TS_ASSERT(scheduler.startAuthored("NewGame('start.lua')", "reset", 200, id).status == Status::Complete);
			TS_ASSERT(scheduler.restart(error));
		}
	}

	void testExchangeHistoryBelongsToTheGameAcrossScriptChanges() {
		typedef Telltale::PropertyHandleTestAccess Access;
		mountScenes();
		Telltale::Diagnostic error;
		Access::rememberConversation(scheduler);
		for (uint step = 0; step < 2; ++step) {
			TS_ASSERT(Access::remembered(scheduler));
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 200, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			TS_ASSERT(scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints'))", "select", 300, id).status == Status::Complete);
			TS_ASSERT(scheduler.startAuthored(step ? "NewGame('start.lua')" : "LoadScript('next.lua')",
			                                  "leave", 200, id).status == Status::Complete);
			TS_ASSERT(scheduler.restart(error));
		}
		TS_ASSERT(!Access::remembered(scheduler));
		Access::rememberConversation(scheduler);
		scheduler.reset();
		TS_ASSERT(!Access::remembered(scheduler));
	}

	void testOnlyCompletedDialogVisibilitySurvivesUntilNewGame() {
		typedef Telltale::PropertyHandleTestAccess Access;
		mountScenes();
		Telltale::Diagnostic error;
		for (uint step = 0; step < 4; ++step) {
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 400, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			TS_ASSERT(scheduler.activateScene("ui_main", error));
			TS_ASSERT(scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints'))", "select", 300, id).status == Status::Complete);
			TS_ASSERT_EQUALS(Access::propHidden(scheduler, error), step == 2);
			if (step < 2)
				TS_ASSERT(Access::hideProp(scheduler, step == 0, error));
			if (step < 3) {
				TS_ASSERT(scheduler.startAuthored(step == 2 ? "NewGame('start.lua')" : "LoadScript('next.lua')",
				                                  "leave", 200, id).status == Status::Complete);
				TS_ASSERT(scheduler.restart(error));
			}
		}
	}

	void testCompletedDialogActionsSurviveARevisitUntilNewGame() {
		mountScenes(false, "logic_hints", true);
		Telltale::Diagnostic error;
		for (uint step = 0; step < 5; ++step) {
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 200, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			TS_ASSERT(scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints'))", "select", 300, id).status == Status::Complete);
			if (step != 2) {
				TS_ASSERT(scheduler.startAuthored("SceneAdd('ui_main')", "setup", 200, id).status == Status::Complete);
				TS_ASSERT(scheduler.activateScene("ui_main", error));
				if (step < 2) {
					TS_ASSERT(Telltale::PropertyHandleTestAccess::finishWorldAction(scheduler, error, step == 0));
				}
				const bool changed = step == 1 || step == 3;
				auto result = scheduler.startAuthored(changed ? "assert(AgentFind('ui_main.scene').mProps.bool)" :
				                                      "assert(not AgentFind('ui_main.scene').mProps.bool)", "world action", 400, id);
				TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
			}
			if (step < 4) {
				TS_ASSERT(scheduler.startAuthored(step == 3 ? "NewGame('start.lua')" : "LoadScript('next.lua')",
				                                  "leave", 200, id).status == Status::Complete);
				TS_ASSERT(scheduler.restart(error));
			}
		}
	}

	void testEnvironmentRestartPreservesGameTimeAndFrameSamples() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.dispatch(120, 100).status == Status::Complete);
		for (uint i = 1; i <= 16; ++i)
			TS_ASSERT(scheduler.dispatch(120 + i * 0.125f, 100).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(122.25f, 100).status == Status::Complete);
		TS_ASSERT(scheduler.restart(error));
		const auto result = scheduler.startAuthored(R"lua(
			assert(GetTotalTime()==122.25 and GetFrameTime()==0.25)
			assert(GetAverageFrameTime()==(15*0.125+0.25)/16)
			Sleep(0.5)
			assert(GetTotalTime()==122.75 and GetFrameTime()==0.375)
			assert(GetAverageFrameTime()==(14*0.125+0.25+0.375)/16)
		)lua", "new environment", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(122.375f, 100).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(122.75f, 100).status == Status::Complete);
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("assert(GetTotalTime()==0 and GetFrameTime()==0 and GetAverageFrameTime()==0)",
		                                  "fresh game", 100, id).status == Status::Complete);
	}

	void testProjectNumericPropertiesRoundtripAndReset() {
		mountProjectNumeric();
		const Telltale::ByteBuffer original = mountedData;
		auto result = scheduler.startAuthored(R"lua(
			local function one(...) assert(arg.n==1 and type(arg[1])=='number') return arg[1] end
			local function zero(...) assert(arg.n==0) end
			assert(one(PropertyGet('module_camera','Clip Plane - Far'))==350)
			zero(PropertySet('module_camera','Clip Plane - Far',351))
			assert(one(PropertyGet('module_camera','Clip Plane - Far'))==351)
			zero(PropertySet('module_camera','Clip Plane - Far',350))
			local keys={'Volume Master','Volume Music','Volume Sound','Volume Voice','Volume Ambient',
				'Audio Mix Master','Audio Mix Music','Audio Mix Sound','Audio Mix Voice','Audio Mix Ambient'}
			local values={1,1,1,1,1,1,0.15,0.8,1,0.5}
			for i,key in ipairs(keys) do
				zero(PropertySet('prefs_audio',key,i/10))
				assert(math.abs(one(PropertyGet('prefs_audio',key))-i/10)<0.00001)
				zero(PropertySet('prefs_audio',key,values[i]))
				assert(math.abs(one(PropertyGet('prefs_audio',key))-values[i])<0.00001)
			end
			zero(PropertySet('prefs_audio','Audio Mix Music',0.25))
			assert(math.abs(one(PropertyGet('prefs_audio','Audio Mix Music'))-0.25)<0.00001)
			zero(PropertySet('prefs_audio','Audio Mix Music',0.15))
		)lua", "project numeric", 5000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(mountedData.size(), original.size());
		TS_ASSERT(!memcmp(mountedData.data(), original.data(), original.size()));
		scheduler.reset();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		result = scheduler.startAuthored("assert(PropertyGet('module_camera','Clip Plane - Far')==350) "
			"assert(math.abs(PropertyGet('prefs_audio','Audio Mix Music')-0.15)<0.00001)",
			"project numeric reset", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testProjectNumericPropertiesRejectInvalidInputsWithoutMutation() {
		mountProjectNumeric(true);
		auto result = scheduler.startAuthored(R"lua(
			local function bad(f,...) assert(not pcall(f,unpack(arg,1,arg.n))) end
			assert(PropertyGet('module_camera','Clip Plane - Far')==350)
			bad(PropertySet,'module_camera','Clip Plane - Far',350.5)
			bad(PropertySet,'module_camera','Clip Plane - Far',1e40)
			bad(PropertySet,'module_camera','Clip Plane - Far',false)
			bad(PropertySet,'module_camera','Clip Plane - Far','351')
			bad(PropertySet,'module_camera','Clip Plane - Far')
			bad(PropertySet,'module_camera','Clip Plane - Far',351,0)
			bad(PropertySet,'module_camera','Other',351)
			bad(PropertySet,'other','Clip Plane - Far',351)
			bad(PropertySet,'module_camera'..string.char(0),'Clip Plane - Far',351)
			bad(PropertySet,'module_camera','Clip Plane - Far'..string.char(0),351)
			bad(PropertyGet,'other','Clip Plane - Far')
			bad(PropertyGet,'module_camera','Other')
			bad(PropertyGet,'module_camera')
			bad(PropertyGet,'module_camera','Clip Plane - Far',0)
			assert(PropertyGet('module_camera','Clip Plane - Far')==350)
			local mix=PropertyGet('prefs_audio','Audio Mix Music')
			bad(PropertySet,'prefs_audio','Audio Mix Music',1e40)
			bad(PropertySet,'prefs_audio','Audio Mix Music',{})
			bad(PropertySet,'prefs_audio','Volume Unknown',0.5)
			assert(PropertyGet('prefs_audio','Audio Mix Music')==mix)
			local function zero(...) assert(arg.n==0) end
			zero(PropertySet('module_camera','Clip Plane - Far',351))
			assert(PropertyGet('module_camera','Clip Plane - Far')==351)
		)lua", "project numeric invalid", 3000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testOrderedSceneRegistrations() {
		const char *script =
			"local function zero(...) assert(arg.n==0) end "
			"local function unexpected() error('inline callback') end "
			"LogicInit=unexpected UI_Init=unexpected Dialog_Init=unexpected Subtitle_Init=unexpected "
			"zero(SceneAdd('logic','LogicInit')) zero(SceneAdd('ui_main')) "
			"zero(SceneAdd('ui_overlay','UI_Init')) zero(SceneAdd('ui_dialog','Dialog_Init')) "
			"zero(SceneAdd('ui_subtitle','Subtitle_Init')) collectgarbage()";
		TS_ASSERT(scheduler.startAuthored(script, "registrations", 1000, id).status == Status::Complete);
		const char *names[] = {"logic", "ui_main", "ui_overlay", "ui_dialog", "ui_subtitle"};
		const char *callbacks[] = {"LogicInit", "", "UI_Init", "Dialog_Init", "Subtitle_Init"};
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 5u);
		for (uint i = 0; i < scheduler.scenes().size() && i < 5; ++i) {
			TS_ASSERT_EQUALS(scheduler.scenes()[i].name, names[i]);
			TS_ASSERT_EQUALS(scheduler.scenes()[i].callback, callbacks[i]);
		}
		scheduler.reset();
		TS_ASSERT(scheduler.scenes().empty());
	}
	void testAgentExistsIsFalseUntilSceneActivation() {
		mountScenes();
		const char *source =
			"local function one(...) assert(arg.n==1 and type(arg[1])=='boolean' and not arg[1]) end "
			"one(AgentExists('logic_hints')) SceneAdd('logic','LogicInit') "
			"one(AgentExists('logic_hints')) SceneAdd('ui_main') one(AgentExists('ui_cursor'))";
		TS_ASSERT(scheduler.startAuthored(source, "scene", 300, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 2u);
		TS_ASSERT_EQUALS(scheduler.scenes()[0].name, "logic");
		TS_ASSERT_EQUALS(scheduler.scenes()[0].definition.agents[0].name, "logic_hints");
		TS_ASSERT(!scheduler.scenes()[0].active);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.scenes()[0].active);
		TS_ASSERT(scheduler.startAuthored("assert(AgentExists('logic_hints') and not AgentExists('ui_cursor'))", "active", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		TS_ASSERT(scheduler.startAuthored("assert(AgentExists('ui_cursor') and not AgentExists('missing'))", "both", 100, id).status == Status::Complete);
		TS_ASSERT(!scheduler.activateScene("missing", error));
		TS_ASSERT_EQUALS(error.code, "missing_scene");
		scheduler.reset();
		TS_ASSERT(scheduler.scenes().empty());
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.startAuthored("assert(not AgentExists('logic_hints'))", "reset", 100, id).status == Status::Complete);
	}
	static Telltale::ByteBuffer positionRecord(uint32 x, uint64 symbolValue, bool unknownGroup, uint32 z = 0, bool rotated = false) {
		using namespace TelltaleFixtures;
		ByteBuffer b;
		auto hash = [&](uint64 value) { word(b, uint32(value)); word(b, uint32(value >> 32)); };
		word(b, unknownGroup ? 4 : 3);
		symbol(b, "Symbol"); word(b, 1); hash(0x990221055fe50803ULL); hash(symbolValue);
		symbol(b, "Vector3"); word(b, 1); hash(0xa1fb3b4404d8c439ULL);
		word(b, x); word(b, 0); word(b, z);
		symbol(b, "Quaternion"); word(b, 1); hash(0x53f29be330d2d613ULL);
		word(b, 0); word(b, rotated ? 0x3f800000 : 0); word(b, 0); word(b, rotated ? 0 : 0x3f800000);
		if (unknownGroup) { hash(17); word(b, 0); }
		return b;
	}
	void mountProjection(const char *cameraName = "cam_ui_main", const char *property = "cam_ui.prop", bool rotated = true, uint32 fov = 0x41200000, const char *secondProperty = nullptr) {
		using namespace TelltaleFixtures;
		ByteBuffer ui = sceneHeader("ui_main.scene");
		const uint body = ui.size();
		word(ui, 0); word(ui, 3);
		const bool front = !strcmp(property, "module_camera.prop");
		auto camera = positionRecord(0, 0, false, front ? 0 : 0x423715b5, rotated);
		if (front) {
			WRITE_LE_UINT32(camera.data(), 4);
			symbol(camera, "float"); word(camera, 1);
			symbol(camera, "Clip Plane - Near"); word(camera, 0x446d8000); // 950
		}
		appendAgent(ui, cameraName, property, &camera, secondProperty);
		auto left = positionRecord(0xc0a9f573, 0, false);
		auto right = positionRecord(0x40aaaabd, 0, false);
		appendAgent(ui, "left", nullptr, &left);
		appendAgent(ui, "right", nullptr, &right);
		WRITE_LE_UINT32(ui.data() + body, ui.size() - body);
		auto props = preferenceMember("Field of View", fov);
		ByteBuffer table;
		word(table, 0); word(table, 2);
		record(table, "ui_main.scene", 0, ui.size());
		record(table, front ? property : "cam_ui.prop", ui.size(), props.size());
		mountedData.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, uint32(ui.size() + props.size()),
			0u, 0u, 1u, 1u, 1u, uint32(table.size())}) word(mountedData, value);
		mountedData.push_back(table); mountedData.push_back(ui); mountedData.push_back(props);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("fixture", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
	}
	void testProfileUpdatesLivePreferencesAndTheirRegisteredCallbacks() {
		mountPreferences();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("p=GetPreferences()", "prefs", 200, id).status == Status::Complete);
		Telltale::ProjectOptionTestAccess::addProjectPreferences(scheduler);
		Telltale::ProjectOptionTestAccess::setMusic(scheduler, 1);
		TS_ASSERT(scheduler.startAuthored(R"lua(
			seen=0
			function Watch(key,value)
				assert(key=="Volume Music" and value==0.5 and p[key]==value)
				seen=seen+1
			end
			PropertyAddKeyCallback(p,"Volume Music","Watch")
		)lua", "watch", 400, id).status == Status::Complete);
		Telltale::PlayerProfile profile;
		profile.settings[Telltale::PlayerProfile::kMusic] = 5;
		profile.settings[Telltale::PlayerProfile::kQuality] = 7;
		TS_ASSERT(scheduler.applyProfile(profile, 400, error));
		TS_ASSERT(scheduler.applyProfile(profile, 400, error));
		TS_ASSERT(scheduler.startAuthored("assert(seen==1 and p['Render Quality']==7 and p.audio==17)",
		          "read", 200, id).status == Status::Complete);
		TS_ASSERT(scheduler.restart(error));
		TS_ASSERT(scheduler.startAuthored("assert(GetPreferences()['Volume Music']==0.5)", "check", 200, id)
		          .status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.profile().settings[Telltale::PlayerProfile::kMusic], 5);
	}

	void testRegistryIsScopedToCurrentProjectAndDisplayModesAreBounded() {
		mountPreferences();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("p=GetPreferences()", "prefs", 200, id).status == Status::Complete);
		Telltale::ProjectOptionTestAccess::addProjectPreferences(scheduler);
		const auto result = scheduler.startAuthored(R"lua(
			local project=p["Project Registry Key"]
			p["Render Quality"]=4
			RegistrySetValue(project,"Render Quality",4)
			assert(not pcall(RegistrySetValue,project,"Render Quality",-1))
			assert(not pcall(RegistrySetValue,project,"Render Quality",3))
			assert(not pcall(RegistrySetValue,project,"audio",17))
			assert(not pcall(RegistrySetValue,"other","Render Quality",4))
			assert(not pcall(RegistrySetValue,project,"Render Quality",true))
			assert(not pcall(RegistrySetValue,project,"Render Quality\000",4))
			local res=RenderGetDisplayResolutions()
			local count=0
			for _,r in res do RenderSetScreenSize(r.x,r.y) count=count+1 end
			assert(count>0)
			assert(not pcall(RenderSetScreenSize,-1,0))
			assert(not pcall(RenderSetScreenSize,"1024",768))
			assert(not pcall(RenderSetScreenSize,1024))
		)lua", "settings", 900, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.restart(error));
		TS_ASSERT(scheduler.startAuthored("assert(GetPreferences()['Render Quality']==4)", "check", 200, id).status == Status::Complete);
	}

	void testPreferenceKeyCallbacks() {
		mountPreferences();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		auto result = scheduler.startAuthored(R"lua(
			local p=GetPreferences()
			local add,clear=PropertyAddKeyCallback,PropertyClearKeyCallbacks
			local function count(...) return arg.n end
			assert(count(clear(p,'Window Size'))==0)
			assert(count(add(p,'Window Size','UI_OnScreenSize'))==0)
			local calls=0
			function Observe(key, value)
				assert(key=='audio' and value==18 and p.audio==18)
				calls=calls+1
				clear(p,key)
			end
			add(p,'audio','Observe')
			p.audio=18
			assert(p.audio==18 and calls==1)
			p.audio=19
			assert(p.audio==19 and calls==1)
			clear(p,'AUDIO')
			add(p,'WINDOW SIZE','Later')
			local fake={__ScriptObject=p.__ScriptObject}
			for _,owner in ipairs({fake,p.__ScriptObject,1,false}) do
				assert(not pcall(add,owner,'Window Size','Invalid'))
				assert(not pcall(clear,owner,'Window Size'))
			end
			for _,bad in ipairs({'',1,false,{},string.char(0),string.rep('x',4097)}) do
				assert(not pcall(clear,p,bad) and not pcall(add,p,bad,'Invalid'))
				assert(not pcall(add,p,'Window Size',bad))
			end
			assert(not pcall(clear,p) and not pcall(clear,p,'Window Size',1))
			assert(not pcall(add,p,'Window Size') and not pcall(add,p,'Window Size','Invalid',1))
		)lua", "preference callbacks", 5000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		const Common::Array<Common::String> expected = {"UI_OnScreenSize", "Later"};
		TS_ASSERT(Telltale::registeredCallbackNames(scheduler) == expected);
		scheduler.reset();
		TS_ASSERT(Telltale::registeredCallbackNames(scheduler).empty());
	}
	void testPropertyCallbacksFilterChangesAndSurviveSelfRemoval() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			local seen=0
			function Watch(k,v)
				assert(k=="bool" and v==true and p[k]==v)
				PropertyRemoveMultiKeyCallback(p,"authored.prop","Watch",false)
				seen=seen+1
			end
			function Count(k,v)
				assert(k=="bool" and v==p[k])
				seen=seen+10
			end
			assert(not pcall(PropertyAddMultiKeyCallback,p,"../bad","Watch",false))
			assert(not pcall(PropertyAddMultiKeyCallback,{},"authored","Watch",false))
			PropertyAddMultiKeyCallback(p,"authored","Watch",false)
			PropertyAddKeyCallback(p,"bool","Count")
			p.bool=false
			assert(seen==0)
			p.bool=true
			assert(seen==11)
			p.bool=false
			assert(seen==21)
			PropertyClearKeyCallbacks(p,"bool")
			p.bool=true
			assert(seen==21)
		)lua", "multi-key", 1300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testEmptyAnimOrChoreStringClearsBothNamesAndRejectsInvalidNames() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setAnimOrChore(scheduler, "Walk Animation - Eyes", "old.anm", "old.chore"));
		auto result = scheduler.startAuthored(R"lua(
			local p=AgentGetProperties('logic_hints')
			p['Walk Animation - Eyes']='walk.anm'
			p['Walk Animation - Eyes']='walk.chore'
			assert(not pcall(function() p['Walk Animation - Eyes']='not-an-animation.txt' end))
			assert(not pcall(function() p['Walk Animation - Eyes']='../bad.anm' end))
			p['Walk Animation - Eyes']=''
		)lua", "clear animation handle", 700, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::animOrChoreMatches(scheduler, "Walk Animation - Eyes", "", ""));
	}
	void testChoreOneShotsReachLuaAcrossASingleSeek() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			playCount=0
			function Play(key,value)
				assert(key=="Sound - Play")
				if pcall(ResourceGetName,value) then
					assert(ResourceGetName(value)=="tap.wav")
					playCount=playCount+1
				end
			end
			PropertyAddKeyCallback(AgentGetProperties("logic_hints"),"Sound - Play","Play")
		)lua", "register", 500, id).status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::sampleCommands(scheduler, true));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT(scheduler.startAuthored("assert(playCount==2)", "check", 100, id).status == Status::Complete);
	}

	void testOneShotKeysPreserveResetsAcrossOneFrame() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			playCount=0
			function Play(key,value)
				assert(key=="effect")
				if pcall(ResourceGetName,value) then
					assert(ResourceGetName(value)=="first.wav")
					playCount=playCount+1
				end
			end
			PropertyAddKeyCallback(p,"effect","Play")
		)lua", "register", 500, id).status == Status::Complete);
		for (const char *name : {"first.wav", "", "first.wav", "first.wav", ""})
			TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setSound(scheduler, name));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT_EQUALS(error.detail, "");
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT(scheduler.startAuthored("assert(playCount==2)", "check", 500, id).status == Status::Complete);
	}
	void testFaceChangesDoNotRestartTheBodyIdle() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::sampleFaceIdle(scheduler));
	}
	void testTimelineForwardsAllCommandEdgesAndResetsWithinOneFrame() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			trace=""
			function Changed(key,value)
				assert(key=="Script - Command" and p[key]==value)
				trace=trace..value.."/"
			end
			PropertyAddKeyCallback(p,"Script - Command","Changed")
		)lua", "register", 1000, id).status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::sampleCommands(scheduler));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT_EQUALS(error.detail, "");
		TS_ASSERT(scheduler.startAuthored("assert(trace=='first()//next()//')", "check", 100, id).status == Status::Complete);
	}
	void testTimelineNotifiesScriptOnBooleanEdge() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			calls=0
			function Changed(key,value)
				assert(key=="bool" and p[key]==value and value==(calls==0))
				calls=calls+1
				if calls==2 then PropertyClearKeyCallbacks(p,"BOOL") end
			end
			PropertyAddKeyCallback(p,"bool","Changed")
			PropertyAddMultiKeyCallback(p,"authored","Group",false)
			function Group(key,value)
				assert(key=="bool" and p[key]==value)
				group=(group or 0)+1
				if group==3 then PropertyRemoveMultiKeyCallback(p,"authored","Group",false) end
			end
		)lua", "register", 3000, id).status == Status::Complete);
		for (bool value : {false, true, true, false, true, false}) {
			TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setFlag(scheduler, value));
			TS_ASSERT(scheduler.updateWorld(1000, error));
			TS_ASSERT_EQUALS(error.detail, "");
		}
		TS_ASSERT(scheduler.startAuthored("assert(calls==2 and group==3)", "check", 500, id).status == Status::Complete);
	}
	void testGroupOnlyTimelineKeepsSoundResetsAndRejectsMismatchedTypes() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			assert(PropertyExists(p,"Handle<SoundData>") and PropertyGet(p,"bool")==false)
			PropertyAddMultiKeyCallback(p,"authored","Group",false)
			count=0
			function Group(key,value)
				assert(key=="Handle<SoundData>")
				local ok,name=pcall(ResourceGetName,value)
				assert(ok==(count==0 or count==2) and (not ok or name=="first.wav"))
				count=count+1
			end
		)lua", "register", 500, id).status == Status::Complete);
		for (const char *name : {"first.wav", "", "first.wav", "first.wav", ""})
			TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setSound(scheduler, name, "Handle<SoundData>"));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT_EQUALS(error.detail, "");
		TS_ASSERT(scheduler.startAuthored("assert(count==4)", "check", 100, id).status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setSound(scheduler, "first.wav", "bool"));
		TS_ASSERT(!scheduler.updateWorld(1000, error));
		TS_ASSERT_EQUALS(error.code, "chore.property");
		TS_ASSERT_EQUALS(error.resource, "bool");
	}
	void testGroupTimelineRetainsNameWhenSingleCallbackClearsBeforeFirstSample() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			PropertyAddMultiKeyCallback(p,"authored","Group",false)
			PropertyAddKeyCallback(p,"bool","Removed")
			PropertyClearKeyCallbacks(p,"BOOL")
			function Group(key,value)
				assert(key=="bool" and p[key]==value and value)
				count=(count or 0)+1
			end
		)lua", "register", 500, id).status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setFlag(scheduler, true));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT(scheduler.startAuthored("assert(count==1)", "check", 100, id).status == Status::Complete);
	}
	void testGroupTimelineRequiresKnownNameOnlyOnChangedValue() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			p=AgentGetProperties("logic_hints")
			PropertyAddMultiKeyCallback(p,"authored","Group",false)
			function Group(key,value)
				assert(key=="bool" and p[key]==value and value)
				count=(count or 0)+1
			end
		)lua", "register", 500, id).status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setFlag(scheduler, false));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setFlag(scheduler, true));
		TS_ASSERT(!scheduler.updateWorld(1000, error));
		TS_ASSERT_EQUALS(error.code, "chore.property");
		error.clear();
		TS_ASSERT(scheduler.startAuthored("assert(count==nil and p.bool==false)", "name", 100, id).status == Status::Complete);
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::setFlag(scheduler, true));
		TS_ASSERT(scheduler.updateWorld(1000, error));
		TS_ASSERT(scheduler.startAuthored("assert(count==1)", "check", 100, id).status == Status::Complete);
	}
	void testAgentKeyCallbacks() {
		mountScenes(false, "logic_hints", true);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('logic_hints')
			local p=a.mProps
			local add,clear=PropertyAddKeyCallback,PropertyClearKeyCallbacks
			add(p,'Absent','First')
			assert(not pcall(add,a,'Absent','Invalid'))
			assert(not pcall(clear,{__ScriptObject=p.__ScriptObject},'Absent'))
			local other=SceneGetSceneAgent(SceneFind('ui_main')).mProps
			assert(other==SceneGetSceneAgent('ui_main').mProps)
			add(other,'Absent','Other')
			clear(p,'absent')
			for i=1,255 do add(p,'Absent','Repeated') end
			assert(not pcall(add,p,'New','Excess'))
			clear(p,'Absent')
			add(p,'New','AfterClear')
		)lua", "agent callbacks", 20000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		const Common::Array<Common::String> expected = {"Other", "AfterClear"};
		TS_ASSERT(Telltale::registeredCallbackNames(scheduler) == expected);
		scheduler.reset();
		TS_ASSERT(Telltale::registeredCallbackNames(scheduler).empty());
	}

	void testGuestSaveDirectoryAndReplaceRequestStayInTheGameNamespace() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		const auto result = scheduler.startAuthored(R"lua(
			local dir = FileGetUserDirectory()
			local mask = "101_*.save"
			assert(type(dir)=="string" and FileFindFirst(mask,dir)==nil)
			assert(not FileExists("101_auto.save"))
			assert(not pcall(FileFindFirst,"*",dir))
			assert(not pcall(FileFindFirst,mask,".."))
			assert(not pcall(FileFindNext,mask))
			SaveGame("101_auto.save",false)
			assert(FileExists("101_auto.save"))
			assert(FileFindFirst(mask,dir)=="101_auto.save")
			assert(FileFindNext(mask)==nil)
			assert(not pcall(FileDelete,"101_auto.save"))
			assert(not pcall(LoadGame,"101_auto.save"))
			assert(not pcall(LoadGame,"../101_auto.save"))
			assert(not pcall(FileExists,"101_auto.save\000../"))
		)lua", "directory", 800, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		scheduler.clearSaveRequest();
		TS_ASSERT(scheduler.restart(error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local dir=FileGetUserDirectory()
			local name="101_01-19-2025_20-04-59.save"
			assert(FileExists("101_auto.save"))
			SaveGame(name,false)
			assert(FileExists(name))
			assert(not pcall(FileDelete,name))
		)lua", "manual", 200, id).status == Status::Complete);
		scheduler.clearSaveRequest();
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local old="101_01-19-2025_20-04-59.save"
			local new="101_01-19-2025_20-05-19.save"
			assert(not pcall(FileDelete,"../other.save"))
			assert(not pcall(FileDelete,new))
			FileDelete(old)
			assert(not FileExists(old) and not pcall(LoadGame,old))
			SaveGame(new,false)
			assert(not FileExists(old) and FileExists(new))
		)lua", "replace", 300, id).status == Status::Complete);
		scheduler.clearSaveRequest();
		TS_ASSERT(scheduler.startAuthored(R"lua(
			assert(not pcall(LoadGame,"101_01-19-2025_20-04-59.save"))
			LoadGame("101_01-19-2025_20-05-19.save")
			assert(not pcall(LoadGame,"101_auto.save"))
		)lua", "load", 200, id).status == Status::Complete);
	}

	void testStandaloneMenuDeletionImmediatelyUpdatesTheVirtualDirectory() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		const char *name = "101_01-19-2025_20-04-59.save";
		Telltale::ScriptSaves::Names files;
		files.push_back("101_auto.save");
		files.push_back(name);
		scheduler.setSaveFiles(files);
		auto result = scheduler.startAuthored(R"lua(
			local name="101_01-19-2025_20-04-59.save"
			local mask="101_*.save"
			FileDelete(name)
			assert(not FileExists(name) and not pcall(FileDelete,name))
			assert(FileFindFirst(mask,FileGetUserDirectory())=="101_auto.save")
			assert(FileFindNext(mask)==nil)
		)lua", "delete", 500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.scriptSaves().replace, name);
		TS_ASSERT(scheduler.saveRequest().empty());
		scheduler.clearSaveRequest();
		TS_ASSERT(scheduler.startAuthored("SaveGame('101_01-19-2025_20-05-19.save',false)", "next", 150, id).status == Status::Complete);
		TS_ASSERT(scheduler.scriptSaves().replace.empty());
		TS_ASSERT_EQUALS(scheduler.scriptSaves().files.size(), 2u);
	}

	void testMenuDateCanBeReplayedAcrossEnvironmentChanges() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		scheduler.setDate("11/22/2026 00:02:17");
		TS_ASSERT(scheduler.restart(error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			assert(os.date()=="11/22/2026 00:02:17")
			assert(not pcall(os.date,1))
		)lua", "date", 150, id).status == Status::Complete);
	}

	void testScriptSaveRequestsAreFlatAndBounded() {
		auto result = scheduler.startAuthored(R"lua(
			Print("checkpoint")
			assert(not pcall(os.date,"%x"))
			assert(not pcall(SaveGame,"../game.save",false))
			assert(not pcall(SaveGame,"file.txt",false))
			assert(not pcall(SaveGame,"ok.save","bad"))
			SaveGame("101auto.save",false)
			assert(not pcall(SaveGame,"other.save",false))
		)lua", "autosave", 550, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testDialogCameraOwnsOnlyItsOwnPush() {
		TS_ASSERT(Telltale::DialogCallbackTestAccess::returnToNavigation(scheduler));
	}

	void testDialogRestoresTemporaryVisibilityButKeepsAuthoredVisibility() {
		mountScenes(false, "logic_hints", true);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		TS_ASSERT(Telltale::DialogCallbackTestAccess::visibilityLifecycle(scheduler, true, false, false, true));
		TS_ASSERT(Telltale::DialogCallbackTestAccess::visibilityLifecycle(scheduler, false, false, false, false));
		TS_ASSERT(Telltale::DialogCallbackTestAccess::visibilityLifecycle(scheduler, true, false, true, false));
		TS_ASSERT(Telltale::DialogCallbackTestAccess::visibilityLifecycle(scheduler, true, true, false, false));
		TS_ASSERT(Telltale::DialogCallbackTestAccess::visibilityLifecycle(scheduler, true, false, false, false, false));
	}

	void testDialogCallsRequireRealHandlesAndIds() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local p=AgentGetProperties("logic_hints")
			assert(DialogGetText("ui_text","")=="")
			assert(DialogGetText(p['Handle<DialogResource>'],"")=="")
			assert(not pcall(DialogGetText,p['Handle<Chore>'],""))
			assert(not pcall(DialogGetText,{},""))
			assert(not pcall(DialogGetText,"",""))
			assert(not pcall(DialogGetText,"../ui_text",""))
			assert(not DialogIsRunning() and not DialogIsRunning(1) and not DialogIsSoloItemRunning(2))
			assert(not pcall(DialogIsRunning,"1") and not pcall(DialogWait,0))
			assert(not pcall(DialogRun,{},'item'))
			assert(type(DialogGetSoloItemUserdata)=="function")
			for _,fn in ipairs({"DialogGetNumChoices","DialogGetChoiceDispText","DialogGetChoiceFirstLine","DialogSelectChoice"}) do
				assert(type(_G[fn])=="function" and not pcall(_G[fn],1,1))
			end
			assert(not pcall(DialogRun,'../outside.dlg','talk',nil))
			assert(not pcall(DialogRun,p['Handle<Chore>'],'talk',nil))
			assert(not pcall(DialogGetSoloItemUserdata,{},'item'))
			assert(not pcall(DialogGetSoloItemUserdata,p['Handle<Chore>'],'item'))
			assert(not pcall(DialogExists,p['Handle<Chore>'],'item',true))
			assert(not pcall(DialogExists,p['Handle<DialogResource>'],'item',true))
			assert(not pcall(DialogExists,{},'item',true))
			assert(not DialogIsRunning())
			DialogStopAll()
		)lua", "dialog ids", 750, id);
		TS_ASSERT_EQUALS(result.error.detail.c_str(), "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testPreviousDialogExchangeLookupIsScopedByFileAndItem() {
		using Telltale::ScriptSchedulerTestAccess;
		TS_ASSERT_EQUALS(ScriptSchedulerTestAccess::previousDialogExchange(scheduler, "flotsam.dlg", "cs_once"), 0u);
		ScriptSchedulerTestAccess::setDialogHistory(scheduler, "flotsam.dlg", "cs_once", 171);
		TS_ASSERT_EQUALS(ScriptSchedulerTestAccess::previousDialogExchange(scheduler, "flotsam.dlg", "cs_once"), 171u);
		TS_ASSERT_EQUALS(ScriptSchedulerTestAccess::previousDialogExchange(scheduler, "flotsam.dlg", "other"), 0u);
		TS_ASSERT_EQUALS(ScriptSchedulerTestAccess::previousDialogExchange(scheduler, "other.dlg", "cs_once"), 0u);
	}

	void testSubtitleLifetimeFollowsOccurrencesAcrossOverlap() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			display=AgentFind('logic_hints')
			trace=''
			function BeginLine() trace=trace..'[' end
			function EndLine() trace=trace..']' end
			function CreateLine(i)
				trace=trace..SubtitleGetText(i)..SubtitleGetAgentName(i)
				assert(not pcall(SubtitleBindDisplayAgent,i,{}))
				SubtitleBindDisplayAgent(i,display)
			end
			function DropLine(i)
				SubtitleUnbindDisplayAgent(i,display)
				trace=trace..'-'
			end
			SubtitleSetBeginSequenceCallback('BeginLine')
			SubtitleSetEndSequenceCallback('EndLine')
			SubtitleSetCreateCallback('CreateLine')
			SubtitleSetDestroyCallback('DropLine')
			assert(not pcall(SubtitleGetText,1))
		)lua", "subtitle callbacks", 700, id);
		TS_ASSERT(result.status == Status::Complete);
		using Access = Telltale::DialogCallbackTestAccess;
		TS_ASSERT(Access::setSpeech(scheduler, 1, error));
		TS_ASSERT(Access::setSpeech(scheduler, 1, error));
		TS_ASSERT_EQUALS(scheduler.subtitlePage(2), 1u);
		TS_ASSERT(scheduler.startAuthored("TextAdvancePage(display)", "next", 200, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.subtitlePage(2), 2u);
		TS_ASSERT(Access::setSpeech(scheduler, 2, error));
		TS_ASSERT_EQUALS(scheduler.subtitlePage(2), 0u);
		TS_ASSERT(Access::setSpeech(scheduler, 1, error));
		TS_ASSERT(Access::setSpeech(scheduler, 0, error));
		auto check = scheduler.startAuthored(R"lua(
			assert(trace=='[AA-BB-AA-]')
			assert(not pcall(SubtitleGetText,3))
		)lua", "subtitle expiry", 200, id);
		TS_ASSERT_EQUALS(check.error.detail, "");
		TS_ASSERT(check.status == Status::Complete);
	}

	void testDialogBackgroundPlacesActorBeforeExchangeWithoutReapplying() {
		using Access = Telltale::DialogCallbackTestAccess;
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(Access::placeDialogActor(scheduler, error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			local p = AgentGetPos('other')
			assert(p.x == 7 and p.y == 3 and p.z == -4)
			AgentSetPos('other', {x=2,y=0,z=1})
		)lua", "placed", 300, id).status == Status::Complete);
		Access::addPlayback(scheduler);
		TS_ASSERT(Access::finish(scheduler, false, error));
		TS_ASSERT(scheduler.startAuthored("assert(AgentGetPos('other').x == 2)", "end", 150, id).status == Status::Complete);
	}

	void testDialogBlockingReleasesParentAndPreservesFinalPose() {
		using Access = Telltale::DialogCallbackTestAccess;
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto setup = scheduler.startAuthored(R"lua(
			AgentSetPos('parent',{x=9,y=1,z=5})
			AgentSetRot('parent',{x=0,y=90,z=0})
			AgentSetPos('other',{x=0,y=2,z=4})
		)lua", "staging", 500, id);
		TS_ASSERT(setup.status == Status::Complete);
		Access::addPlayback(scheduler);
		TS_ASSERT(Access::stageBlocking(scheduler, "other", "parent", error));
		TS_ASSERT(Access::stageBlocking(scheduler, "child", "other", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			assert(AgentGetParent('other')==AgentFind('parent'))
			final=AgentGetWorldPos('child')
		)lua", "blocked", 300, id).status == Status::Complete);
		TS_ASSERT(Access::finish(scheduler, false, error));
		auto check = scheduler.startAuthored(R"lua(
			assert(AgentGetParent('other')==nil)
			local p=AgentGetPos('other')
			assert(math.abs(p.x-13)<0.0001 and p.y==3 and math.abs(p.z-5)<0.0001)
			assert(math.abs(AgentGetRot('other').y-90)<0.001)
			assert(AgentGetParent('child')==AgentFind('parent'))
			p=AgentGetWorldPos('child')
			assert(math.abs(p.x-final.x)<0.0001 and math.abs(p.z-final.z)<0.0001)
		)lua", "released", 600, id);
		TSM_ASSERT(check.error.detail.c_str(), check.status == Status::Complete);
		Access::addPlayback(scheduler);
		TS_ASSERT(Access::stageBlocking(scheduler, "child", "nothing", error));
		TS_ASSERT(scheduler.startAuthored(R"lua(
			assert(AgentGetParent('child')==nil)
			rootPose=AgentGetWorldPos('child')
		)lua", "root staged", 300, id).status == Status::Complete);
		TS_ASSERT(Access::finish(scheduler, false, error));
		auto rootCheck = scheduler.startAuthored(R"lua(
			assert(AgentGetParent('child')==AgentFind('parent'))
			local p=AgentGetWorldPos('child')
			assert(math.abs(p.x-rootPose.x)<0.0001 and math.abs(p.y-rootPose.y)<0.0001 and math.abs(p.z-rootPose.z)<0.0001)
		)lua", "root restored", 400, id);
		TSM_ASSERT(rootCheck.error.detail.c_str(), rootCheck.status == Status::Complete);
		Access::addPlayback(scheduler);
		TS_ASSERT(Access::stageBlocking(scheduler, "child", "other", error));
		TS_ASSERT(scheduler.startAuthored("AgentDetach('child')", "override", 100, id).status == Status::Complete);
		TS_ASSERT(Access::finish(scheduler, true, error));
		TS_ASSERT(scheduler.startAuthored("assert(not AgentGetParent('child'))", "cancelled", 200, id).status == Status::Complete);
	}

	void testDialogJointAttachmentsKeepParentValidation() {
		using Access = Telltale::DialogCallbackTestAccess;
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		Access::addPlayback(scheduler);
		TS_ASSERT(Access::stageJointAttachment(scheduler, "child", "parent", error));
		TS_ASSERT(!Access::stageJointAttachment(scheduler, "child", "missing", error));
		TS_ASSERT_EQUALS(error.code, "dialog.playback");
		TS_ASSERT(error.detail.contains("Unknown dialog attachment parent"));
		error = Telltale::Diagnostic();
		TS_ASSERT(!Access::stageJointAttachment(scheduler, "child", "ui_cursor", error));
		TS_ASSERT_EQUALS(error.code, "dialog.playback");
		TS_ASSERT(error.detail.contains("is in another scene"));
		error = Telltale::Diagnostic();
		TS_ASSERT(!Access::stageJointAttachment(scheduler, "child", "nothing", error));
		TS_ASSERT_EQUALS(error.code, "dialog.playback");
		TS_ASSERT(error.detail.contains("Joint attachment has no parent"));
	}

	void testDialogControllerIsScopedToOnePlayback() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		Telltale::DialogCallbackTestAccess::addPlayback(scheduler);
		auto result = scheduler.startAuthored(R"lua(
			assert(not pcall(DialogGetCurPlaybackController,0))
			assert(DialogGetCurPlaybackController(2)==nil)
			local c=DialogGetCurPlaybackController(1)
			assert(c and c==DialogGetCurPlaybackController(1))
			assert(ControllerGetLength(c)==0 and not ControllerIsPlaying(c))
			ControllerSetTime(c,0)
			ControllerStop(c)
			assert(not DialogIsRunning(1) and not DialogGetCurPlaybackController(1))
		)lua", "dialog controller", 550, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testSelectionDimmerInspectsPropsAndFrameDelta() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "logic", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('logic_hints')
			assert(PropertyExists(a.mProps,'bool') and not PropertyExists(a.mProps,'missing'))
			assert(not pcall(PropertyExists,{__ScriptObject=a.mProps.__ScriptObject},'bool'))
			assert(not pcall(RenderSetSelectDimAmountAE,1.1))
			RenderSetSelectDimAmountAE(0.8)
			RenderSetAgentSelectableAE(a,true)
			ThreadKill(nil)
			Yield()
			assert(GetFrameTime()==0.25 and GetAverageFrameTime()==0.25)
			Yield()
			assert(GetFrameTime()==0.125 and GetAverageFrameTime()==0.1875)
		)lua", "dimmer", 500, id);
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(0.25f, 300).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(0.375f, 300).status == Status::Complete);
	}
	void testKeyStateUsesScummVMButtonAndKeyboardEvents() {
		auto result = scheduler.startAuthored("assert(not InputPCMouseButtonsAreSwapped() and not (InputPCIsVKeyPressed(1) or InputPCIsVKeyPressed(2) or InputPCIsVKeyPressed(87)))", "buttons", 100, id);
		TS_ASSERT(result.status == Status::Complete);
		Telltale::InputEvent press;
		press.code = 768;
		TS_ASSERT(scheduler.input(press, 500).status == Status::Complete);
		press.code = 87;
		TS_ASSERT(scheduler.input(press, 500).status == Status::Complete);
		result = scheduler.startAuthored("assert(InputPCIsVKeyPressed(1) and InputPCIsVKeyPressed(87) and not InputPCIsVKeyPressed(2))", "keys", 150, id);
		TS_ASSERT(result.status == Status::Complete);
		press.phase = 1;
		TS_ASSERT(scheduler.input(press, 500).status == Status::Complete);
		press.code = 768;
		TS_ASSERT(scheduler.input(press, 500).status == Status::Complete);
		result = scheduler.startAuthored("assert(not InputPCIsVKeyPressed(1) and not InputPCIsVKeyPressed(87) and not pcall(InputPCIsVKeyPressed,256))", "released", 150, id);
		TS_ASSERT(result.status == Status::Complete);
	}

	void testCursorWarpIsClampedAndConsumedOnceInViewportCoordinates() {
		int x = -1, y = -1;
		TS_ASSERT(!scheduler.takeCursorWarp(x, y));
		auto result = scheduler.startAuthored(R"lua(
			CursorSetAtScreenCenter()
			local center=CursorGetPos()
			assert(center.x==.5 and center.y==.5)
			CursorSetPos({x=-.5,y=2,z=0})
			local p=CursorGetPos()
			assert(p.x==0 and p.y==1 and p.z==0)
			assert(not pcall(CursorSetPos,{}))
			assert(not pcall(CursorSetPos,{x=1,y=0/0,z=0}))
			assert(not pcall(CursorSetPos,p,p))
		)lua", "warp", 700, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT(scheduler.takeCursorWarp(x, y));
		TS_ASSERT_EQUALS(x, 0);
		TS_ASSERT_EQUALS(y, 671);
		TS_ASSERT(!scheduler.takeCursorWarp(x, y));
		result = scheduler.startAuthored(R"lua(
			CursorSetPos({x=.25,y=.25,z=0})
			CursorSetPos({x=.5,y=.5,z=0})
		)lua", "center", 300, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.takeCursorWarp(x, y));
		TS_ASSERT_EQUALS(x, 512);
		TS_ASSERT_EQUALS(y, 384);
		result = scheduler.startAuthored(R"lua(
			local p=CursorGetPos()
			assert(p.x*1024==512.5 and math.abs(p.y*576-288.5)<.001)
			CursorSetPos(p)
		)lua", "warp-pixel", 300, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.takeCursorWarp(x, y));
		TS_ASSERT_EQUALS(x, 512);
		TS_ASSERT_EQUALS(y, 384);
		result = scheduler.startAuthored("CursorSetPos({x=.2,y=.4,z=0})", "warp", 200, id);
		TS_ASSERT(result.status == Status::Complete);
		scheduler.setMousePosition(10, 300);
		TS_ASSERT(!scheduler.takeCursorWarp(x, y));
	}

	void testCursorPositionIsNormalizedWithinTheGameViewport() {
		scheduler.setMousePosition(256, 528);
		auto result = scheduler.startAuthored(R"lua(
			local a=CursorGetPos()
			assert(a.x*1024==256.5 and math.abs(a.y*576-432.5)<.001 and a.z==0)
			a.x=1
			assert(CursorGetPos().x*1024==256.5 and not pcall(CursorGetPos,1))
		)lua", "cursor-position", 500, id);
		TS_ASSERT(result.status == Status::Complete);
		scheduler.setMousePosition(-50, 800);
		result = scheduler.startAuthored("local a=CursorGetPos() assert(a.x==0 and a.y==1)", "letterbox", 100, id);
		TS_ASSERT(result.status == Status::Complete);
	}

	void testInventoryCursorUsesOnlyLiveTypedTextureProperties() {
		Telltale::CursorStateTestAccess::cursorProperty(scheduler);
		auto result = scheduler.startAuthored(R"lua(
			local p=AgentFind("lever").mProps
			local k="Cursor Texture"
			assert(not pcall(CursorSet, p))
			assert(not pcall(function() p[k]=p.Cursor end))
			assert(not pcall(function() p[k]="icon.d3dtx" end))
			p[k]=p["Item - Texture"]
			CursorSet(p)
			assert(not pcall(CursorSet, {["Cursor Texture"]=p[k]}))
			assert(not pcall(CursorSet, AgentFind("lever")))
			assert(SymbolToString(k)==k and not pcall(SymbolToString,{}))
		)lua", "item-cursor", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.cursorProperties());
		TS_ASSERT(scheduler.startAuthored("CursorSet('cursor_off')", "clear-item", 100, id).status == Status::Complete);
		TS_ASSERT(!scheduler.cursorProperties());
	}

	void test_world_rollover_uses_a_live_cursor_property_handle() {
		Telltale::CursorStateTestAccess::cursorProperty(scheduler);
		auto result = scheduler.startAuthored(R"lua(
			local p = AgentFind("lever").mProps
			cursor = p.Cursor
			assert(not pcall(CursorSet,p.Other))
			assert(not pcall(CursorSet,{__ScriptObject=cursor.__ScriptObject}))
			CursorSet(cursor)
		)lua", "rollover", 600, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT(scheduler.cursorActive());
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		result = scheduler.startAuthored("CursorSet('cursor_off') assert(not pcall(CursorSet,cursor))", "stale", 200, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(!scheduler.cursorActive());
	}

	void testCursorLuaContract() {
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), nullptr);
		const auto result = scheduler.startAuthored(R"lua(
			local function count(...) return arg.n end
			assert(count(CursorHidden())==1 and CursorHidden()==false)
			assert(count(CursorSet('cursor_off'))==0 and CursorHidden()==false)
			assert(count(CursorHide(true))==0 and CursorHidden()==true)
			Yield()
			assert(count(CursorSet('cursor_on'))==0 and CursorHidden()==true)
			assert(count(CursorHide(false))==0 and CursorHidden()==false)
			assert(count(CursorHide(true))==0 and CursorHidden()==true)
		)lua", "cursor", 400, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), "cursor_off");
		TS_ASSERT(scheduler.dispatch(0, 400).status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), "cursor_on");
	}

	void testCursorRejectsInvalidCalls() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "scene", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			CursorSet('cursor_on')
			CursorHide(true)
			local function rejects(f,...)
				local ok,why=pcall(f,unpack(arg))
				assert(not ok and string.find(why,'Unsupported Cursor'))
				assert(CursorHidden()==true)
			end
			rejects(CursorSet)
			rejects(CursorSet,'cursor_off',true)
			rejects(CursorSet,1)
			rejects(CursorSet,'cursor_off\000extra')
			rejects(CursorSet,'Cursor_off')
			rejects(CursorSet,'cursor_unknown')
			rejects(CursorSet,AgentGetProperties('logic_hints')['Handle<Chore>'])
			rejects(CursorHide)
			rejects(CursorHide,false,true)
			rejects(CursorHide,0)
			rejects(CursorHide,'false')
			rejects(CursorHide,{})
			rejects(CursorHidden,false)
		)lua", "invalid cursor", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), "cursor_on");
	}

	void testCursorResetRestoresDefault() {
		TS_ASSERT(scheduler.startAuthored("CursorSet('cursor_off') CursorHide(true)", "setup cursor", 100, id).status == Status::Complete);
		scheduler.reset();
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), nullptr);
		TS_ASSERT(!Telltale::CursorStateTestAccess::hidden(scheduler));
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.startAuthored("assert(CursorHidden()==false)", "reset cursor", 100, id).status == Status::Complete);
	}

	void testCursorRespectsGuestLimits() {
		auto result = scheduler.startAuthored(R"lua(
			CursorSet('cursor_off') CursorHide(true)
			Yield()
			CursorSet('cursor_on') CursorHide(false)
			assert(CursorHidden()==false)
		)lua", "cursor without allocation headroom", 200, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status != Status::Yielded)
			return;

		const size_t previous = Telltale::constrainScheduler(scheduler, 0);
		result = scheduler.dispatch(0, 200);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), "cursor_on");

		TS_ASSERT(scheduler.startAuthored("Yield() while true do end CursorSet('cursor_off') CursorHide(true)", "cursor after loop", 200, id).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(0, 20).status == Status::BudgetExceeded);
		TS_ASSERT_EQUALS(Telltale::CursorStateTestAccess::name(scheduler), "cursor_on");
		TS_ASSERT(scheduler.startAuthored("assert(CursorHidden()==false)", "cursor after budget failure", 100, id).status == Status::Complete);
	}

	void testTriggerIntersectsActorBoundsInItsOwnFrame() {
		Telltale::ScriptScheduler::Trigger zone;
		zone.low.x = zone.low.z = -1;
		zone.high.x = zone.high.z = 1;
		zone.high.y = .25f;
		Telltale::AgentPose frame, pose;
		frame.position.y() = .03f;
		pose.position.x() = 1.24f;
		TS_ASSERT(!zone.intersects(frame, pose, nullptr));
		Telltale::PropertySet props;
		auto &low = props.entries[Telltale::Preferences::hash("Extents Min", 11)];
		low.type = Telltale::PropertyValue::kVector3;
		low.components[0] = -.3f;
		low.components[2] = -.1f;
		auto &high = props.entries[Telltale::Preferences::hash("Extents Max", 11)];
		high.type = Telltale::PropertyValue::kVector3;
		high.components[0] = .3f;
		high.components[1] = 1.75f;
		high.components[2] = .1f;
		TS_ASSERT(zone.intersects(frame, pose, &props));
		pose.rotation = Math::Quaternion::fromEuler(90, 0, 0, Math::EO_YXZ);
		TS_ASSERT(!zone.intersects(frame, pose, &props));
		frame.rotation = pose.rotation;
		pose.position = Math::Vector3d(0, 0, -1.24f);
		TS_ASSERT(zone.intersects(frame, pose, &props));
		pose.position.y() = .3f;
		TS_ASSERT(!zone.intersects(frame, pose, &props));
		pose.position = frame.position;
		TS_ASSERT(zone.intersects(frame, pose, nullptr));
	}

	void testSingleTargetTriggerCallbackReceivesOnlyTheZone() {
		mountProjection();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *body = R"(
			function Entered(...)
				assert(arg.n==1 and AgentGetName(arg[1])=="left")
			end
		)";
		TS_ASSERT(scheduler.startAuthored(body, "single target", 500, id).status == Status::Complete);
		TS_ASSERT(Telltale::PropertyHandleTestAccess::dispatchTrigger(scheduler, error));
	}

	void testTriggerCallbackCreatesAndRootsFirstAgentHandles() {
		mountProjection();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *body = R"(
			function Entered(camera, zone)
				assert(AgentGetName(camera)=="cam_ui_main")
				assert(camera.mProps["Field of View"]==10)
				assert(AgentGetName(zone)=="left" and AgentFind("left")==zone)
				Yield()
				assert(AgentGetScene(zone)==AgentGetScene(camera))
				triggered=1
			end
		)";
		TS_ASSERT(scheduler.startAuthored(body, "trigger", 500, id).status == Status::Complete);
		TS_ASSERT(Telltale::PropertyHandleTestAccess::dispatchTrigger(scheduler, error, true));
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Complete);
		float result = 0;
		TS_ASSERT(scheduler.readNumber("triggered", result));
		TS_ASSERT_EQUALS(result, 1.0f);
	}

	void testCameraPushBeforeFirstQueryPreparesOverlay() {
		mountProjection();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *body = R"(
			local camera = AgentFind("cam_UI_main")
			CameraPush(camera)
			assert(SceneGetCamera("ui_main") == camera)
			CameraPop(camera)
			assert(not pcall(CameraPush, "left"))
		)";
		auto result = scheduler.startAuthored(body, "push overlay camera", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testSceneAgentListsAndCameraHandles() {
		mountProjection();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *body = R"(
			local s = SceneFind("ui_main")
			assert(SceneGetBottomScene()==s and not pcall(SceneGetBottomScene,s))
			local active = SceneGetActiveSceneNames(true)
			assert(table.getn(active)==1 and active[1]=="ui_main")
			assert(not pcall(SceneGetActiveSceneNames,1))
			local agents, names = SceneGetAgents(s), SceneGetAgentNames(s)
			assert(table.getn(names)==3 and table.getn(agents)==3)
			for i=1,3 do assert(AgentFind(names[i])==agents[i]) end
			assert(AgentGetScene("LEFT")==s)
			assert(AgentFind("leFT")==agents[2] and AgentExists("LEFT"))
			assert(not AgentExists("left"..string.char(0)))
			local camera=SceneGetCamera(s)
			assert(camera==agents[1])
			assert(AgentGetCamera("left")==camera and AgentGetCamera(agents[2])==camera)
			assert(not pcall(AgentGetCamera,s) and not pcall(AgentGetCamera, agents[1].mProps))
			assert(not pcall(AgentGetCamera, "missing") and not pcall(AgentGetCamera))
			function CameraChanged(name) selected=name end
			SceneAddOnCameraChangeCallback(s, "CameraChanged")
			CameraSettle(camera)
			assert(not pcall(SceneGetCamera, agents[2]))
			assert(not pcall(SceneGetAgents, {}))
			assert(not pcall(SceneAddOnCameraChangeCallback, s, {}))
			assert(not pcall(CameraPush, "left"))
			assert(not pcall(CameraActivate,"left"))
			CameraActivate(camera)
			CameraPush("cam_UI_main")
			assert(SceneGetCamera(s)==camera and selected==nil)
			CameraPop("cam_ui_main")
			assert(SceneGetCamera(s)==camera)
			RenderDelay(3)
		)";
		auto result = scheduler.startAuthored(body, "camera", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testUiCameraAcceptsSuffixName() {
		mountProjection("ui_main_cam");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored("assert(AgentGetScreenPos('left').x < 0.01)",
			"camera suffix", 150, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testUiScreenProjection() {
		for (int pass = 0; pass < 2; ++pass) {
			mountProjection();
			TS_ASSERT(scheduler.startAuthored("assert(not pcall(AgentGetScreenPos,'left'))", "inactive", 200, id).status == Status::Complete);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.activateScene("ui_main", error));
			auto result = scheduler.startAuthored(R"lua(
				local get,set=AgentGetScreenPos,AgentSetWorldPosFromScreenPos
				local s=get('left')
				assert(math.abs(s.x-.00207469938)<.000001 and s.y==.5 and math.abs(s.z-45.771198)<.00001)
				assert(math.abs(get('right').x-1.000000715)<.000001)
				local n=0 for k,v in pairs(s) do n=n+1 assert(type(v)=='number') end
				assert(rawget(s,'x')==s.x and rawget(s,'y')==s.y and rawget(s,'z')==s.z)
				assert(n==3 and getmetatable(s)==nil and s~=get('left'))
				local function count(...) return arg.n end
				local expected={-5.3333425522,-2.6666734219,-.0000040014,2.6666653156,5.3333349228}
				for i=1,5 do
					s.x=(i-1)/4 assert(count(set('left',s,0))==0)
					assert(math.abs(AgentGetWorldPos('left').x-expected[i])<.000005)
					assert(math.abs(get('left').x-s.x)<.000001 and get('left').y==.5)
				end
				local rows={{.25,1.50000155},{.75,-1.50000155}}
				for i=1,2 do
					s.x=.5 s.y=rows[i][1] set('right',s,0)
					assert(math.abs(AgentGetWorldPos('right').y-rows[i][2])<.000001)
					assert(math.abs(get('right').y-s.y)<.000001)
				end
				local x=AgentGetWorldPos('left').x
				assert(not pcall(set,'left',{x='0',y=.5,z=s.z},0))
				assert(not pcall(set,'left',setmetatable({},{__index=s}),0))
				assert(not pcall(set,'left',{x=0,y=.5,z=0},0))
				assert(not pcall(set,'left',s,1) and not pcall(get,{}) and not pcall(get,'missing'))
				assert(not pcall(set,'left',{x=0/0,y=.5,z=s.z},0) and not pcall(set,'left',{x=0,y=1/0,z=s.z},0))
				assert(not pcall(set,AgentFind('left'),s,0) and not pcall(set,'left',s) and not pcall(get,'left',s))
				assert(AgentGetWorldPos('left').x==x)
				Yield() published=get('left')
			)lua", "projection", 3000, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Yielded);
			if (result.status != Status::Yielded) return;
			size_t prior = Telltale::constrainScheduler(scheduler, 0);
			auto refused = scheduler.dispatch(0, 300);
			Telltale::constrainScheduler(scheduler, prior);
			TS_ASSERT(refused.status == Status::RuntimeError);
			TS_ASSERT(scheduler.startAuthored("assert(published==nil and AgentGetScreenPos('left').x==1)", "retry", 200, id).status == Status::Complete);
			scheduler.reset();
		}
	}
	void testHandleProjectionPlacesTheUiAtTheNearPlaneOnEveryUpdate() {
		mountProjection("cam_main", "module_camera.prop", false, 0x3f800000, "module_camera.prop");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('left')
			local set=AgentSetWorldPosFromScreenPos
			set(a,{x=.25,y=.25,z=0})
			local p=AgentGetWorldPos(a)
			assert(math.abs(p.x-5.526955)<.00001 and math.abs(p.y-3.108912)<.00001 and p.z==950)
			p.z=p.z+50
			AgentSetPos(a,p)
			set(a,{x=1,y=1,z=0})
			p=AgentGetWorldPos(a)
			assert(math.abs(p.x+11.05391)<.00001 and math.abs(p.y+6.217824)<.00001 and p.z==950)
			assert(not pcall(set,a,{x=.1,y=.1,z=3}))
			set(a,{x=.25,y=.25,z=0},10)
			p=AgentGetWorldPos(a)
			assert(math.abs(p.x-0.05817847)<.00001 and math.abs(p.y-0.03272539)<.00001 and p.z==10)
			set(a,{x=.75,y=.75,z=0},20)
			p=AgentGetWorldPos(a)
			assert(math.abs(p.x+0.11635694)<.00001 and math.abs(p.y+0.06545078)<.00001 and p.z==20)
			local prior=p
			assert(not pcall(set,a,{x=.5,y=.5,z=1},10))
			assert(not pcall(set,a,{x=.5,y=.5,z=0},0/0))
			assert(not pcall(set,a,{x=.5,y=.5,z=0},"10"))
			p=AgentGetWorldPos(a) assert(p.x==prior.x and p.y==prior.y and p.z==prior.z)
			AgentAttach(a,AgentFind('right'))
			set(a,{x=.25,y=.25,z=0},10)
			p=AgentGetWorldPos(a)
			assert(math.abs(p.x-0.05817847)<.00001 and math.abs(p.y-0.03272539)<.00001 and p.z==10)
			assert(not pcall(set,a,{x=.5,y=.5,z=0}))
			assert(not pcall(set,{},{x=.5,y=.5,z=0}))
			assert(AgentGetWorldPos(a).x==p.x)
		)lua", "near plane", 1300, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testRotatedUiCameraUsesItsFullRayForFixedWorldDepth() {
		mountProjection("cam_main", "cam_ui.prop", true);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		Telltale::AgentPose camera;
		float fov = 0;
		TS_ASSERT(Telltale::ScriptSchedulerTestAccess::cameraPoseAndFov(scheduler, "cam_main", camera, fov));
		const Math::Quaternion rotation = Math::Quaternion::fromEuler(90, 180, 0, Math::EO_ZYX);
		auto expected = [&](double screenX, double screenY, double worldZ) {
			const double height = 2 * tan(fov * .75 * M_PI / 360.0);
			Math::Vector3d ray((.5 - screenX) * height * 1024 / 576, (.5 - screenY) * height, 1);
			rotation.transform(ray);
			const double scale = (worldZ - camera.position.z()) / ray.z();
			return camera.position + ray * scale;
		};
		const Math::Vector3d first = expected(.25, .25, 10);
		const Math::Vector3d second = expected(.75, .75, 20);
		const Common::String source = Common::String::format(R"lua(
			local camera=AgentFind('cam_main')
			AgentSetRot(camera,{x=0,y=180,z=90})
			local a=AgentFind('left')
			AgentSetWorldPosFromScreenPos(a,{x=.25,y=.25,z=0},10)
			local p=AgentGetWorldPos(a)
			assert(math.abs(p.x-(%.9f))<.00002, tostring(p.x))
			assert(math.abs(p.y-(%.9f))<.00002)
			assert(p.z==10)
			AgentAttach(a,AgentFind('right'))
			AgentSetWorldPosFromScreenPos(a,{x=.75,y=.75,z=0},20)
			p=AgentGetWorldPos(a)
			assert(math.abs(p.x-(%.9f))<.00002 and math.abs(p.y-(%.9f))<.00002 and p.z==20)
		)lua", first.x(), first.y(), second.x(), second.y());
		auto result = scheduler.startAuthored(source, "rotated cam ui ray", 800, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testUiProjectionRejectsUnsupportedCamera() {
		for (int i = 0; i < 5; ++i) {
			const uint32 fov[] = {0x41200000, 0x41200000, 0x41200000, 0, 1};
			mountProjection(i == 0 ? "other" : "cam_ui_main", i == 1 ? "missing.prop" : "cam_ui.prop",
			                i != 2, fov[i]);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.activateScene("ui_main", error));
			auto result = scheduler.startAuthored("assert(type(AgentGetScreenPos)=='function' and not pcall(AgentGetScreenPos,'left'))", "camera", 200, id);
			TS_ASSERT(result.status == Status::Complete);
			scheduler.reset();
		}
	}
	void testAgentGetParentUsesCanonicalSceneHandles() {
		using namespace TelltaleFixtures;
		ByteBuffer scene = sceneHeader("logic.scene");
		const uint body = scene.size();
		word(scene, 0); word(scene, 8);
		auto root = positionRecord(0, 0, false);
		appendAgent(scene, "ui_dialog_parent", nullptr, &root);
		auto child = [&](const char *name, const char *parent, bool mismatch = false) {
			auto record = positionRecord(0, Telltale::Preferences::hash(parent, strlen(parent)) + mismatch, false);
			WRITE_LE_UINT32(record.data(), 4);
			symbol(record, "String"); word(record, 1);
			word(record, 0x1e37a541); word(record, 0x42bf5bf7);
			word(record, strlen(parent));
			record.push_back(ByteBuffer((const byte *)parent, strlen(parent)));
			appendAgent(scene, name, nullptr, &record);
		};
		for (const char *name : {"ui_dialog_choice1", "ui_dialog_choice2", "ui_dialog_choice3", "ui_dialog_choice4"})
			child(name, "ui_dialog_parent");
		child("ui_dialog_arrowSelect", "ui_dialog_choice1");
		child("orphan", "ui_cursor");
		child("mismatch", "ui_dialog_parent", true);
		WRITE_LE_UINT32(scene.data() + body, scene.size() - body);
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		auto setup = scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 200, id);
		TS_ASSERT(setup.status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local get=AgentGetParent
			local function one(...) assert(arg.n==1) return arg[1] end
			for i=1,4 do
				local name='ui_dialog_choice'..i
				assert(rawequal(one(get(name)),AgentFind('ui_dialog_parent')))
				assert(rawequal(one(get(AgentFind(name))),get(name)))
			end
			local arrow=AgentFind('ui_dialog_arrowSelect')
			parent=get(arrow)
			assert(rawequal(parent,AgentFind('ui_dialog_choice1')))
			savedArrow=arrow
			local fake={__ScriptObject=arrow.__ScriptObject,mProps=arrow.mProps}
			assert(not pcall(get,fake) and not pcall(get,arrow.mProps))
			assert(not pcall(get) and not pcall(get,1) and not pcall(get,arrow,1))
			assert(not pcall(get,'missing') and not pcall(get,'orphan') and not pcall(get,'mismatch'))
			assert(get('ui_dialog_parent')==nil and not pcall(get,'ui_dialog_choice1'..string.char(0)))
		)lua", "parent", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		result = scheduler.startAuthored("collectgarbage() assert(rawequal(parent, AgentGetParent('ui_dialog_arrowSelect')))", "again", 200, id);
		TS_ASSERT(result.status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		result = scheduler.startAuthored("assert(not pcall(AgentGetParent,savedArrow) and not pcall(AgentGetParent,'ui_dialog_choice1'))", "stale", 200, id);
		TS_ASSERT(result.status == Status::Complete);
	}
	void testLocalPositionRestoreAndLifetime() {
		auto record = positionRecord(0x40000000, 0, false, 0xc0800000);
		mountScenes(false, "pin", false, nullptr, &record);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') assert(not pcall(AgentGetPos,'pin'))", "inactive", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local get,set,restore=AgentGetPos,AgentSetPos,AgentRestore
			local function count(...) return arg.n end
			a=AgentFind('pin')
			local v={x=6,y=-1,z=3}
			assert(count(set(a,v))==0)
			v.y=10
			assert(get('pin').y==-1 and AgentGetWorldPos('pin').z==3)
			AgentHide(a,true)
			a.tag=7
			assert(count(restore(a))==0 and get(a).x==2 and a.tag==7)
			set(a,v)
			assert(count(restore(a,1))==0 and a.tag==7)
			assert(count(get(a))==1)
			a.origin=get(a)
			local p=get('pin')
			assert(p~=a.origin and getmetatable(p)==nil)
			local n=0 for k in pairs(p) do n=n+1 end
			assert(n==3 and rawget(p,'x')==2 and rawget(p,'y')==0 and rawget(p,'z')==-4)
			p.y=p.y+1.5
			assert(get(a).y==0)
			set('pin',p)
			collectgarbage()
			assert(a.origin.y==0 and get(a).y==1.5)
			Yield()
			published=get(a)
		)lua", "local position", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status != Status::Yielded)
			return;
		TS_ASSERT(scheduler.isAgentHidden("pin"));
		const size_t prior = Telltale::constrainScheduler(scheduler, 0);
		result = scheduler.dispatch(0, 300);
		Telltale::constrainScheduler(scheduler, prior);
		TS_ASSERT(result.status == Status::RuntimeError);
		result = scheduler.startAuthored(R"lua(
			assert(published==nil and AgentGetPos(a).y==1.5)
			AgentRestore('pin',1)
			assert(AgentGetWorldPos('pin').y==0)
			SceneRemove('logic')
		)lua", "retry", 300, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.applySceneRemovals(error));
		result = scheduler.startAuthored(R"lua(
			for _,target in ipairs({a,a.mProps,'pin'}) do
				assert(not pcall(AgentGetPos,target))
				assert(not pcall(AgentSetPos,target,a.origin))
				assert(not pcall(AgentRestore,target,1))
			end
		)lua", "removed", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testWorldActorKeepsLocalTransformWhenItsNamedParentIsAbsent() {
		auto scene = hideScene(false, "absent");
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneOpen('logic','Start')", "open", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.realizeSceneOpen(0, error));
		auto result = scheduler.startAuthored(R"lua(
			local a = AgentFind('other')
			AgentSetPos(a, {x=-3, y=2, z=5})
			local p = AgentGetWorldPos(a)
			assert(p.x == -3 and p.y == 2 and p.z == 5)
			assert(AgentGetParent(a) == nil)
			AgentSetWorldRot(a, {x=0, y=30, z=0})
			assert(math.abs(AgentGetWorldRot(a).y - 30) < 0.001)
			AgentSetPos('parent', {x=10, y=1, z=0})
			AgentAttach(a, 'parent', true)
			assert(AgentGetPos(a).x == -13 and AgentGetWorldPos(a).x == -3)
			assert(AgentGetParent(a) == AgentFind('parent'))
		)lua", "unbound actor", 1000, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}
	void testHudTextPoseUsesLocalChainAtMissingExternalAnchorOnly() {
		using namespace TelltaleFixtures;
		Telltale::ByteBuffer scene = sceneHeader("logic.scene");
		const uint body = scene.size();
		word(scene, 0); word(scene, 4);
		Telltale::ByteBuffer root = hideInline("absent"), child = hideInline("parent");
		Telltale::ByteBuffer grandchild = hideInline("child"), other = hideInline();
		appendAgent(scene, "parent", nullptr, &root);
		appendAgent(scene, "grandchild", nullptr, &grandchild);
		appendAgent(scene, "child", nullptr, &child);
		appendAgent(scene, "other", nullptr, &other);
		WRITE_LE_UINT32(scene.data() + body, scene.size() - body);
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("AgentSetPos('parent',{x=2,y=1,z=4}); AgentSetPos('child',{x=3,y=2,z=1})", "text-pose", 200, id);
		TS_ASSERT(result.status == Status::Complete);
		Telltale::AgentPose pose;
		TS_ASSERT(!scheduler.worldPose(0, 2, pose, error));
		TS_ASSERT_EQUALS(error.code, "agent_pose.external_parent");
		TS_ASSERT(scheduler.hudTextPose(0, 2, pose, error));
		TS_ASSERT_DELTA(pose.position.x(), 5.f, .00001f);
		TS_ASSERT_DELTA(pose.position.y(), 3.f, .00001f);
		TS_ASSERT_DELTA(pose.position.z(), 5.f, .00001f);

		scheduler.reset();
		auto cycle = hideCycleScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &cycle);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(!scheduler.hudTextPose(0, 2, pose, error));
		TS_ASSERT_EQUALS(error.code, "agent_pose");
	}
	void testLateParentCreationAndLiveChangesAfterResolvingPose() {
		auto scene = hideScene(false, "late");
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneOpen('logic','Start')", "open", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.realizeSceneOpen(0, error));
		Telltale::AgentPose pose;
		TS_ASSERT(scheduler.worldPose(0, 3, pose, error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('other')
			AgentSetPos(a,{x=3,y=0,z=0})
			assert(AgentGetWorldPos(a).x==3)
			local parent=AgentCreate('late','authored.prop',{x=11,y=0,z=0},nil,'logic')
			assert(parent==AgentFind('late') and AgentGetParent(a)==parent)
			assert(AgentGetWorldPos(a).x==14)
			AgentSetPos(parent,{x=17,y=0,z=0})
			assert(AgentGetWorldPos(a).x==20)
			AgentDetach(a)
			assert(AgentGetParent(a)==nil)
			AgentSetPos(a,{x=4,y=0,z=0})
			assert(AgentGetWorldPos(a).x==4)
		)lua", "late parent", 2500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT(scheduler.worldPose(0, 3, pose, error));
		TS_ASSERT_DELTA(pose.position.x(), 4.f, .00001f);
	}

	void testSampledParentMotionDoesNotAccumulateOrAlterScriptState() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored("AgentSetPos('child',{x=1,y=2,z=3})", "offset", 200, id).status == Status::Complete);
		struct Source : Telltale::PoseSource {
			void local(uint agent, Telltale::AgentPose &pose) const override {
				if (!agent) {
					pose.rotation = Math::Quaternion(0, 1, 0, 0);
					pose.position.set(5, 0, 0);
				}
			}
			bool joint(uint, uint64, Telltale::AgentPose &) const override { return false; }
		} source;
		Telltale::AgentPose pose;
		for (int repeat = 0; repeat < 2; ++repeat) {
			TS_ASSERT(scheduler.worldPose(0, 2, pose, error, &source));
			TS_ASSERT_DELTA(pose.position.x(), 4.f, .00001f);
			TS_ASSERT_DELTA(pose.position.z(), -3.f, .00001f);
		}
		TS_ASSERT(scheduler.worldPose(0, 2, pose, error));
		TS_ASSERT_DELTA(pose.position.x(), 1.f, .00001f);
		TS_ASSERT_DELTA(pose.position.z(), 3.f, .00001f);
	}

	void testAnimatedJointAttachmentIsLocalToOneSample() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored("AgentSetPos('child',{x=1,y=2,z=3})", "offset", 200, id).status == Status::Complete);

		struct Source : Telltale::PoseSource {
			int parent = 3;
			uint64 bone = 71;
			bool attachment(uint agent, int &index, uint64 &symbol) const override {
				if (agent != 2 || parent < 0)
					return false;
				index = parent;
				symbol = bone;
				return true;
			}
			void local(uint agent, Telltale::AgentPose &pose) const override {
				if (agent == 3)
					pose.position.set(10, 0, 0);
			}
			bool joint(uint agent, uint64 symbol, Telltale::AgentPose &out) const override {
				if (agent != 3 || symbol != 71)
					return false;
				out.position.set(0, 5, 0);
				out.rotation = Math::Quaternion(0, 1, 0, 0);
				return true;
			}
		} source;
		Telltale::AgentPose pose;
		TS_ASSERT(scheduler.worldPose(0, 2, pose, error, &source));
		TS_ASSERT_DELTA(pose.position.x(), 9.f, .00001f);
		TS_ASSERT_DELTA(pose.position.y(), 7.f, .00001f);
		TS_ASSERT_DELTA(pose.position.z(), -3.f, .00001f);
		source.bone = 72;
		TS_ASSERT(!scheduler.worldPose(0, 2, pose, error, &source));
		source.bone = 0;
		TS_ASSERT(scheduler.worldPose(0, 2, pose, error, &source));
		TS_ASSERT_DELTA(pose.position.x(), 11.f, .00001f);
		source.parent = 1; // Would attach child to grandchild.
		TS_ASSERT(!scheduler.worldPose(0, 2, pose, error, &source));
		source.parent = -1;
		TS_ASSERT(scheduler.worldPose(0, 2, pose, error, &source));
		TS_ASSERT_DELTA(pose.position.x(), 1.f, .00001f);
		TS_ASSERT(scheduler.worldPose(0, 2, pose, error));
		TS_ASSERT_DELTA(pose.position.x(), 1.f, .00001f);
	}

	void testLocalHeadingAndWorldVectorRotation() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind("child")
			local function check(v,x,y,z)
				assert(math.abs(v.x-x)<1e-5 and math.abs(v.y-y)<1e-5 and math.abs(v.z-z)<1e-5)
			end
			AgentSetPos(a,{x=2,y=1,z=3})
			AgentSetRot("parent",{x=0,y=90,z=0})
			AgentSetRot(a,{x=0,y=0,z=0})
			check(AgentGetForwardVec(a),0,0,1)
			check(AgentGetRightVec("child"),-1,0,0)
			local d={x=0,y=0,z=2}
			check(AgentRotateToWorld(a,d),2,0,0)
			check(AgentRotateToLocal(a,d),-2,0,0)
			check(MathRotateAroundAxis(d,{x=0,y=1,z=0},90),2,0,0)
			check(d,0,0,2)
			PathAgentFacePos(a,{x=4,y=9,z=3})
			check(AgentGetForwardVec(a),1,0,0)
			check(AgentGetRightVec(a),0,0,1)
			check(AgentGetPos(a),2,1,3)
			assert(not pcall(AgentGetForwardVec,a.mProps))
			assert(not pcall(AgentGetRightVec,a,1))
			assert(not pcall(AgentRotateToWorld,"missing",d))
			assert(not pcall(AgentRotateToLocal,a,{}))
			assert(not pcall(MathRotateAroundAxis,d,{x=0,y=0,z=0},90))
			assert(not pcall(MathRotateAroundAxis,d,d,0/0))
			assert(not pcall(PathAgentFacePos,a,1))
			assert(not pcall(PathAgentGetWalkBoxes,a))
		)lua", "movement vectors", 2500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testProjectionUsesTheCamerasWorldPose() {
		mountProjection();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local camera=AgentGetCamera('left')
			local centre=CameraGetScreenPosFromWorldPos(camera,{x=0,y=0,z=0})
			assert(math.abs(centre.x-.5)<1e-5 and math.abs(centre.y-.5)<1e-5)
			local p=AgentGetWorldPos("left")
			local screen=CameraGetScreenPosFromWorldPos(camera,p)
			local other=AgentGetScreenPos('left')
			assert(math.abs(screen.x-other.x)<1e-5 and math.abs(screen.z-other.z)<1e-5)
			assert(not pcall(CameraGetScreenPosFromWorldPos,AgentFind("left"),p))
			assert(not pcall(CameraGetScreenPosFromWorldPos,camera,AgentGetPos(camera)))
			assert(not pcall(CameraGetScreenPosFromWorldPos,camera,nil))
		)lua", "world projection", 1500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testRotatedIndicatorKeepsTheArrowOnTheDragSide() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			AgentSetPos('child',{x=0,y=-1,z=0})
			for _,sign in ipairs({1,-1}) do
				AgentSetRot('parent',{x=0,y=180,z=sign*90})
				local p=AgentGetWorldPos('child')
				assert(math.abs(p.x-sign)<.00001 and math.abs(p.y)<.00001)
				AgentSetRot('parent',{x=0,y=180,z=sign*45})
				assert(math.abs(AgentGetRot('parent').z+sign*45)<.001)
			end
		)lua", "direction indicator", 1100, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testWorldRotationAndDetachKeepWorldPose() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('child')
			local function near(a,b) assert(math.abs(a-b)<0.0001) end
			AgentSetPos(a,{x=0,y=1,z=0})
			AgentSetRot('parent',{x=45,y=60,z=30})
			local p=AgentGetWorldPos(a)
			near(p.x,0.176777)
			near(p.y,0.918559)
			near(p.z,0.353553)
			local r=AgentGetWorldRot('child')
			near(r.x,18.43495) near(r.y,63.43496) near(r.z,14.47751)
			local f=AgentGetForwardVec('parent')
			near(f.x,0.883883) near(f.y,-0.306186) near(f.z,0.353553)
			AgentSetWorldRot(a,{x=0,y=0,z=0})
			r=AgentGetWorldRot(a)
			near(r.x,0) near(r.y,0) near(r.z,0)
			assert(math.abs(AgentGetRot(a).x)>1)
			assert(not pcall(AgentSetWorldRot,a,{x=0,y=0,z=0/0}))
			AgentDetach(a)
			assert(AgentGetParent(a)==nil)
			AgentSetPos('parent',{x=-1,y=-1,z=-1})
			local w=AgentGetWorldPos(a)
			near(w.x,p.x) near(w.y,p.y) near(w.z,p.z)
			r=AgentGetRot(a)
			near(r.x,0) near(r.y,0) near(r.z,0)
			AgentAttach(a,'parent')
			assert(AgentGetParent(a)==AgentFind('parent'))
		)lua", "rotations", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testAnglesToUsesLocalYawAndNegativeElevation() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"(
			local a=AgentFind('child')
			AgentSetRot('parent',{x=0,y=20,z=0})
			AgentSetRot(a,{x=0,y=16.527958,z=0})
			local p=AgentGetWorldPos(a)
			local function check(x,y,z,yaw,pitch)
				local h,v=AgentGetAnglesTo(a,{x=p.x+x,y=p.y+y,z=p.z+z})
				assert(math.abs(h-yaw)<0.0002 and math.abs(v-pitch)<0.0002)
			end
			check(1,0,0,53.472042,0)
			check(-1,0,0,-126.527958,0)
			check(0,0,1,-36.527958,0)
			check(0,0,-1,143.472042,0)
			check(0,1,1,-36.527958,-45)
			assert(not pcall(AgentGetAnglesTo,a,{}))
			assert(not pcall(AgentGetSelectionCenter,a,1))
		)", "angles", 1700, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testAgentAttachPreservesWorldAndMovesTheChildList() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local a,b=AgentFind('child'),AgentFind('other')
			local function zero(...) assert(arg.n==0) end
			AgentSetPos('parent',{x=3,y=4,z=5})
			AgentSetPos(a,{x=-2,y=3,z=2})
			AgentSetPos(b,{x=-4,y=7,z=6})
			zero(AgentAttach(a,b))
			assert(rawequal(AgentGetParent(a),b))
			local l,w=AgentGetPos(a),AgentGetWorldPos('child')
			assert(l.x==5 and l.y==0 and l.z==1 and w.x==1 and w.y==7 and w.z==7)
			assert(not pcall(AgentAttach,b,a) and not pcall(AgentAttach,a,a))
			assert(not pcall(AgentAttach,a.mProps,b) and not pcall(AgentAttach,b,{}))
			assert(not pcall(AgentAttach,a,'missing') and not pcall(AgentAttach,b,a,1))
			assert(not pcall(AgentAttach,a,b,false,true))
			assert(rawequal(AgentGetParent(a),b) and AgentGetParent(b)==nil)
			AgentSetPos(b,{x=3,y=4,z=5})
			assert(AgentGetWorldPos(a).x==8)
			AgentHide(b,true,true)
		)lua", "world-preserving attach", 1200, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.isAgentHidden("child"));
		result = scheduler.startAuthored(R"lua(
			AgentAttach("child","parent",false)
			assert(AgentGetPos("child").x==5)
			AgentHide(AgentFind("parent"),false,true)
		)lua", "local attach", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(!scheduler.isAgentHidden("child"));
		TS_ASSERT(scheduler.isAgentHidden("other"));
	}

	void testDisplayResolutionTablesAreFresh() {
		mountPreferences();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		auto result = scheduler.startAuthored(R"lua(
			local list = RenderGetDisplayResolutions()
			assert(table.getn(list) == 1 and list[1].x == 1024 and list[1].y == 768)
			list[1].mbWideScreen=true
			assert(RenderGetDisplayResolutions()[1].mbWideScreen==nil)
			assert(not pcall(RenderGetDisplayResolutions,1))
		)lua", "display resolutions", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testParentedWorldPositionUsesAncestors() {
		auto scene = hideScene();
		mountScenes(false, "unused", false, nullptr, nullptr, false, &scene);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('child')
			local parent=AgentGetParent(a)
			AgentSetPos(parent,{x=5,y=6,z=7})
			AgentRestore(a,1)
			local p=AgentGetPos(a)
			assert(p.x==0 and p.y==0 and p.z==0)
			AgentSetPos(a,{x=-1,y=2,z=3})
			local w=AgentGetWorldPos(a)
			assert(w.x==4 and w.y==8 and w.z==10)
			assert(not pcall(AgentGetScreenPos,'child'))
			assert(not pcall(AgentSetWorldPosFromScreenPos,'child',p,0))
			assert(AgentGetPos('child').y==2 and AgentGetWorldPos('parent').y==6)
			AgentRestore('child',1)
			assert(AgentGetPos(a).y==0 and AgentGetPos(parent).y==6)
			AgentSetWorldPos("parent",{x=1,y=2,z=3})
			AgentSetWorldRot(parent,{x=0,y=90,z=0})
			AgentSetWorldPos(a,{x=3,y=4,z=3})
			w=AgentGetWorldPos(a)
			p=AgentGetPos(a)
			assert(math.abs(w.x-3)<.001 and math.abs(w.y-4)<.001 and math.abs(w.z-3)<.001)
			assert(math.abs(p.x)<.001 and math.abs(p.y-2)<.001 and math.abs(p.z-2)<.001)
			assert(not pcall(AgentSetWorldPos,a,{x=3,y=4,z=0/0}))
			assert(rawequal(AgentGetParent(a),parent))
		)lua", "parented position", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testLocalPositionSharesScreenUpdates() {
		mountProjection();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('left')
			local s=AgentGetScreenPos('left')
			local original=AgentGetWorldPos('left').x
			s.x=.75
			AgentSetWorldPosFromScreenPos('left',s,0)
			assert(AgentGetPos(a).x==AgentGetWorldPos('left').x and AgentGetPos(a).x~=original)
			AgentSetPos(a,{x=0,y=0,z=0})
			assert(math.abs(AgentGetScreenPos('left').x-.5)<.00001)
			AgentRestore(a,1)
			assert(AgentGetWorldPos('left').x==original)
			local cam=AgentGetPos("cam_ui_main")
			local before=AgentGetScreenPos('left').x
			cam.x=cam.x+1
			AgentSetPos("cam_ui_main",cam)
			assert(AgentGetScreenPos('left').x~=before)
			AgentRestore("cam_ui_main",1)
			assert(AgentGetScreenPos('left').x==before)
		)lua", "screen and local position", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testLocalPositionRejectsInvalidCallsWithoutMutation() {
		auto record = positionRecord(0, 0, false);
		mountScenes(false, "pin", false, nullptr, &record);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local get,set,restore=AgentGetPos,AgentSetPos,AgentRestore
			local a=AgentFind('pin')
			local valid={x=1,y=2,z=3}
			set(a,{x=5,y=6,z=7})
			local fake={__ScriptObject=a.__ScriptObject,mProps=a.mProps}
			for _,target in ipairs({fake,a.mProps,{},false,1,'','unknown','pin'..string.char(0),string.rep('x',4097)}) do
				assert(not pcall(get,target) and not pcall(set,target,valid) and not pcall(restore,target,1))
			end
			assert(not pcall(get) and not pcall(get,a,1) and not pcall(get,nil))
			assert(not pcall(set,a) and not pcall(set,a,nil) and not pcall(set,a,valid,0))
			assert(not pcall(restore) and not pcall(restore,a,1,2) and not pcall(restore,a,nil))
			for _,flag in ipairs({false,true,'1',0,2,-1,1.5,0/0,1/0}) do
				assert(not pcall(restore,a,flag))
			end
			local touched=false
			local indirect=setmetatable({x=1,y=2},{__index=function() touched=true return 3 end})
			for _,v in ipairs({false,1,{},a.mProps,indirect,{x='1',y=2,z=3},{x=1,y=2},{x=0/0,y=2,z=3},
					{x=1,y=1/0,z=3},{x=1,y=2,z=-1/0}}) do
				assert(not pcall(set,a,v))
			end
			local p=get(a)
			assert(not touched and p.x==5 and p.y==6 and p.z==7)
		)lua", "invalid position", 3000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testLocalPositionRequiresCompleteAuthoredData() {
		for (int i = 0; i < 3; ++i) {
			auto record = positionRecord(i == 1 ? 0x7fc00000 : 0, 0, i == 2);
			mountScenes(false, "pin", false, nullptr, i ? &record : nullptr);
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.activateScene("logic", error));
			auto result = scheduler.startAuthored(R"lua(
				local a=AgentFind('pin')
				assert(not pcall(AgentSetPos,a,{x=1,y=2,z=3}))
				assert(not pcall(AgentRestore,'pin',1) and not pcall(AgentGetPos,a))
				assert(not pcall(AgentGetWorldPos,'pin'))
			)lua", "invalid inline position", 400, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Complete);
			scheduler.reset();
		}
	}
	void testWorldPositionValueAndLifetime() {
		for (uint32 x : {0xc0a9f573u, 0x40aaaabdu}) {
			auto record = positionRecord(x, 0, false);
			mountScenes(false, "pin", false, nullptr, &record);
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') assert(type(AgentGetWorldPos)=='function' and not pcall(AgentGetWorldPos,'pin'))", "inactive", 200, id).status == Status::Complete);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.activateScene("logic", error));
			const char *script = "local get=AgentGetWorldPos "
				"local function check(...) assert(arg.n==1) local v=arg[1] local n=0 "
				"for k in pairs(v) do n=n+1 end assert(n==3 and getmetatable(v)==nil) "
				"result=rawget(v,'x') assert(type(result)=='number' and rawget(v,'y')==0 and rawget(v,'z')==0) end "
				"assert(not pcall(AgentGetScreenPos,'pin')) local a=AgentFind('pin') local old=get('pin') old.x=99 check(get('pin')) "
				"assert(old~=get('pin') and rawequal(a.mProps,AgentGetProperties('pin'))) "
				"local weak=setmetatable({old},{__mode='v'}) old=nil collectgarbage() assert(weak[1]==nil) "
				"assert(not pcall(get) and not pcall(get,1) and not pcall(get,'pin',1) and get(a).x==result "
				"and not pcall(get,'missing') and not pcall(get,'') and not pcall(get,'pin'..string.char(0)) "
				"and not pcall(get,string.rep('x',4097))) Yield() published=get('pin')";
			auto result = scheduler.startAuthored(script, "vector", 1500, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Yielded);
			if (result.status != Status::Yielded) return;
			float actual = 0;
			TS_ASSERT(scheduler.readNumber("result", actual));
			TS_ASSERT_EQUALS(actual, x == 0xc0a9f573u ? -5.311212062835693f : 5.3333420753479f);
			size_t prior = Telltale::constrainScheduler(scheduler, 0);
			auto refused = scheduler.dispatch(0, 300);
			Telltale::constrainScheduler(scheduler, prior);
			TS_ASSERT(refused.status == Status::RuntimeError);
			TS_ASSERT(scheduler.startAuthored("assert(published==nil and AgentGetWorldPos('pin').x==result)", "retry", 200, id).status == Status::Complete);
			scheduler.reset();
		}
	}
	void testWorldPositionRejectsUnsupportedRecords() {
		for (bool unknownGroup : {false, true}) {
			auto record = positionRecord(0, unknownGroup ? 0 : 1, unknownGroup);
			mountScenes(false, "pin", false, nullptr, &record);
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.activateScene("logic", error));
			const char *source = unknownGroup ?
				"local ok,e=pcall(AgentGetWorldPos,'pin') assert(not ok and string.find(e,'scene_inline_type'))" :
				"local ok,e=pcall(AgentGetWorldPos,'pin') assert(not ok and string.find(e,'Symbol'))";
			TS_ASSERT(scheduler.startAuthored(source, "unsupported", 200, id).status == Status::Complete);
			scheduler.reset();
		}
	}
	void testActiveAgentHandleAndPropertyIdentity() {
		for (int pass = 0; pass < 2; ++pass) {
			mountScenes(false, "logic_hints", false, "authored.prop", nullptr, pass == 1);
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') assert(not pcall(AgentFind,'logic_hints'))", "setup", 200, id).status == Status::Complete);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.activateScene("logic", error));
			const char *script = "local a=AgentFind('logic_hints') local p=AgentGetProperties(a) "
				"assert(rawequal(a.mProps,p) and rawequal(p,AgentGetProperties('logic_hints'))) "
				"assert(getmetatable(a)==nil and type(a.__ScriptObject)=='userdata') "
				"local n=0 for k in pairs(a) do n=n+1 end assert(n==2) "
				"local k,v=next(p) assert(k=='__ScriptObject' and type(v)=='userdata' and next(p,k)==nil) "
				"local m=getmetatable(p) assert(type(m.__index)=='function' and type(m.__newindex)=='function') "
				"local key='Hints - Scenes Entered' assert(rawget(p,key)==nil and p[key]==17) "
				"assert(p.bool==false and p.float==0.25 and p.String=='Q') "
				"local array=p['DCArray<String>'] assert(type(array.__ScriptObject)=='userdata' and table.getn(array)==0 and p['Handle<SoundData>']==nil) "
				"assert(p.Vector3.x==0 and p.Vector3.y==0 and p.Vector3.z==0) "
				"assert(p[key..string.char(0)]==nil and p.absent==nil) "
				"p[key]=p[key]+1 assert(p['HINTS - SCENES ENTERED']==18) "
				"assert(not pcall(function() p[key]=1.5 end) and not pcall(function() p.absent=3 end)) "
				"local fake={__ScriptObject=a.__ScriptObject,mProps=p} assert(not pcall(AgentGetProperties,fake)) "
				"assert(not pcall(m.__index,fake,key) and not pcall(AgentFind,'logic_hints'..string.char(0))) "
				"a.__ScriptObject=nil a.mProps={} p.__ScriptObject=nil collectgarbage() "
				"assert(rawequal(AgentGetProperties(a),p) and rawequal(AgentFind('logic_hints'),a) and p[key]==18)";
			auto result = scheduler.startAuthored(script, "agent", 2000, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Complete);
		}
	}
	void testAgentColorIndexedReadAndWrite() {
		mountScenes(false, "logic_hints", false, "authored.prop", nullptr, false, nullptr, true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "color setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local key='Text Color'
			local first=p[key]
			assert(type(first)=='table' and getmetatable(first)==nil and rawget(p,key)==nil)
			assert(first.r==1 and first.g==0.5 and first.b==0.25 and first.a==0.0625)
			local count=0 for k,v in pairs(first) do assert(type(k)=='string' and type(v)=='number') count=count+1 end
			assert(count==4)
			first.r=99
			assert(p[key].r==1 and not rawequal(first,p[key]))
			local incoming={r=0,g=0.75,b=0.5,a=1}
			local function zero(...) assert(arg.n==0) end
			zero(getmetatable(p).__newindex(p,key,incoming))
			local current=p[key]
			assert(current.r==0 and current.g==0.75 and current.b==0.5 and current.a==1)
			assert(rawget(p,key)==nil and not rawequal(current,incoming))
			incoming.r=0.9
			assert(p[key].r==0)
			p[key]=nil
			assert(p[key].r==1 and p[key].g==0.5 and p[key].b==0.25 and p[key].a==0.0625)
			p['Hints - Scenes Entered']=18
			assert(p['Hints - Scenes Entered']==18)
		)lua";
		auto result = scheduler.startAuthored(script, "color read write", 1800, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testNumericFirstEntryInStringPropertyUsesGuestFormatting() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p=AgentGetProperties('logic_hints')
			p.String=7
			assert(type(p.String)=='string' and p.String=='7')
			p.String=p.String..','..11
			assert(p.String=='7,11')
			assert(not pcall(function() p.String={} end) and p.String=='7,11')
		)", "number to string", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testTextLineHeightUsesActiveAgentFont() {
		store.close();
		using namespace TelltaleFixtures;
		ByteBuffer scene = authoredScene("logic.scene", "text", "text.prop");
		ByteBuffer prop = preferenceMember("unused");
		prop.resize(64);
		symbol(prop, "Handle<Font>"); word(prop, 1);
		symbol(prop, "Text Font"); word(prop, 12);
		prop.push_back(ByteBuffer((const byte *)"example.font", 12));
		WRITE_LE_UINT32(prop.data() + 60, 3);
		symbol(prop, "String"); word(prop, 1);
		symbol(prop, "Text String"); word(prop, 0);
		symbol(prop, "float"); word(prop, 2);
		symbol(prop, "Text Width"); word(prop, 0x3dcccccd); // 10 unscaled pixels
		symbol(prop, "Text Kerning"); word(prop, 0x3f800000);
		WRITE_LE_UINT32(prop.data() + 56, prop.size() - 56);
		const ByteBuffer font = testFont();
		ByteBuffer table;
		word(table, 0); word(table, 3);
		record(table, "logic.scene", 0, scene.size());
		record(table, "text.prop", scene.size(), prop.size());
		record(table, "example.font", scene.size() + prop.size(), font.size());
		mountedData.clear();
		for (uint32 n : {7u, 0u, 2u, 1u, 0u, scene.size() + prop.size() + font.size(),
		                 0u, 0u, 1u, 1u, 1u, table.size()})
			word(mountedData, n);
		mountedData.push_back(table);
		mountedData.push_back(scene);
		mountedData.push_back(prop);
		mountedData.push_back(font);
		Telltale::Diagnostic error;
		TS_ASSERT(store.mount("text", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "text", 100, id).status == Status::Complete);
		if (!scheduler.activateScene("logic", error)) {
			TS_FAIL(error.detail.c_str());
			return;
		}
		const char *script = R"lua(
			a = AgentFind("text")
			assert(TextGetLineHeight(a) == 4 and TextGetLineHeight(a) == 4)
			assert(TextGetNumLines(a) == 1)
			a.mProps["Text String"]=10
			assert(a.mProps["Text String"]=="10")
			a.mProps["Text String"]="a a aa\r\na"
			assert(TextGetNumLines(a) == 3)
			a.mProps["Text Kerning"]=2
			assert(TextGetNumLines(a) == 4)
			a.mProps["Text String"]="aa\n\n"
			assert(TextGetNumLines(a) == 3)
			assert(not pcall(TextGetNumLines, a.mProps))
			assert(not pcall(TextGetNumLines, a, a))
			assert(not pcall(TextGetLineHeight, a.mProps))
			assert(not pcall(TextGetLineHeight, {mProps=a.mProps,__ScriptObject=a.__ScriptObject}))
			assert(not pcall(TextGetLineHeight, a, a))
			assert(not pcall(TextGetLineHeight, nil))
			local creditText=string.rep('c',4906)
			a.mProps['Text String']=creditText
			assert(a.mProps['Text String']==creditText)
			local oversized=string.rep('z',65537)
			assert(not pcall(function() a.mProps['Text String']=oversized end))
			assert(a.mProps['Text String']==creditText)
		)lua";
		auto result = scheduler.startAuthored(script, "metrics", 1600, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(TextGetLineHeight,a))", "stale", 100, id).status == Status::Complete);
	}

	void testExistingAgentStringWriteIsBoundedAndTransactional() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "string setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local key='String'
			assert(p[key]=='Q' and rawget(p,key)==nil)
			p[key]=''
			assert(p[key]=='' and rawget(p,key)==nil)
			local binary='A'..string.char(0)..'B'
			p[key]=binary
			assert(p[key]==binary and string.len(p[key])==3)
			local maximum=string.rep('x',4096)
			p[key]=maximum
			assert(p[key]==maximum)
			for _,bad in {false, {}, function() end, string.rep('y',4097)} do
				assert(not pcall(function() p[key]=bad end))
				assert(p[key]==maximum)
			end
			assert(not pcall(function() p.absent='missing' end))
			assert(not pcall(function() p.bool='wrong type' end))
			assert(p.bool==false and p.absent==nil and p[key]==maximum)
			local fake={__ScriptObject=p.__ScriptObject}
			assert(not pcall(getmetatable(p).__newindex,fake,key,'forged'))
			assert(p[key]==maximum)
		)lua";
		auto result = scheduler.startAuthored(script, "string write", 5000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testExistingAgentStringWriteRejectsStaleReceiver() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "string setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored("savedStringProxy=AgentGetProperties('logic_hints')", "save string", 100, id).status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		const char *script = "local p=savedStringProxy assert(not pcall(function() p.String='stale' end)) "
			"assert(not pcall(function() return p.String end)) assert(rawget(p,'String')==nil)";
		auto result = scheduler.startAuthored(script, "stale string", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testAgentColorRejectsMalformedWritesWithoutMutation() {
		mountScenes(false, "logic_hints", false, "authored.prop", nullptr, false, nullptr, true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "color setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints') local key='Text Color'
			local function reject(v)
				assert(not pcall(function() p[key]=v end))
				local c=p[key]
				assert(c.r==1 and c.g==0.5 and c.b==0.25 and c.a==0.0625 and rawget(p,key)==nil)
			end
			reject(false) reject(4) reject('0') reject({r=0,g=0,b=0})
			reject({r=0,g=0,b=0,a='0'}) reject({r=0,g=0,b=0,a=0,extra=1})
			reject({r=0,g=0,b=0,a=0,[1]=1})
			reject(setmetatable({r=0,g=0,b=0,a=0},{}))
			reject({r=0,g=0,b=0,a=1/0}) reject({r=0,g=0,b=0,a=0/0})
			reject({r=0,g=0,b=0,a=1e100})
			assert(not pcall(function() p['Hints - Scenes Entered']=nil end))
			assert(not pcall(function() p.bool={r=0,g=0,b=0,a=0} end))
			assert(p.bool==false)
			p['Hints - Scenes Entered']=18
			assert(p['Hints - Scenes Entered']==18)
		)lua";
		auto result = scheduler.startAuthored(script, "color rejected writes", 3000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testAgentColorProxyIsStaleAfterSceneRemoval() {
		mountScenes(false, "logic_hints", false, "authored.prop", nullptr, false, nullptr, true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "color setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored("savedColorProxy=AgentGetProperties('logic_hints')", "save color", 100, id).status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		const char *script = "local p=savedColorProxy local key='Text Color' "
			"assert(not pcall(function() return p[key] end)) "
			"assert(not pcall(function() p[key]={r=0,g=0,b=0,a=0} end)) "
			"assert(not pcall(function() return p['Hints - Scenes Entered'] end)) "
			"assert(not pcall(function() p['Hints - Scenes Entered']=19 end)) "
			"assert(rawget(p,key)==nil)";
		auto result = scheduler.startAuthored(script, "stale color", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testSceneDefaultsAndLocalOverridesHaveIndependentLifetimes() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			local scene=SceneFind("logic")
			local a=AgentFind("logic_hints")
			local base=SceneGetAgentSceneProps(scene,a)
			assert(rawequal(base,AgentGetSceneProperties(a)))
			assert(rawequal(base,SceneGetAgentSceneProps("logic","logic_hints")))
			assert(not rawequal(base,a.mProps) and base.bool==false)
			assert(not pcall(SceneGetAgentSceneProps,"missing",a))
			assert(not pcall(SceneGetAgentSceneProps,scene,"missing"))
			assert(not pcall(AgentGetSceneProperties,{}))
			assert(not pcall(PropertySet,{},"bool",true))
			PropertySet(a.mProps,"bool",true)
			assert(PropertyGet(base,"bool")==false and a.mProps.bool)
			PropertySet(base,"bool",true)
			base.bool=false
			assert(a.mProps.bool and not base.bool)
			PropertyRemove(a.mProps,"bool")
			assert(a.mProps.bool==false)
			base.bool=true
			assert(PropertyGet(a.mProps,"bool") and base.bool)
			a.mProps.bool=false
			assert(base.bool and not a.mProps.bool)
			PropertyRemove(a.mProps,"bool")
			assert(a.mProps.bool and base.bool)
		)lua", "scene property layers", 2500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testPropertyRemovePreservesResourceDefaultAndAbsentKey() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local function zero(...) assert(arg.n==0) end
			assert(p.bool==false and rawget(p,'bool')==nil and p.absent==nil)
			zero(PropertyRemove(p,'bool'))
			zero(PropertyRemove(p,'bool'))
			zero(PropertyRemove(p,'absent'))
			assert(p.bool==false and rawget(p,'bool')==nil and p.absent==nil)
		)lua";
		auto result = scheduler.startAuthored(script, "property remove defaults", 600, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testPropertyRemoveRestoresChangedResourceValueInference() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local key='Hints - Scenes Entered'
			p[key]=25
			assert(p[key]==25 and p.bool==false)
			PropertyRemove(p,key)
			assert(p[key]==17 and p.bool==false)
		)lua";
		auto result = scheduler.startAuthored(script, "property remove inferred restoration", 600, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testPropertyRemoveRejectsInvalidReceiverAndKey() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local key='Hints - Scenes Entered'
			p[key]=25
			local fake={__ScriptObject=p.__ScriptObject}
			for _,owner in ipairs({fake,AgentFind('logic_hints'),p.__ScriptObject,{},false}) do
				assert(not pcall(PropertyRemove,owner,key))
			end
			for _,bad in ipairs({'',1,false,{},string.char(0),'a'..string.char(0)..'b',string.rep('a',4097)}) do
				assert(not pcall(PropertyRemove,p,bad))
			end
			assert(not pcall(PropertyRemove,p))
			assert(not pcall(PropertyRemove,p,key,true))
			assert(p[key]==25 and p.bool==false)
		)lua";
		auto result = scheduler.startAuthored(script, "property remove invalid", 1200, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testNavigationCameraAimsFromItsGuideAndFollowsAtFixedDistance() {
		Telltale::AgentPose guide, actor, camera;
		Telltale::ScriptScheduler::CameraTrack track;
		guide.position = Math::Vector3d(-1, 3, 4);
		actor.position = Math::Vector3d(1, 0, 0);
		actor.rotation = Math::Quaternion::yAxis(90);
		track.offset.y = 3;
		track.offset.z = 1;
		TS_ASSERT(track.aim(guide, actor, camera));
		TS_ASSERT_DELTA(camera.position.z(), 4, .0001);
		Math::Vector3d forward(0, 0, 1);
		camera.rotation.transform(forward);
		TS_ASSERT_DELTA(forward.x(), .6, .0001);
		TS_ASSERT_DELTA(forward.z(), -.8, .0001);
		track.distance = 2.5;
		TS_ASSERT(track.aim(guide, actor, camera));
		TS_ASSERT_DELTA(camera.position.x(), .5, .0001);
		TS_ASSERT_DELTA(camera.position.y(), 3, .0001);
		TS_ASSERT_DELTA(camera.position.z(), 2, .0001);
		guide.position = Math::Vector3d(2, 3, 0);
		TS_ASSERT(!track.aim(guide, actor, camera));
		guide.position.y() = 5;
		TS_ASSERT(track.aim(guide, actor, camera));
		forward = Math::Vector3d(0, 0, 1);
		camera.rotation.transform(forward);
		TS_ASSERT_DELTA(forward.y(), -1, .0001);
		TS_ASSERT_DELTA(camera.position.y(), 5.5, .0001);
	}

	void testCameraPathUsesOnlyFixedAuthoredPoseAndFovChannels() {
		Telltale::MenuValue value;
		auto fixed = Telltale::ScriptSchedulerTestAccess::cameraPath(false);
		TS_ASSERT(fixed.constantTargetChannel("camera", 0xa1fb3b4404d8c439ULL, Telltale::MenuValue::kVector, value));
		TS_ASSERT(fixed.constantTargetChannel("camera", 0x53f29be330d2d613ULL, Telltale::MenuValue::kQuaternion, value));
		TS_ASSERT(fixed.constantTargetChannel("camera", Telltale::Preferences::hash("Field of View", 13), Telltale::MenuValue::kFloat, value));
		TS_ASSERT_EQUALS(value.components[0], 54.0f);
		TS_ASSERT(value.components[0] > 1 && value.components[0] <= 160);

		auto moving = Telltale::ScriptSchedulerTestAccess::cameraPath(true);
		TS_ASSERT(!moving.constantTargetChannel("camera", 0xa1fb3b4404d8c439ULL, Telltale::MenuValue::kVector, value));
		auto wrongFov = Telltale::ScriptSchedulerTestAccess::cameraPath(false, true);
		TS_ASSERT(!wrongFov.constantTargetChannel("camera", Telltale::Preferences::hash("Field of View", 13), Telltale::MenuValue::kFloat, value));
		auto absentFov = Telltale::ScriptSchedulerTestAccess::cameraPath(false, false, true);
		TS_ASSERT(!absentFov.constantTargetChannel("camera", Telltale::Preferences::hash("Field of View", 13), Telltale::MenuValue::kFloat, value));
		auto outOfRangeFov = Telltale::ScriptSchedulerTestAccess::cameraPath(false, false, false, true);
		TS_ASSERT(outOfRangeFov.constantTargetChannel("camera", Telltale::Preferences::hash("Field of View", 13), Telltale::MenuValue::kFloat, value));
		TS_ASSERT(!(value.components[0] > 1 && value.components[0] <= 160));
	}

	void testIndexedAgentSelectableDoesNotCrossSceneNameMatches() {
		Telltale::ScriptSchedulerTestAccess::duplicateSelectableScenes(scheduler);
		TS_ASSERT(scheduler.agentSelectable(0, 0, false));
		TS_ASSERT(!scheduler.agentSelectable(1, 0, true));
		TS_ASSERT(scheduler.agentSelectable(2, 0, true));
		TS_ASSERT(!scheduler.agentSelectable(0, 1, false));
	}

	void testWalkAnimatorCreatesALocalEyeTargetForScriptAttachments() {
		auto data = hideInline();
		mountScenes(false, "actor", false, "authored.prop", &data);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), Telltale::PropertyHandleTestAccess::prepareLookAt(scheduler, "authored.prop", error));
		const auto result = scheduler.startAuthored(R"lua(
			local marker="obj_lookAtactor"
			assert(AgentExists(marker))
			assert(rawequal(AgentGetParent(marker), AgentFind("actor")))
			local p=AgentGetPos(marker)
			assert(p.x==0 and p.y==2 and p.z==3)
			AgentSetPos("actor",{x=1,y=0,z=4})
			local w=AgentGetWorldPos(marker)
			assert(w.x==1 and w.y==2 and w.z==7)
			AgentDetach(marker)
			assert(AgentGetParent(marker)==nil)
			AgentAttach(marker, "actor")
			assert(AgentGetPos(marker).z==3)
			assert(not AgentExists("obj_lookAtobj_lookAtactor"))
		)lua", "eye marker", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testEmptyLookAtPropertiesDoNotCreateATarget() {
		auto data = hideInline();
		mountScenes(false, "actor", false, "authored.prop", &data);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), Telltale::PropertyHandleTestAccess::prepareLookAt(scheduler, "", error));
		const auto result = scheduler.startAuthored("assert(not AgentExists('obj_lookAtactor'))", "no marker", 100, id);
		TS_ASSERT(result.status == Status::Complete);
	}

	void testAuthoredEyeTargetIsPreserved() {
		auto data = hideInline();
		auto markerInline = hideInline();
		mountScenes(false, "actor", false, "authored.prop", &data);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), Telltale::PropertyHandleTestAccess::prepareLookAt(scheduler, "authored.prop", error, true, &markerInline));
		const auto result = scheduler.startAuthored(R"lua(
			assert(AgentExists('obj_lookAtactor'))
			assert(AgentGetParent('obj_lookAtactor')==nil)
		)lua", "authored eye marker", 100, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testEmptyCameraPathKeepsTheAuthoredPose() {
		using Access = Telltale::PropertyHandleTestAccess;
		Telltale::Diagnostic error;
		Access::addPathCamera(scheduler, "");
		TS_ASSERT(Access::prepareTriggers(scheduler, error));
		const auto &scene = scheduler.scenes()[0];
		TS_ASSERT_EQUALS(scene.cameras.size(), 1u);
		TS_ASSERT(scene.tracks.empty());
	}

	void testNonemptyCameraPathStillRequiresItsChore() {
		using Access = Telltale::PropertyHandleTestAccess;
		mountScenes();
		Telltale::Diagnostic error;
		Access::addPathCamera(scheduler, "missing.chore");
		TS_ASSERT(!Access::prepareTriggers(scheduler, error));
		TS_ASSERT(!error.code.empty());
	}

	void testUnnamedSurfaceTriggersBindOnlyActorsWithAnOverride() {
		using Access = Telltale::PropertyHandleTestAccess;
		Telltale::Diagnostic error;
		Access::addStepTrigger(scheduler);
		TS_ASSERT(Access::prepareTriggers(scheduler, error));
		const auto &zones = scheduler.scenes()[0].triggers;
		TS_ASSERT_EQUALS(zones.size(), 1u);
		if (zones.size() == 1) {
			TS_ASSERT_EQUALS(zones[0].agent, 1u);
			TS_ASSERT_EQUALS(zones[0].target, 0u);
			TS_ASSERT_EQUALS(zones[0].enter, "OnSurface");
			TS_ASSERT(zones[0].multipleTargets);
		}
	}

	void testLocalResourceArraysCopyByValueAndReleaseTheirOverrides() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 150, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		Telltale::PropertyHandleTestAccess::addSurface(scheduler);
		const auto result = scheduler.startAuthored(R"lua(
			local p=AgentGetProperties('logic_hints')
			local dest=p.Steps
			local src=p.Surface.Steps
			assert(ContainerGetNumElements(src)==2 and ContainerGetNumElements(dest)==1)
			assert(not pcall(ContainerClear,src) and not pcall(ContainerClear,dest))
			local old=ContainerGetElement(dest,0)
			assert(PropertyMakeLocal(p,'Steps') and not PropertyMakeLocal(p,'Steps'))
			ContainerClear(dest)
			for i=0,1 do
				local item=ContainerGetElement(src,i)
				local name=ContainerGetElementName(src,i)
				assert(name==nil)
				ContainerInsertElement(dest,item,name)
			end
			assert(not pcall(ContainerGetElementName,dest,2))
			assert(not pcall(ContainerInsertElement,dest,"bad.aud"))
			assert(not pcall(ContainerInsertElement,dest,{},nil))
			assert(not pcall(ContainerInsertElement,dest,old,"named"))
			local first=ContainerGetElement(dest,0)
			assert(ResourceGetName(old)=="deck.aud" and ResourceGetName(first)=="sand1.aud")
			ContainerRemoveElement(dest,0)
			assert(ResourceGetName(ContainerGetElement(dest,0))=="sand2.aud")
			assert(ResourceGetName(first)=="sand1.aud")
			ContainerSetElement(dest,0,old)
			assert(ResourceGetName(ContainerGetElement(dest,0))=="deck.aud")
			assert(ContainerGetNumElements(src)==2)
			PropertyRemove(p,"Steps")
			assert(not pcall(ContainerClear,dest))
			assert(PropertyMakeLocal(p,"Steps"))
			assert(ContainerGetNumElements(dest)==1 and ResourceGetName(ContainerGetElement(dest,0))=="deck.aud")
		)lua", "resource-copy", 2400, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}
	void testAgentContainersUseZeroBasedIndicesAndRetainTheirOwner() {
		mountScenes(false, "logic_hints", true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 150, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *body = R"(
			local p=AgentGetProperties('logic_hints')
			local key='DCArray<String>'
			PropertyMakeLocal(p,key)
			items=p[key]
			assert(ContainerGetNumElements(items)==0)
			ContainerInsertElement(items, 'first')
			ContainerInsertElement(items, 'last')
			assert(ContainerGetNumElements(p[key])==2)
			assert(ContainerGetElement(p[key],0)=='first' and ContainerGetElement(items,1)=='last')
			assert(ContainerGetNumElements(AgentGetProperties('ui_main.scene')[key])==0)
			ContainerSetElement(items,0,'replacement')
			ContainerRemoveElement(items,1)
			assert(ContainerGetElement(items,0)=='replacement')
			for _,i in ipairs({-1,0.25,1,1/0,0/0,'0'}) do
				assert(not pcall(ContainerGetElement, items, i))
				assert(not pcall(ContainerSetElement, items, i, 'bad'))
				assert(not pcall(ContainerRemoveElement, items, i))
			end
			assert(not pcall(ContainerInsertElement, items, {}))
			assert(not pcall(ContainerClear, {__ScriptObject=items.__ScriptObject}))
			assert(not pcall(ContainerClear, p['Handle<Chore>']))
			assert(ContainerGetNumElements(items)==1)
			ContainerClear(items)
			assert(ContainerGetNumElements(items)==0)
		)";
		auto result = scheduler.startAuthored(body, "containers", 2000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(ContainerGetNumElements,items))",
			"stale container", 100, id).status == Status::Complete);
	}
	void testPropertyMakeLocalArrayHandleAndPerAgentState() {
		mountScenes(false, "logic_hints", true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 150, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local q=AgentGetProperties('ui_main.scene')
			local key='DCArray<String>'
			local function one(...) assert(arg.n==1 and type(arg[1])=='boolean') return arg[1] end
			first=p[key] second=p[key]
			assert(type(first)=='table' and type(first.__ScriptObject)=='userdata')
			assert(type(second.__ScriptObject)=='userdata' and getmetatable(first)==nil)
			assert(not rawequal(first,second) and table.getn(first)==0 and rawget(p,key)==nil)
			assert(one(PropertyMakeLocal(p,key))==true)
			assert(one(PropertyMakeLocal(p,key))==false)
			assert(one(PropertyMakeLocal(q,key))==true)
			assert(one(PropertyMakeLocal(q,key))==false)
			assert(type(p[key].__ScriptObject)=='userdata' and rawget(p,key)==nil)
			Yield()
		)lua";
		auto result = scheduler.startAuthored(script, "make local array", 1600, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT(Telltale::PropertyHandleTestAccess::associationCount(scheduler) >= 2);
		TS_ASSERT(scheduler.dispatch(0, 1600).status == Status::Complete);
		scheduler.reset();
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "reset setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		result = scheduler.startAuthored("local p=AgentGetProperties('logic_hints') assert(PropertyMakeLocal(p,'DCArray<String>')==true)", "make local reset", 250, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testPropertyMakeLocalRejectsInvalidInputWithoutLocalization() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local p=AgentGetProperties('logic_hints')
			local key='DCArray<String>'
			local fake={__ScriptObject=p.__ScriptObject}
			for _,owner in ipairs({fake,AgentFind('logic_hints'),p.__ScriptObject,{},false}) do
				assert(not pcall(PropertyMakeLocal,owner,key))
			end
			for _,bad in ipairs({'',1,false,{},string.char(0),'a'..string.char(0)..'b',string.rep('x',4097)}) do
				assert(not pcall(PropertyMakeLocal,p,bad))
			end
			assert(not pcall(PropertyMakeLocal,p))
			assert(not pcall(PropertyMakeLocal,p,key,1))
			assert(not pcall(PropertyMakeLocal,p,'missing'))
			assert(not pcall(PropertyMakeLocal,p,'Hints - Scenes Entered'))
			assert(PropertyMakeLocal(p,key)==true and PropertyMakeLocal(p,key)==false)
		)lua";
		auto result = scheduler.startAuthored(script, "make local invalid", 1800, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testMultiplePropertyResources() {
		using namespace TelltaleFixtures;
		for (const char *mode : {"forward", "reverse", "duplicate", "missing", "malformed"}) {
			bool reverse = !strcmp(mode, "reverse");
			bool missing = !strcmp(mode, "missing");
			bool duplicate = !strcmp(mode, "duplicate");
			bool malformed = !strcmp(mode, "malformed");
			ByteBuffer scene = authoredScene("logic.scene", "logic.scene", reverse ? "b.prop" : "a.prop",
				false, nullptr, nullptr, reverse ? "a.prop" : "b.prop");
			ByteBuffer first = preferenceMember("Hints - Scenes Entered");
			ByteBuffer second = preferenceMember(duplicate ? "HINTS - SCENES ENTERED" : "episode");
			if (malformed) second[0] = 'X';
			ByteBuffer table, payload = scene;
			word(table, 0); word(table, missing ? 2 : 3);
			record(table, "logic.scene", 0, scene.size());
			record(table, "a.prop", payload.size(), first.size());
			payload.push_back(first);
			if (!missing) {
				record(table, "b.prop", payload.size(), second.size());
				payload.push_back(second);
			}
			mountedData.clear();
			for (uint32 v : {7u, 0u, 2u, 1u, 0u, payload.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
				word(mountedData, v);
			mountedData.push_back(table);
			mountedData.push_back(payload);
			Telltale::Diagnostic error;
			store.close();
			TS_ASSERT(store.mount("fixture", open(mountedData, error), error));
			TS_ASSERT(scheduler.initialize(error, &store));
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			auto result = scheduler.startAuthored("local a=AgentFind('logic.scene') local p=AgentGetProperties(a) "
				"local key='Hints - Scenes Entered' assert(rawequal(p,a.mProps) and p[key]==17 and p.episode=='OK') "
				"p[key]=18 assert(AgentGetProperties('logic.scene')[key]==18 and rawequal(a,SceneGetSceneAgent(SceneFind('logic'))))", "union", 300, id);
			if (duplicate || missing || malformed) {
				TS_ASSERT_EQUALS(result.error.code, duplicate ? "property_duplicate" : missing ? "missing_resource" : "property_format");
				TS_ASSERT_EQUALS(result.error.detail, "b.prop");
				TS_ASSERT(Telltale::PropertyHandleTestAccess::hasUnpublishedProperties(scheduler));
			} else {
				TS_ASSERT_EQUALS(result.error.detail, "");
				TS_ASSERT(result.status == Status::Complete);
			}
			scheduler.reset();
		}
	}
	void testItemTextureAndLogicState() {
		mountScenes(false, "button");
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"lua(
			local a=AgentFind('button')
			local p=AgentGetProperties(a)
			assert(PropertyGet('button','String')=='Q' and PropertyGet(p, 'String')=='Q')
			assert(PropertyGet('button','unknown')==nil and not pcall(PropertyGet, {}, 'String'))
			p["Handle<SoundData>"]='weather'
			assert(ResourceGetName(p["Handle<SoundData>"])=='weather.wav')
			assert(not pcall(function() p['Handle<SoundData>']='folder/bad' end))
			local t=p["Item - Texture"]
			assert(ResourceGetName(t)=='item.d3dtx')
			ShaderOverrideTexture(a, 'color_000.d3dtx', t)
			assert(not pcall(ShaderOverrideTexture, a, '..', t))
			assert(not pcall(ShaderOverrideTexture, a, 'color_000', '../bad'))
			assert(not pcall(ShaderOverrideTexture, a, 'color_000', p['Handle<Chore>']))
			assert(not pcall(ShaderOverrideTexture, a, 'color_000', {__ScriptObject=t.__ScriptObject}))
			local key='Hints - Dialog Repeats'
			assert(p[key]==12)
			p[key]=0
			assert(not pcall(function() p[key]=2147483648 end))
			assert(not pcall(function() p[key]=0/0 end))
			assert(p[key]==0)
			p.bool=true p.float=3.25
			assert(p.bool==true and p.float==3.25)
			assert(not pcall(function() p.bool=1 end))
			assert(not pcall(function() p.float=0/0 end))
			assert(p.bool==true and p.float==3.25)
		)lua";
		auto result = scheduler.startAuthored(script, "item", 1100, id);
		TS_ASSERT_EQUALS(scheduler.textureOverride("button", "Color_000.d3dtx"), "item.d3dtx");
		TS_ASSERT_EQUALS(scheduler.textureOverride("button", "unrelated.d3dtx"), "unrelated.d3dtx");
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testEmptyButtonTexturePropertyConversion() {
		mountScenes(false, "button");
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = "local a=AgentFind('button') local p=AgentGetProperties(a) "
			"assert(rawequal(p,a.mProps) and rawequal(p,AgentGetProperties('button'))) "
			"for _,key in ipairs({'Button - Texture Select','Button - Texture Deselect'}) do "
			"assert(p[key]==nil and a.mProps[key]==nil) end "
			"assert(p.Vector3.x==0 and p.Vector3.y==0 and p.Vector3.z==0)";
		auto result = scheduler.startAuthored(script, "button-textures", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testTextFilesAreReadOnlyFromMountedResources() {
		using namespace TelltaleFixtures;
		const char text[] = "First\r\n\nLast";
		mountedData = fixture("notes.txt", "empty.txt", 0, sizeof(text) - 1);
		mountedData.resize(mountedData.size() - 3);
		mountedData.push_back(ByteBuffer((const byte *)text, sizeof(text) - 1));
		WRITE_LE_UINT32(mountedData.data() + 20, sizeof(text) - 1);
		Telltale::Diagnostic error;
		TS_ASSERT(store.mount("text", open(mountedData, error), error));
		TS_ASSERT(scheduler.initialize(error, &store));
		const auto result = scheduler.startAuthored(R"lua(
			assert(GetTextFileContents("Notes.txt") == "First\r\n\nLast")
			assert(not pcall(GetTextFileContents, "../notes.txt"))
			assert(not pcall(GetTextFileContents, "notes.txt\000x"))
			assert(not pcall(GetTextFileContents, "absent.txt"))
			assert(not pcall(GetTextFileContents, "notes.lenc"))
			assert(not pcall(GetTextFileContents, {}))
		)lua", "text", 400, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testD3DMeshHandlesShareAcrossAgentsAndStayRooted() {
		mountMeshScenes();
		auto result = scheduler.startAuthored(
			"local up=AgentGetProperties('up') local down=AgentGetProperties('down') "
			"assert(up~=down and rawequal(up,AgentGetProperties('up'))) "
			"local a=up['D3D Mesh'] local b=down['D3D Mesh'] "
			"assert(type(a)=='table' and rawequal(a,b) and rawequal(a,up['D3D Mesh'])) "
			"local k,v=next(a) assert(k=='__ScriptObject' and type(v)=='userdata' and next(a,k)==nil) "
			"assert(getmetatable(a)==nil) local weak=setmetatable({a},{__mode='v'}) "
			"a=nil b=nil collectgarbage() assert(type(weak[1])=='table')",
			"mesh-identity", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testD3DMeshDifferentAndEmptyHandles() {
		mountMeshScenes("first.d3dmesh", "second.d3dmesh");
		auto result = scheduler.startAuthored(
			"local a=AgentGetProperties('up')['D3D Mesh'] local b=AgentGetProperties('down')['D3D Mesh'] "
			"assert(type(a)=='table' and type(b)=='table' and not rawequal(a,b))",
			"mesh-different", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		mountMeshScenes("", "second.d3dmesh");
		result = scheduler.startAuthored("assert(AgentGetProperties('up')['D3D Mesh']==nil) "
			"assert(type(AgentGetProperties('down')['D3D Mesh'])=='table')", "mesh-empty", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testD3DMeshRejectsForgedResourceName() {
		mountMeshScenes();
		TS_ASSERT(scheduler.startAuthored("assert(type(AgentGetProperties('up')['D3D Mesh'])=='table')",
			"mesh-load", 200, id).status == Status::Complete);
		Telltale::PropertyHandleTestAccess::setMeshName(scheduler, "../forged.d3dmesh");
		auto result = scheduler.startAuthored(
			"local ok,e=pcall(function() return AgentGetProperties('up')['D3D Mesh'] end) "
			"assert(not ok and string.find(e,'Invalid D3DMesh resource name')) Yield()",
			"mesh-invalid", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT_EQUALS(Telltale::PropertyHandleTestAccess::meshCount(scheduler), 1);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
	}
	void testD3DMeshInternRefusalLeavesPublishedMapIntact() {
		mountMeshScenes("first.d3dmesh", "second.d3dmesh");
		using Access = Telltale::PropertyHandleTestAccess;
		const char *script = "local up=AgentGetProperties('up') local down=AgentGetProperties('down') "
			"first=up['D3D Mesh'] Yield() second=down['D3D Mesh']";
		TS_ASSERT(scheduler.startAuthored(script, "mesh-refusal", 300, id).status == Status::Yielded);
		TS_ASSERT_EQUALS(Access::meshCount(scheduler), 1);
		const size_t previous = Access::limitForGrowth(scheduler, false);
		auto refused = scheduler.dispatch(0, 300);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(refused.status == Status::RuntimeError);
		auto retry = scheduler.startAuthored(
			"assert(second==nil) local a=AgentGetProperties('up')['D3D Mesh'] "
			"local b=AgentGetProperties('down')['D3D Mesh'] assert(rawequal(a,first) and a~=b) Yield()",
			"mesh-retry", 300, id);
		TS_ASSERT_EQUALS(retry.error.detail, "");
		TS_ASSERT(retry.status == Status::Yielded);
		TS_ASSERT_EQUALS(Access::meshCount(scheduler), 2);
		TS_ASSERT(Access::meshName(scheduler, "first.d3dmesh", "first.d3dmesh"));
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
	}
	void testD3DMeshInternResetsWithVM() {
		mountMeshScenes();
		TS_ASSERT(scheduler.startAuthored("mesh=AgentGetProperties('up')['D3D Mesh'] Yield()",
			"mesh-before-reset", 200, id).status == Status::Yielded);
		TS_ASSERT_EQUALS(Telltale::PropertyHandleTestAccess::meshCount(scheduler), 1);
		TS_ASSERT(Telltale::PropertyHandleTestAccess::meshName(scheduler, "ui_arrow.d3dmesh", "UI_Arrow.d3dmesh"));
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("assert(mesh==nil) SceneAdd('logic') Yield()", "mesh-reset", 200, id).status == Status::Yielded);
		TS_ASSERT_EQUALS(Telltale::PropertyHandleTestAccess::meshCount(scheduler), 0);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored("assert(type(AgentGetProperties('down')['D3D Mesh'])=='table') Yield()",
			"mesh-after-reset", 200, id).status == Status::Yielded);
		TS_ASSERT_EQUALS(Telltale::PropertyHandleTestAccess::meshCount(scheduler), 1);
		TS_ASSERT(Telltale::PropertyHandleTestAccess::meshName(scheduler, "ui_arrow.d3dmesh", "ui_arrow.d3dmesh"));
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
	}
	void testMappedInputReleasesCompletedCallbacksWithoutLosingYieldedTasksOrHandles() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto setup = scheduler.startAuthored(R"lua(
			SceneHide("logic",false)
			InputMapperActivate(AgentGetProperties("logic_hints")["Handle<InputMapper>"],true)
			count=0
			order=""
			function RollOn(e)
				count=count+1
				if count==1 then
					child=ThreadStart(function() Yield() order=order.."A" end)
				elseif count==2 then
					Yield()
					order=order.."B"
				end
			end
		)lua", "mapper", 500, id);
		TS_ASSERT(setup.status == Status::Complete);
		Telltale::InputEvent move;
		move.code = 800;
		for (uint i = 0; i < 5000; ++i) {
			const auto result = scheduler.input(move, 500);
			if (result.status != (i == 1 ? Status::Yielded : Status::Complete)) {
				TS_FAIL(Common::String::format("Input %u failed %s", i, result.error.code.c_str()).c_str());
				return;
			}
		}
		const auto waiting = scheduler.startAuthored(
			"assert(count==5000 and ThreadIsRunning(child)) Yield() "
			"assert(order=='AB' and not ThreadIsRunning(child))", "wait", 500, id);
		TS_ASSERT(waiting.status == Status::Yielded);
		TS_ASSERT(scheduler.isRunning(id));
		float deadline;
		TS_ASSERT(scheduler.taskDeadline(id, deadline));
		TS_ASSERT(scheduler.dispatch(1, 1000).status == Status::Complete);
		TS_ASSERT(!scheduler.isRunning(id));
		TS_ASSERT(scheduler.cancel(id, error));
		TS_ASSERT(scheduler.startAuthored(
			"ThreadKill(child) assert(not ThreadIsRunning(child))", "stale", 200, id).status == Status::Complete);
	}

	void testMappedRolloverRoutesOriginalAgentHandle() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			SceneHide("logic",false)
			target=AgentFind('logic_hints')
			count=0
			function RollOn(e)
				assert(e.type==0 and e.phase==e.type)
				assert(e.agent==target and AgentGetScene(e.agent)==SceneFind('logic'))
				assert(not AgentIsHidden(e.agent) and AgentIsUnderCursor(e.agent))
				count=count+1
			end
			function RollOff(e)
				assert(e.type==1 and e.phase==e.type)
				assert(e.agent==target and not AgentIsUnderCursor(target))
				count=count+10
			end
			map=target.mProps['Handle<InputMapper>']
			InputMapperActivate(nil,false)
			assert(not pcall(InputMapperActivate, nil,true))
			assert(not pcall(InputMapperActivate, nil,0))
			assert(not pcall(InputMapperActivate, {},true))
			assert(not pcall(InputMapperActivate, target.mProps['Handle<Chore>'],true))
			assert(not pcall(InputMapperActivate, map,1))
			assert(not InputMapperIsActive(map))
			InputMapperActivate(map,true)
			assert(InputMapperIsActive(map))
		)lua", "input setup", 700, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		float count = 0;
		TS_ASSERT(scheduler.rollover("logic_hints", 500).status == Status::Complete);
		TS_ASSERT(scheduler.rollover("logic_hints", 500).status == Status::Complete);
		TS_ASSERT(scheduler.rollover("", 500).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("count", count));
		TS_ASSERT_EQUALS(count, 11);
		TS_ASSERT(scheduler.rollover("logic_hints", 500).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored(R"lua(
			assert(CursorGetAgent()==target and not pcall(CursorGetAgent, target))
			RolloverResetStatus()
			assert(CursorGetAgent()==target)
			CursorSetPos({x=.3,y=.5,z=0})
			assert(CursorGetAgent()==nil)
		)lua", "reset", 350, id).status == Status::Complete);
		TS_ASSERT(scheduler.rollover("logic_hints", 500).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("InputMapperActivate(map,false)", "disable", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.rollover("", 500).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("count", count));
		TS_ASSERT_EQUALS(count, 13);
		TS_ASSERT(scheduler.startAuthored("InputMapperActivate('fixture.imap')", "global", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.rollover("logic_hints", 500).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("InputMapperDeactivate('fixture.imap')", "global-off", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.rollover("", 500).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("count", count));
		TS_ASSERT_EQUALS(count, 14);
	}
	void testLoadedPropertyHandleAndActiveGlobalMembership() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(Telltale::PropertyHandleTestAccess::addInlineOnlyAgent(scheduler, "logic", "inline_only"));
		TS_ASSERT(Telltale::PropertyHandleTestAccess::addInlineOnlyAgent(scheduler, "logic", "malformed_inline", true));
		auto result = scheduler.startAuthored(R"lua(
			local a=AgentFind('logic_hints')
			local prop=Load('Authored.prop')
			assert(type(prop.__ScriptObject)=='userdata')
			assert(PropertyHasGlobal(a.mProps,prop))
			assert(PropertyHasGlobal(a.mProps, 'AUTHORED.prop'))
			assert(PropertyHasGlobal(a.mProps, 'Authored'))
			assert(not pcall(PropertyHasGlobal, a.mProps, '../authored'))
			assert(not pcall(PropertyHasGlobal, a.mProps, 'authored.dlg'))
			assert(not PropertyHasGlobal(a.mProps, 'other.prop'))
			assert(not pcall(PropertyHasGlobal, a.mProps, '../authored.prop'))
			assert(PropertyHasGlobal(a.mProps,Load('authored.PROP')))
			assert(not pcall(PropertyHasGlobal,a,prop))
			assert(not pcall(PropertyHasGlobal,a.mProps,{__ScriptObject=prop.__ScriptObject}))
			assert(not pcall(Load,'missing.prop') and not pcall(Load,'../authored.prop'))
			assert(not pcall(Load,string.char(250)..'.prop'))
			saved=a.mProps savedProp=prop
		)lua", "loaded global", 600, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		result = scheduler.startAuthored(R"lua(
			local inline=AgentFind('inline_only')
			assert(not PropertyHasGlobal(inline.mProps, 'authored.prop'))
			assert(PropertyExists(inline.mProps, 'Fixture Property'))
		)lua", "inline-only property lookup", 350, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(Telltale::PropertyHandleTestAccess::malformedInlineRejected());
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(PropertyHasGlobal,saved,savedProp))", "stale", 150, id).status == Status::Complete);
	}
	void testResourceLoadShape() {
		TS_ASSERT(scheduler.startAuthored("assert(Load==nil)", "bare", 100, id).status == Status::Complete);
		mountChores();
		const char *source = "handles={} fake={} local function one(...) assert(arg.n==1) return arg[1] end "
			"for i,n in ipairs({'UI_OVERLAY_FADEIN.CHORE','ui_overlay_fadeOut.chore',"
			"'ui_inventory_rollReveal_on.chore','ui_inventory_rollReveal_off.chore'}) do "
			"local h=one(Load(n)) local k,v=next(h) assert(type(h)=='table' and k=='__ScriptObject' and "
			"type(v)=='userdata' and h[k]==v and rawget(h,k)==v and next(h,k)==nil and getmetatable(h)==nil) "
			"for _,old in ipairs(handles) do assert(old~=h) end handles[i]=h fake[k]=v h[k]=false end "
			"collectgarbage() Yield() local w=setmetatable({handles[1]},{__mode='v'}) handles=nil "
			"collectgarbage() assert(w[1]==nil) Yield()";
		auto result = scheduler.startAuthored(source, "load-shape", 2000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status != Status::Yielded)
			return;
		using Access = Telltale::PropertyHandleTestAccess;
		for (int i = 0; i < 4; ++i)
			TS_ASSERT(Access::choreRecordMatches(scheduler, i + 1, choreName(i)));
		TS_ASSERT(Access::choreRecordMatches(scheduler, 0, nullptr));
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Yielded);
		TS_ASSERT_EQUALS(Access::associationCount(scheduler, true), 0);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error, &store));
		TS_ASSERT(scheduler.startAuthored("assert(handles==nil and type(Load('ui_overlay_fadeIn.chore'))=='table')",
			"reset", 200, id).status == Status::Complete);
	}
	void testPreloadChecksTheMemberWithoutPublishingALuaHandle() {
		mountChores();
		const auto result = scheduler.startAuthored(R"lua(
			local function none(...) assert(arg.n==0) end
			none(PreLoad("ui_overlay_fadeIn.chore"))
			assert(not pcall(PreLoad,"../ui_overlay_fadeIn.chore"))
			assert(not pcall(PreLoad,"wrong.chore"))
			assert(not pcall(PreLoad,"nonexistent.chore"))
			assert(not pcall(GarbageCollect,1))
			GarbageCollect()
			assert(type(Load("ui_overlay_fadeIn.chore"))=="table")
		)lua", "preload chore", 900, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testPopulatedChoreLoadMapRefusal() {
		using Access = Telltale::PropertyHandleTestAccess;
		bool succeeded = false;
		for (size_t room = 0; room <= 4096 && !succeeded; room += 16) {
			mountChores();
			const char *script = "handles={Load('ui_overlay_fadeIn.chore'),false} "
				"local function add() handles[2]=Load('ui_overlay_fadeOut.chore') end "
				"collectgarbage() Yield() local ok=pcall(add) Yield() "
				"if not ok then assert(handles[2]==false) add() end Yield()";
			auto setup = scheduler.startAuthored(script, "load-refusal", 500, id);
			TS_ASSERT(setup.status == Status::Yielded);
			if (setup.status != Status::Yielded)
				return;
			const size_t previous = Access::limitHeadroom(scheduler, room);
			auto attempt = scheduler.dispatch(0, 500);
			Telltale::constrainScheduler(scheduler, previous);
			TS_ASSERT(attempt.status == Status::Yielded);
			if (attempt.status != Status::Yielded)
				return;
			succeeded = Access::choreRecordMatches(scheduler, 2, choreName(1));
			TS_ASSERT_EQUALS(Access::associationCount(scheduler, true), succeeded ? 2 : 1);
			TS_ASSERT(Access::choreRecordMatches(scheduler, 1, choreName(0)));
			TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Yielded);
			TS_ASSERT(Access::choreRecordMatches(scheduler, 2, choreName(1)));
			TS_ASSERT(Access::choreRecordMatches(scheduler, 1, choreName(0)));
			TS_ASSERT(room || !succeeded);
		}
		TS_ASSERT(succeeded);
	}
	void testResourceLoadErrors() {
		mountChores();
		const char *source = "assert(type(Load)=='function') local function bad(...) "
			"local ok,err=pcall(Load,unpack(arg,1,arg.n)) assert(not ok and type(err)=='string') end "
			"bad() bad(nil) bad(1) bad({}) bad('ui_overlay_fadeIn.chore',1) bad('') bad('.chore') "
			"bad('../a.chore') bad('a'..string.char(0)..'.chore') bad(string.rep('x',250)..'.chore') "
			"bad('file.prop') bad('missing.chore') bad('wrong.chore')";
		auto result = scheduler.startAuthored(source, "load-errors", 2000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testUIPropertyHandleShapeAndRetry() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *setup = "p=AgentGetProperties('logic_hints') assert(p.bool==false) "
			"local key='Handle<Chore>' Yield() published=p[key]";
		TS_ASSERT(scheduler.startAuthored(setup, "handle-setup", 300, id).status == Status::Yielded);
		size_t previous = Telltale::constrainScheduler(scheduler, 0);
		auto refused = scheduler.dispatch(0, 300);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(refused.status == Status::RuntimeError);
		const char *retry = "assert(published==nil and rawequal(p,AgentGetProperties('logic_hints'))) "
			"handles={} fake={} for i,key in ipairs({'Handle<Chore>','Handle<InputMapper>','Handle<WalkBoxes>','Handle<DialogResource>'}) do "
			"assert(rawget(p,key)==nil and p['empty'..key]==nil) local h=p[key] handles[i]=h "
			"local k,v=next(h) assert(k=='__ScriptObject' and type(v)=='userdata' and next(h,k)==nil) "
			"assert(getmetatable(h)==nil) fake.__ScriptObject=v h.__ScriptObject=false end collectgarbage() "
			"assert(handles[1]~=handles[2] and handles[2]~=handles[3]) Yield() "
			"local weak=setmetatable({h=handles[1]},{__mode='v'}) handles=nil collectgarbage() assert(weak.h==nil)";
		auto result = scheduler.startAuthored(retry, "handle-retry", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status != Status::Yielded)
			return;
		using Value = Telltale::PropertyValue;
		const Value::Type types[] = {Value::kChoreHandle, Value::kInputMapperHandle, Value::kWalkBoxesHandle, Value::kDialogResourceHandle};
		const char *names[] = {"fixture.chore", "fixture.imap", "fixture.wbox", "fixture.dlg"};
		for (uint i = 0; i < ARRAYSIZE(types); ++i) {
			const auto *value = Telltale::PropertyHandleTestAccess::lookup(scheduler, i + 1);
			TS_ASSERT(value);
			if (value) {
				TS_ASSERT_EQUALS(value->type, types[i]);
				TS_ASSERT_EQUALS(value->string, names[i]);
			}
		}
		TS_ASSERT(!Telltale::PropertyHandleTestAccess::lookup(scheduler, 0));
		TS_ASSERT(scheduler.dispatch(0, 1000).status == Status::Complete);
	}
	void testPopulatedUIHandleMapGrowthRefusal() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *body = "local p=AgentGetProperties('logic_hints') local key='Handle<InputMapper>' "
			"handles={p['Handle<Chore>']} local function add() handles[2]=p[key] end "
			"collectgarbage() Yield() "
			"for i=1,2 do local ok=pcall(add) Yield() assert(not ok and handles[2]==nil) end add() Yield() "
			"local w=setmetatable({handles[1],handles[2]},{__mode='v'}) handles=nil collectgarbage() assert(next(w)==nil)";
		// Populate the first two-node hash with exactly one live key.
		TS_ASSERT(scheduler.startAuthored(body, "map-growth", 1000, id).status == Status::Yielded);
		using Access = Telltale::PropertyHandleTestAccess;
		TS_ASSERT_EQUALS(Access::associationCount(scheduler), 1);
		for (bool allowCopy : {false, true}) {
			// First allow only the visible handle, then also the populated staging map.
			const size_t limit = Access::limitForGrowth(scheduler, allowCopy);
			auto refused = scheduler.dispatch(0, 500);
			Telltale::constrainScheduler(scheduler, limit);
			TS_ASSERT(refused.status == Status::Yielded);
			if (refused.status != Status::Yielded)
				return;
			const int live = Access::associationCount(scheduler);
			TS_ASSERT_EQUALS(live, 1);
			if (live != 1)
				return;
		}
		const auto *original = Access::lookup(scheduler, 1);
		TS_ASSERT(original && original->string == "fixture.chore");
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Yielded);
		TS_ASSERT_EQUALS(Access::lookup(scheduler, 1), original);
		const auto *added = Access::lookup(scheduler, 2);
		TS_ASSERT(added && added->string == "fixture.imap");
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Complete);
	}

	void testLiveSceneDispatcherActivatesThenCallsOnce() {
		mountScenes();
		Telltale::Diagnostic error;
		Telltale::SceneDispatcher dispatcher;
		auto result = scheduler.startAuthored(R"lua(
			count = 0
			function first()
				assert(AgentExists("ui_cursor"))
				count = count + 1
				Yield()
				SceneRemove("logic")
			end
			function second() count = count + 10 end
			SceneAdd("logic", "first")
			SceneAdd("ui_main", "second")
		)lua", "entries", 500, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		TS_ASSERT_EQUALS(error.detail, "");
		float count;
		TS_ASSERT(scheduler.readNumber("count", count));
		TS_ASSERT_EQUALS(count, 11);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		TS_ASSERT(scheduler.dispatch(0.1f, 500).status == Status::Complete);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		TS_ASSERT(scheduler.readNumber("count", count));
		TS_ASSERT_EQUALS(count, 11);
		if (scheduler.scenes().size() == 2) {
			TS_ASSERT(!scheduler.scenes()[0].active);
			TS_ASSERT(scheduler.scenes()[1].active);
		}
	}

	void test_scene_requested_by_callback_is_ready_after_one_yield_and_can_reopen() {
		mountScenes();
		Telltale::Diagnostic error;
		Telltale::SceneDispatcher dispatcher;
		auto result = scheduler.startAuthored(R"lua(
			function first()
				SceneAdd('ui_main')
				Yield()
				oldScene = SceneFind('ui_main')
				oldCursor = AgentFind('ui_cursor')
				SceneRemove('ui_main')
			end
			SceneAdd('logic','first')
		)lua", "add in callback", 600, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		TS_ASSERT(dispatcher.activatePending(scheduler, error));
		result = scheduler.dispatch(.1f, 500);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		TS_ASSERT(scheduler.startAuthored("SceneAdd('ui_main')", "reopen", 300, id).status == Status::Complete);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		result = scheduler.startAuthored(R"lua(
			assert(SceneFind('ui_main') ~= oldScene and AgentFind('ui_cursor') ~= oldCursor)
			assert(not pcall(SceneIsHidden,oldScene))
			assert(not pcall(AgentGetProperties,oldCursor))
			SceneRemove('ui_main')
		)lua", "new handles", 600, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
		TS_ASSERT(dispatcher.flush(scheduler, error));
		TS_ASSERT(!scheduler.scenes().back().active);
	}

	void testLiveSceneDispatcherPropagatesCallbackFailures() {
		mountScenes();
		Telltale::Diagnostic error;
		Telltale::SceneDispatcher dispatcher;
		TS_ASSERT(scheduler.startAuthored("function bad() error('unhandled') end SceneAdd('logic','bad')",
		                                  "entries", 500, id).status == Status::Complete);
		TS_ASSERT(!dispatcher.flush(scheduler, error));
		TS_ASSERT(error.detail.contains("unhandled"));
	}

	void testLegalChoreWaitUsesCheckedDurationAndZeroReturnValues() {
		mountLegalChore();
		const auto started = scheduler.startAuthored(
			"function count(...) return arg.n end before=GetTotalTime() "
			"after=count(ChorePlayAndWait('ui_legal')) resumed=GetTotalTime()",
			"legal-wait", 500, id);
		TS_ASSERT(started.status == Status::Yielded);
		float deadline = -1;
		TS_ASSERT(scheduler.taskDeadline(id, deadline));
		TS_ASSERT_DELTA(deadline, 7.090710163116455f, 0.000001f);
		float elapsed = -1;
		TS_ASSERT(!scheduler.choreTime("unrelated", elapsed));
		TS_ASSERT(scheduler.choreTime("ui_legal", elapsed));
		TS_ASSERT_EQUALS(elapsed, 0);
		TS_ASSERT(scheduler.dispatch(7.0f, 500).status == Status::Yielded);
		TS_ASSERT(scheduler.choreTime("ui_legal", elapsed));
		TS_ASSERT_EQUALS(elapsed, 7);
		float value = -1;
		TS_ASSERT(!scheduler.readNumber("after", value));
		TS_ASSERT(scheduler.dispatch(deadline, 500).status == Status::Complete);
		TS_ASSERT(!scheduler.choreTime("ui_legal", elapsed));
		TS_ASSERT(scheduler.readNumber("after", value));
		TS_ASSERT_EQUALS(value, 0);
		TS_ASSERT(scheduler.readNumber("resumed", value));
		TS_ASSERT_EQUALS(value, deadline);
		TS_ASSERT(!scheduler.taskDeadline(id, value));
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}
	void testLegalChoreWaitRejectsInvalidCallsAndResources() {
		mountLegalChore();
		const auto result = scheduler.startAuthored(
			"assert(not pcall(ChorePlayAndWait)) "
			"assert(not pcall(ChorePlayAndWait,7)) "
			"assert(not pcall(ChorePlayAndWait,'ui_legal','extra')) "
			"assert(not pcall(ChorePlayAndWait,'fixture')) "
			"assert(not pcall(ChorePlayAndWait,'UI_LEGAL.CHORE'))",
			"legal-invalid", 800, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}
	void testLegalChoreWaitRejectsMissingAndMalformedMembers() {
		for (int form = 0; form < 3; ++form) {
			Telltale::Diagnostic error;
			scheduler.reset(); store.close();
			if (form != 0) mountLegalChore(form == 1 ? 0x7f800000 : 0x40e2e719, form == 2);
			else TS_ASSERT(scheduler.initialize(error, &store));
			auto result = scheduler.startAuthored("ChorePlayAndWait('ui_legal')", "legal-resource", 500, id);
			TS_ASSERT(result.status == Status::RuntimeError);
			TS_ASSERT(!result.error.detail.empty());
			TS_ASSERT(!scheduler.isRunning(id));
		}
	}
	void testLegalChoreWaitCancellationAndResetClearDeadline() {
		mountLegalChore();
		TS_ASSERT(scheduler.startAuthored("ChorePlayAndWait('ui_legal') error('late')", "legal-cancel", 500, id).status == Status::Yielded);
		float deadline = -1;
		TS_ASSERT(scheduler.taskDeadline(id, deadline));
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.cancel(id, error));
		TS_ASSERT(!scheduler.taskDeadline(id, deadline));
		TS_ASSERT(!scheduler.choreTime("ui_legal", deadline));
		TS_ASSERT(scheduler.dispatch(10, 500).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("ChorePlayAndWait('ui_legal')", "legal-reset", 500, id).status == Status::Yielded);
		const uint32 old = id;
		TS_ASSERT(scheduler.taskDeadline(id, deadline));
		scheduler.reset();
		TS_ASSERT(!scheduler.taskDeadline(old, deadline));
	}
	void testLegalChoreWaitAbsentFromNoResourceScheduler() {
		const auto result = scheduler.startAuthored("assert(ChorePlayAndWait==nil)", "no-resource", 100, id);
		TS_ASSERT(result.status == Status::Complete);
	}
	void testEmptyLayoutUsesItsOwningAgentForThePlaybackClock() {
		mountScenes();
		mountPlayableChore(0x3f800000, true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p = AgentGetProperties('logic_hints')
			local c = ChorePlay(p['Handle<Chore>'])
			assert(ControllerGetLength(c) == 1 and ControllerIsPlaying(c))
			ControllerWait(c)
			assert(not ControllerIsPlaying(c))
		)", "empty layout", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(.5f, 300).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(1, 300).status == Status::Complete);
	}

	void testCompletedControllerHoldsOnlyLatestPosePerActorAndAnimation() {
		using namespace Telltale;
		ScriptScheduler held;
		ScriptSchedulerTestAccess::addHeldController(held, 7, 19, "wheelA.anm", .4f, false, false, 100);
		ScriptSchedulerTestAccess::addHeldController(held, 7, 19, "wheelB.anm", .4f, false, false, 101);
		ScriptSchedulerTestAccess::addHeldController(held, 7, 19, "wheelA.anm", .4f, false, true, 102);
		auto motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 2u);
		TS_ASSERT_EQUALS(motions[0].timeline->heldAnimation()->reference, "wheelB.anm");
		TS_ASSERT_EQUALS(motions[1].timeline->heldAnimation()->reference, "wheelA.anm");
		TS_ASSERT_EQUALS(motions[1].priority, 102);

		ScriptSchedulerTestAccess::addHeldController(held, 7, 19, "wheelA.anm", .4f, true, false, 103);
		motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		TS_ASSERT_EQUALS(motions[0].timeline->heldAnimation()->reference, "wheelB.anm");

		ScriptSchedulerTestAccess::addHeldController(held, 7, 19, "wheelA.anm", .2f, false, false, 104);
		motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 2u);
		TS_ASSERT_EQUALS(motions[1].timeline->heldAnimation()->reference, "wheelA.anm");
		TS_ASSERT_DELTA(motions[1].time, .2f, .0001f);
		TS_ASSERT(ScriptSchedulerTestAccess::motions(held, 8).empty());
	}

	void testTerminalControllerPoseDoesNotReturnAfterANewerAnimation() {
		using namespace Telltale;
		ScriptScheduler held;
		ScriptSchedulerTestAccess::addTerminalController(held, 7, 19, 1);
		auto motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		TS_ASSERT(motions[0].terminalPoseOnly);
		TS_ASSERT_EQUALS(motions[0].priority, -2000000);
		TS_ASSERT_DELTA(motions[0].time, 1, .0001f);

		// A later animation takes over while it runs. Once it ends without an
		// end-of-clip pose, the older finished pose must stay retired.
		ScriptSchedulerTestAccess::addTerminalController(held, 7, 19, .5f, false);
		motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		TS_ASSERT(!motions[0].terminalPoseOnly);
		TS_ASSERT_DELTA(motions[0].time, .5f, .0001f);
		ScriptSchedulerTestAccess::setLastControllerTime(held, 1);
		TS_ASSERT(ScriptSchedulerTestAccess::motions(held, 7).empty());
		TS_ASSERT(ScriptSchedulerTestAccess::motions(held, 8).empty());

		// A later valid terminal pose replaces it; killing that controller
		// clears the hold instead of resurrecting an older one.
		ScriptSchedulerTestAccess::addTerminalController(held, 7, 19, 1);
		motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		TS_ASSERT(motions[0].terminalPoseOnly);
		ScriptSchedulerTestAccess::addTerminalController(held, 7, 19, 1, true, true);
		TS_ASSERT(ScriptSchedulerTestAccess::motions(held, 7).empty());
	}

	void testFinishedDialogCanRetainItsAuthoredTerminalPose() {
		using namespace Telltale;
		ScriptScheduler held;
		ScriptSchedulerTestAccess::addRetainedTerminalPose(held, 7, 19);
		auto motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		TS_ASSERT(motions[0].terminalPoseOnly);
		TS_ASSERT_DELTA(motions[0].time, 1, .0001f);
		ScriptSchedulerTestAccess::setLastAgentPoseEpoch(held, 2);
		TS_ASSERT(ScriptSchedulerTestAccess::motions(held, 7).empty());
		ScriptSchedulerTestAccess::addRetainedTerminalPose(held, 7, 19);
		motions = ScriptSchedulerTestAccess::motions(held, 7);
		TS_ASSERT_EQUALS(motions.size(), 1u);
		TS_ASSERT(motions[0].terminalPoseOnly);
	}

	void testControllerWaitFollowsLoopSeekAndStop() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p=AgentGetProperties('logic_hints')
			c=ChorePlay(p['Handle<Chore>'],100,'default','logic_hints')
			ControllerSetLooping(c,true)
			ControllerPause(c)
			assert(not ControllerIsPlaying(c) and not pcall(ControllerPause,{}))
			ControllerPlay(c)
			assert(ControllerIsPlaying(c))
			assert(not pcall(ControllerWait,{}))
			ControllerWait(c)
			assert(not ControllerIsPlaying(c))
			ControllerWait(c)
			d=ChorePlay(p['Handle<Chore>'],100,'default','logic_hints')
			ControllerWait(d)
			assert(not ControllerIsPlaying(d))
		)", "wait", 800, id);
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status != Status::Yielded)
			return;
		const uint32 waiter = id;
		TS_ASSERT(scheduler.dispatch(4, 200).status == Status::Yielded);
		TS_ASSERT(scheduler.startAuthored("ControllerKill(c)", "stop", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(4, 200).status == Status::Yielded);
		TS_ASSERT(scheduler.isRunning(waiter));
		TS_ASSERT(scheduler.startAuthored("ControllerSetTime(d,ControllerGetLength(d))", "seek", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(4, 200).status == Status::Complete);
		TS_ASSERT(!scheduler.isRunning(waiter));
	}

	void testLoopAndContributionFollowGameTime() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p=AgentGetProperties('logic_hints')
			local c=ChorePlay(p['Handle<Chore>'],100,'default','logic_hints')
			assert(not pcall(ControllerSetLooping,c,1))
			ControllerSetLooping(c,true)
			assert(not pcall(ControllerFadeTo,c,-1,0.25))
			assert(not pcall(ControllerFadeTo,c,1,0/0))
			ControllerFadeTo(c,3,0.5)
			Yield()
			assert(ControllerIsPlaying(c) and ControllerGetTime(c)==0.25)
			assert(ControllerGetContribution(c)==0.75)
			ControllerSetLooping(c,false)
			Yield()
			assert(not ControllerIsPlaying(c) and ControllerGetTime(c)==1.25)
			assert(ControllerGetContribution(c)==0.5)
		)", "loop", 800, id);
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status == Status::Yielded) {
			TS_ASSERT(scheduler.dispatch(1.5f, 500).status == Status::Yielded);
			TS_ASSERT(scheduler.dispatch(3.f, 500).status == Status::Complete);
		}
	}

	void testControllerFadeOutSupportsAnimationControllers() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p=AgentGetProperties('logic_hints')
			c=ChorePlay(p['Handle<Chore>'],100,'default','logic_hints')
			assert(ControllerGetContribution(c)==1)
			assert(not pcall(ControllerFadeOut,c,-1))
			assert(not pcall(ControllerFadeOut,c,0/0))
			assert(not pcall(ControllerFadeOut,c,'0.5'))
			ControllerFadeOut(c,2)
			Yield()
			assert(math.abs(ControllerGetContribution(c)-0.5)<0.001)
			assert(ControllerIsPlaying(c))
			Yield()
			assert(ControllerGetContribution(c)==0)
			ControllerFadeOut(c,0)
			assert(ControllerGetContribution(c)==0)
		)", "controller fade out", 800, id);
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status == Status::Yielded) {
			TS_ASSERT(scheduler.dispatch(1, 500).status == Status::Yielded);
			TS_ASSERT(scheduler.dispatch(2, 500).status == Status::Complete);
		}
	}

	void testControllerFadeInSupportsAnimationControllersAndKeepsTargetContribution() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p=AgentGetProperties('logic_hints')
			c=ChorePlay(p['Handle<Chore>'],100,'default','logic_hints')
			ControllerFadeTo(c,0,0.6)
			assert(math.abs(ControllerGetContribution(c)-0.6)<0.001)
			assert(not pcall(ControllerFadeIn,c,-1))
			assert(not pcall(ControllerFadeIn,c,0/0))
			assert(not pcall(ControllerFadeIn,c,'0.5'))
			ControllerFadeIn(c,2)
			assert(ControllerGetContribution(c)==0)
			Yield()
			assert(math.abs(ControllerGetContribution(c)-0.3)<0.001)
			Yield()
			assert(math.abs(ControllerGetContribution(c)-0.6)<0.001)
			ControllerFadeIn(c,0)
			assert(math.abs(ControllerGetContribution(c)-0.6)<0.001)
		)", "controller fade in", 800, id);
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status == Status::Yielded) {
			TS_ASSERT(scheduler.dispatch(1, 500).status == Status::Yielded);
			TS_ASSERT(scheduler.dispatch(2, 500).status == Status::Complete);
		}
	}

	void testWaitedAgentChoresReleaseTheirPrivateControllers() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local h = AgentGetProperties('logic_hints')['Handle<Chore>']
			local c = ChorePlay(h,100,'default','logic_hints')
			for i=1,8 do
				ChorePlayAndWait(h,100,'default','logic_hints')
				assert(ControllerGetLength(c)==1.25)
			end
			ControllerSetTime(c,0.25)
			assert(ControllerIsPlaying(c))
		)", "repeat-effects", 1200, id);
		for (uint i = 1; i <= 8; ++i) {
			TS_ASSERT(result.status == Status::Yielded);
			if (result.status != Status::Yielded)
				break;
			TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 2u);
			result = scheduler.dispatch(i * 1.25f, 1200);
		}
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 1u);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::retainedBytes(scheduler), 553u);
	}

	void testControllerSceneOwnsTheClockWithoutChangingTheActor() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 150, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		auto result = scheduler.startAuthored(R"lua(
			local h=AgentGetProperties("logic_hints")["Handle<Chore>"]
			c=ChorePlay(h,100,"default","logic_hints")
			assert(not pcall(ControllerSetScene,c,"missing"))
			assert(not pcall(ControllerSetScene,{},"ui_main"))
			ControllerSetScene(c,"ui_main")
			assert(ControllerIsPlaying(c))
			SceneRemove("ui_main")
		)lua", "controller-owner", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.applySceneRemovals(error));
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(ControllerGetLength,c))", "retired", 100, id).status == Status::Complete);
	}

	void testChorePlayCreatesDistinctControllersAndChecksCalls() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script =
			"local p=AgentGetProperties('logic_hints') h=p['Handle<Chore>'] "
			"controllers={} local function one(...) assert(arg.n==1 and type(arg[1])=='table') return arg[1] end "
			"local function zero(...) assert(arg.n==0) end "
			"for i=1,4 do local c=one(ChorePlay(h,100,'default','logic_hints')) "
			"for j=1,i-1 do assert(not rawequal(c,controllers[j])) end "
			"assert(ControllerGetLength(c)==1.25) zero(ControllerSetTime(c,i*0.25)) "
			"controllers[i]=c end "
			"local fake={__ScriptObject=controllers[1].__ScriptObject} "
			"assert(not pcall(ControllerGetLength,fake) and not pcall(ControllerSetTime,fake,0)) "
			"assert(not pcall(ControllerGetLength,h) and not pcall(ControllerSetTime,h,0)) "
			"controllers[1].__ScriptObject=controllers[2].__ScriptObject "
			"assert(ControllerGetLength(controllers[1])==1.25) "
			"assert(not pcall(ChorePlay,h,100,'default','missing')) "
			"assert(not pcall(ChorePlay,p['Handle<InputMapper>'],100,'default','logic_hints')) "
			"assert(not pcall(ChorePlay,{},100,'default','logic_hints')) "
			"assert(not pcall(ChorePlay,h,99,'default','logic_hints')) "
			"assert(not pcall(ChorePlay,h,100,'other','logic_hints')) "
			"assert(not pcall(ChorePlay,h,100,'default')) "
			"assert(not pcall(ControllerSetTime,controllers[1],-1) and "
			"not pcall(ControllerSetTime,controllers[1],1/0) and "
			"not pcall(ControllerSetTime,controllers[1],0/0)) "
			"assert(ControllerGetLength(controllers[1])==1.25)";
		auto result = scheduler.startAuthored(script, "chore-controller", 1400, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(Telltale::ControllerTestAccess::allFourMatch(scheduler));
		TS_ASSERT(scheduler.startAuthored(
			"local a,b=controllers[1],controllers[2] "
			"assert(ControllerIsPlaying(a) and ControllerIsPlaying(b)) "
			"ControllerStop(a) assert(not ControllerIsPlaying(a)) "
			"assert(not pcall(ControllerStop,{})) "
			"assert(not pcall(ControllerIsPlaying,{__ScriptObject=b.__ScriptObject})) "
			"ControllerSetTime(b,ControllerGetLength(b)+0.2) "
			"assert(ControllerGetTime(b)==ControllerGetLength(b) and not ControllerIsPlaying(b))",
			"controller-stop", 400, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(.4f, 200).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored(
			"assert(ControllerIsPlaying(controllers[3]) and not ControllerIsPlaying(controllers[4]))",
			"controller-progress", 200, id).status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(ControllerGetLength,controllers[1]))",
			"retired-controller", 100, id).status == Status::Complete);
		scheduler.reset();
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}
	void testControllerKillAcceptsAnUnsetControllerOnlyAsAnExplicitNil() {
		auto result = scheduler.startAuthored(R"lua(
			local unset
			local function check(...) assert(arg.n == 0) end
			check(ControllerKill(unset))
			assert(not pcall(ControllerKill) and not pcall(ControllerKill, nil, nil))
			assert(not pcall(ControllerKill, {}) and not pcall(ControllerKill, false))
			assert(not pcall(ControllerStop, nil))
		)lua", "optional controller", 500, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}
	void testChoreTimelineDistinguishesSignedPriorityFromBadInput() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		// The fixture has a valid header but no timeline. A valid signed
		// priority must reach the resource reader before the call fails.
		auto result = scheduler.startAuthored(R"lua(
			local h=AgentGetProperties("logic_hints")["Handle<Chore>"]
			local function check(p,reason)
				local ok,msg=pcall(ChorePlay,h,p)
				assert(not ok and string.find(msg,reason))
			end
			check(-1,"ChorePlay:")
			check(-100000,"ChorePlay:")
			local ok, msg = pcall(ChorePlayAndWait, "fixture.chore", 100, "default", "logic_hints")
			assert(not ok and string.find(msg, "ChorePlay: fixture.chore"))
			assert(not pcall(ChorePlay, "fixture.chore", 100, "default", "absent"))
			ok, msg = pcall(ChorePlayAndWait, "fixture.chore")
			assert(not ok and string.find(msg, "ChorePlay: fixture.chore"))
			assert(not pcall(ChorePlayAndWait, "../fixture.chore"))
			for _,bad in ipairs({-100001,100001,-0.5,1/0,-1/0,0/0,"-1",false}) do
				check(bad,"signed integer chore priority")
			end
		)lua", "chore-priority", 1600, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}

	void testChorePlayRejectsInvalidResourceWithoutPublishingController() {
		mountScenes();
		mountPlayableChore(0x7f800000);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(
			"local h=AgentGetProperties('logic_hints')['Handle<Chore>'] "
			"assert(not pcall(ChorePlay,h,100,'default','logic_hints'))",
			"invalid-chore-controller", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}
	void testPlayAnimationAddsTheDefaultExtensionOnlyToStems() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			local actor=AgentFind('logic_hints')
			local ok,msg=pcall(PlayAnimation,actor,'missingAnimation',100)
			assert(not ok and string.find(msg,'missingAnimation.anm:'))
			ok,msg=pcall(PlayAnimation,actor,'missingAnimation.anim',100)
			assert(not ok and string.find(msg,'Invalid animation filename'))
		)lua", "animation-extension", 700, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}
	void testInputMapperAddsTheDefaultExtensionOnlyToStems() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			InputMapperActivate('fixture')
			assert(InputMapperIsActive('fixture'))
			assert(InputMapperIsActive('fixture.imap'))
			InputMapperActivate('fixture.imap')
			assert(InputMapperIsActive('fixture'))
			InputMapperDeactivate('fixture')
			assert(not InputMapperIsActive('fixture.imap'))
			InputMapperActivate('fixture')
			assert(InputMapperIsActive('fixture.imap'))
			InputMapperDeactivate('fixture.imap')
			assert(not InputMapperIsActive('fixture'))
			local ok,msg=pcall(InputMapperActivate,'missingMapper.map')
			assert(not ok and string.find(msg,'Invalid input mapper name'))
		)lua", "input-map-extension", 700, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::PropertyHandleTestAccess::inputMapperCount(scheduler), 1u);
	}
	void testChorePlayAndWaitDistinguishesPriorityFromResourceErrors() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"lua(
			local ok,msg=pcall(ChorePlayAndWait,'fixture',101)
			assert(not ok and string.find(msg,'ChorePlay: fixture: unsupported_chore_track'),msg)
			ok,msg=pcall(ChorePlayAndWait,'fixture.txt',101)
			assert(not ok and string.find(msg,'ChorePlay: fixture.txt:'),msg)
			local function check(priority)
				local ok,msg=pcall(ChorePlayAndWait,'fixture',priority)
				assert(not ok and string.find(msg,'signed integer priority'))
			end
			for _,bad in ipairs({-100001,100001,-0.5,1/0,-1/0,0/0}) do check(bad) end
			local h=AgentGetProperties('logic_hints')['Handle<Chore>']
			assert(not pcall(ChorePlayAndWait,h,-1))
		)lua", "chore-wait-priority", 700, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
	}
	void testChorePlayRetainedByteLimitIsTransactional() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		Telltale::ControllerTestAccess::setByteLimit(scheduler, 553);
		auto result = scheduler.startAuthored(
			"h=AgentGetProperties('logic_hints')['Handle<Chore>'] "
			"first=ChorePlay(h,100,'default','logic_hints') "
			"assert(ControllerGetLength(first)==1.25) "
			"assert(not pcall(ChorePlay,h,100,'default','logic_hints')) "
			"assert(ControllerGetLength(first)==1.25)", "chore-byte-limit", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 1u);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::retainedBytes(scheduler), 553u);
		Telltale::ControllerTestAccess::setByteLimit(scheduler, 1106);
		TS_ASSERT(scheduler.startAuthored(
			"second=ChorePlay(h,100,'default','logic_hints') "
			"assert(second~=first and ControllerGetLength(second)==1.25)",
			"chore-byte-retry", 300, id).status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 2u);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::retainedBytes(scheduler), 1106u);
		scheduler.reset();
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::retainedBytes(scheduler), 0u);
	}
	void testChorePlayAllocationRefusalDoesNotPublishController() {
		mountScenes();
		mountPlayableChore();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto started = scheduler.startAuthored(
			"h=AgentGetProperties('logic_hints')['Handle<Chore>'] Yield() "
			"controller=ChorePlay(h,100,'default','logic_hints')",
			"chore-allocation", 500, id);
		TS_ASSERT(started.status == Status::Yielded);
		if (started.status != Status::Yielded)
			return;
		const size_t previous = Telltale::constrainScheduler(scheduler, 0);
		auto refused = scheduler.dispatch(0, 500);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(refused.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 0u);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::retainedBytes(scheduler), 0u);
		auto retried = scheduler.startAuthored(
			"controller=ChorePlay(h,100,'default','logic_hints') "
			"assert(ControllerGetLength(controller)==1.25)",
			"chore-retry", 300, id);
		TS_ASSERT_EQUALS(retried.error.detail, "");
		TS_ASSERT(retried.status == Status::Complete);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::count(scheduler), 1u);
		TS_ASSERT_EQUALS(Telltale::ControllerTestAccess::retainedBytes(scheduler), 553u);
	}
	void testSceneVisibilityUsesSerializedDefaultsAndRootedHandles() {
		using namespace TelltaleFixtures;
		const char *names[] = {"logic", "ui_main", "ui_overlay", "ui_dialog", "ui_subtitle"};
		const byte flags[] = {'1', '0', '0', '1', '0'};
		ByteBuffer table, payload;
		word(table, 0);
		word(table, ARRAYSIZE(names));
		for (uint i = 0; i < ARRAYSIZE(names); ++i) {
			Common::String file = Common::String(names[i]) + ".scene";
			ByteBuffer member = sceneHeader(file.c_str(), flags[i]);
			word(member, 8);
			word(member, 0);
			record(table, file.c_str(), payload.size(), member.size());
			payload.push_back(member);
		}
		mountedData.clear();
		for (uint32 value : {7u, 0u, 2u, 1u, 0u, payload.size(), 0u, 0u, 1u, 1u, 1u, table.size()})
			word(mountedData, value);
		mountedData.push_back(table);
		mountedData.push_back(payload);
		Telltale::Diagnostic error;
		store.close();
		TS_ASSERT(store.mount("visibility", open(mountedData, error), error));
		for (int session = 0; session < 2; ++session) {
			TS_ASSERT(scheduler.initialize(error, &store));
			TS_ASSERT(scheduler.startAuthored("assert(old==nil) names={'logic','ui_main','ui_overlay','ui_dialog','ui_subtitle'} "
				"for _,n in ipairs(names) do SceneAdd(n) end", "setup", 500, id).status == Status::Complete);
			for (const char *name : names)
				TS_ASSERT(scheduler.activateScene(name, error));
			const char *script = R"(
				local function one(...) assert(arg.n==1 and type(arg[1])=='boolean') return arg[1] end
				local function zero(...) assert(arg.n==0) end
				for i,n in ipairs(names) do assert(one(SceneIsHidden(n))==(i==1 or i==4)) end
				old=SceneFind('ui_dialog')
				local fake={__ScriptObject=old.__ScriptObject}
				old.__ScriptObject=nil
				assert(one(SceneIsHidden('UI_DIALOG'))==one(SceneIsHidden('ui_dialog')))
				for _,bad in ipairs({fake,4,false,'OTHER_DIALOG','ui_dialog'..string.char(0),string.rep('x',256)}) do
					assert(not pcall(SceneHide,bad,false) and not pcall(SceneIsHidden,bad))
				end
				assert(not pcall(SceneHide,old,0) and not pcall(SceneHide,old))
				assert(not pcall(SceneHide,old,false,nil) and not pcall(SceneIsHidden,old,nil))
				assert(not pcall(SceneIsHidden) and not pcall(SceneHide,nil,false))
				assert(one(SceneIsHidden(old)))
				zero(SceneHide(old,false)) assert(not one(SceneIsHidden('ui_dialog')))
				zero(SceneHide('ui_dialog',true)) assert(one(SceneIsHidden(old)))
				zero(SceneHide(old,false)) assert(one(SceneIsHidden('logic')))
			)";
			auto result = scheduler.startAuthored(script, "visibility", 2000, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Complete);
			scheduler.reset();
			TS_ASSERT(scheduler.scenes().empty());
		}
	}
	void testSceneVisibilitySurvivesRefusalAndBudgetExhaustion() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("local f=SceneFind local hide=SceneHide Yield() hide(f('logic'),false)",
			"visibility-allocation", 200, id);
		TS_ASSERT(result.status == Status::Yielded);
		size_t previous = Telltale::constrainScheduler(scheduler, 0);
		result = scheduler.dispatch(0, 200);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(result.status == Status::RuntimeError);
		result = scheduler.startAuthored("assert(SceneIsHidden('logic')) local a=AgentFind('logic_hints') "
			"assert(not pcall(SceneHide,a,false) and not pcall(SceneIsHidden,a)) "
			"assert(not pcall(SceneHide,'ui_main',false) and not pcall(SceneIsHidden,'ui_main')) "
			"SceneHide(SceneFind('logic'),false) while true do SceneIsHidden('logic') end",
			"visibility-retry", 500, id);
		TS_ASSERT(result.status == Status::BudgetExceeded);
		TS_ASSERT(scheduler.startAuthored("assert(SceneIsHidden('logic')==false)", "after-budget", 100, id).status == Status::Complete);
	}
	void testPropertyRangeHasNamedEndpointsAndIsCopied() {
		mountScenes(false, "logic_hints", false, "authored.prop", nullptr, false, nullptr, false, true);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "scene", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(R"(
			local p=AgentGetProperties('logic_hints')
			local r=p.Range
			assert(r.min==0.5 and r.max==1.5)
			r.max=0
			assert(p.Range.max==1.5)
		)", "range", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testLocalScenePropertyOverridesInheritedValue() {
		using namespace TelltaleFixtures;
		ByteBuffer bytes = positionRecord(0, 0, false);
		WRITE_LE_UINT32(bytes.data(), 5);
		symbol(bytes, "String"); word(bytes, 1); symbol(bytes, "String");
		word(bytes, 5); bytes.push_back(ByteBuffer((const byte *)"scene", 5));
		symbol(bytes, "Handle<DialogResource>"); word(bytes, 1); symbol(bytes, "Scene - Dialog");
		word(bytes, 8); bytes.push_back(ByteBuffer((const byte *)"test.dlg", 8));
		mountScenes(false, "logic_hints", false, "authored.prop", &bytes);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "scene", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *body = R"(
			local p = AgentGetProperties("logic_hints")
			assert(p.String == "scene" and p["Scene - Dialog"].__ScriptObject)
			p.String = "local"
			PropertyRemove(p, "String")
			assert(p.String == "scene" and p.bool == false)
		)";
		auto result = scheduler.startAuthored(body, "scene values", 400, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testSceneIsActiveUsesTheLoadedFilename() {
		mountScenes();
		auto result = scheduler.startAuthored(R"(
			SceneAdd('logic')
			assert(not SceneIsActive('logic.scene'))
			assert(not pcall(SceneIsActive, {}))
			Yield()
			assert(SceneIsActive('logic.scene') and SceneIsActive('logic'))
			assert(SceneIsActive(SceneFind('logic')))
			assert(SceneFind('logic.scene')==SceneFind('logic'))
			assert(SceneFind('LOGIC')==SceneFind('Logic.Scene'))
			assert(not pcall(SceneFind,'LOG'..string.char(0)..'C'))
			assert(not SceneIsActive('logic.scene' .. string.char(0)))
			assert(not SceneIsActive('missing.scene'))
		)", "active scene", 300, id);
		TS_ASSERT(result.status == Status::Yielded);
		if (result.status != Status::Yielded)
			return;
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.dispatch(0, 300).status == Status::Complete);
	}
	void testCursorVectorPropertyWriteCopiesOnlyFiniteComponents() {
		mountScenes(false, "logic_hints", false, "authored.prop");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		scheduler.setMousePosition(512, 384);
		auto result = scheduler.startAuthored(R"lua(
			local p=AgentGetProperties('logic_hints')
			local cursor=CursorGetPos()
			p.Vector3=cursor
			cursor.x=19
			assert(p.Vector3.x*1024==512.5 and math.abs(p.Vector3.y*576-288.5)<.001 and p.Vector3.z==0)
			p.Vector3={x=7,y=-1,z=5}
			for _,v in ipairs({1, {}, {x=3,y=4,z='1'}, {x=4,y=5,z=0/0}}) do
				assert(not pcall(function() p.Vector3=v end))
				assert(p.Vector3.x==7 and p.Vector3.y==-1 and p.Vector3.z==5)
			end
			PropertyRemove(p,'Vector3')
			assert(p.Vector3.x==0 and p.Vector3.y==0 and p.Vector3.z==0)
		)lua", "cursor property", 2000, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testPathAgentScaleIsFiniteAndBoundToAnActiveActor() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *body = R"(
			local a = AgentFind("logic_hints")
			PathAgentSetSpeedScale(a, 1.125)
			PathAgentStop(a)
			assert(not PathAgentIsPathing("logic_hints"))
			assert(not pcall(PathAgentStop, a.mProps))
			assert(not pcall(PathAgentIsPathing, {}))
			assert(not pcall(PathAgentSetSpeedScale, a, -1))
			assert(not pcall(PathAgentSetSpeedScale, a, 0/0))
			assert(not pcall(PathAgentSetSpeedScale, a, 1/0))
			assert(not pcall(PathAgentSetSpeedScale, a.mProps, 2))
			assert(not pcall(PathAgentSetSpeedScale, a, '1'))
		)";
		auto result = scheduler.startAuthored(body, "path scale", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.pathSpeedScale("logic_hints"), 1.125f);
		scheduler.reset();
		TS_ASSERT_EQUALS(scheduler.pathSpeedScale("logic_hints"), 1.0f);
	}
	void testAgentSelectionOverridesAreLocalAndReversible() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		using Access = Telltale::ScriptSchedulerTestAccess;
		TS_ASSERT(Access::setSelectableProperty(scheduler, true));
		TS_ASSERT(scheduler.agentSelectable("logic_hints", false));
		TS_ASSERT(Access::setSelectableProperty(scheduler, false));
		TS_ASSERT(!scheduler.agentSelectable("logic_hints", true));
		TS_ASSERT(Access::setSelectableProperty(scheduler, true));
		const char *script = R"(
			local actor = AgentFind("logic_hints")
			local function zero(...) assert(arg.n == 0) end
			zero(AgentSetSelectable(actor, false))
			assert(not pcall(AgentSetSelectable, {}, true))
			assert(not pcall(AgentSetSelectable, actor.mProps, true))
			assert(not pcall(AgentSetSelectable, actor, 1))
			zero(AgentSetSelectable("absent", true))
			assert(not pcall(AgentSetSelectable, "../absent", true))
			assert(not AgentIsHidden(actor))
			Yield()
			zero(AgentSetSelectable("logic_hints", true))
		)";
		auto result = scheduler.startAuthored(script, "selection", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT(!scheduler.agentSelectable("logic_hints", true));
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Complete);
		TS_ASSERT(scheduler.agentSelectable("logic_hints", false));
		scheduler.reset();
		TS_ASSERT(!scheduler.agentSelectable("logic_hints", false));
	}
	void testAgentSetSelectableSyncsThePropertyProxyAndPropertyRemoval() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = R"(
			local actor = AgentFind("logic_hints")
			AgentSetSelectable(actor, false)
			assert(actor.mProps["Game Selectable"] == false)
			actor.mProps["Game Selectable"] = true
			assert(actor.mProps["Game Selectable"] == true)
			PropertyRemove(actor.mProps, "Game Selectable")
			assert(actor.mProps["Game Selectable"] == nil)
		)";
		auto result = scheduler.startAuthored(script, "selection property", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(!scheduler.agentSelectable("logic_hints", false));
	}
	void testActiveSceneObjectAndAgentVisibility() {
		mountScenes(false, "ui_main.scene", true);
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 200, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *script = "local function zero(...) assert(arg.n==0) end "
			"for _,name in ipairs({'button','label','cursor','frame'}) do zero(AgentHide(AgentFind(name),true)) end "
			"local s=SceneFind('ui_main') local foreign=SceneFind('logic') local a=SceneGetSceneAgent(s) "
			"assert(not rawequal(a,AgentFind('ui_main.scene')) and a.mProps['Hints - Scenes Entered']==17) "
			"assert(not pcall(SceneGetSceneAgent,foreign)) "
			"local fake={__ScriptObject=s.__ScriptObject} assert(not pcall(SceneGetSceneAgent,fake)) "
			"s.__ScriptObject=foreign.__ScriptObject collectgarbage() assert(rawequal(a,SceneGetSceneAgent(s))) "
			"assert(not pcall(SceneGetSceneAgent,a) and not pcall(SceneGetSceneAgent,s,s)) "
			"local b=AgentFind('button') fake.__ScriptObject=b.__ScriptObject "
			"assert(not pcall(AgentHide,fake,false) and not pcall(AgentHide,s,false)) "
			"assert(not pcall(AgentHide,b,0) and not pcall(AgentHide,b,false,nil) and not pcall(AgentHide,b,nil)) "
			"zero(AgentHide(b,false)) zero(AgentHide(b)) assert(AgentIsHidden(b)) "
			"assert(not pcall(AgentHide,b.mProps,false) and not pcall(AgentHide,'missing',false)) "
			"zero(AgentHide('button',not AgentIsHidden(b))) zero(AgentHide('button',not AgentIsHidden(b)))";
		auto result = scheduler.startAuthored(script, "scene-object", 2000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		for (const char *name : {"button", "label", "cursor", "frame"})
			TS_ASSERT(scheduler.isAgentHidden(name));
		TS_ASSERT(scheduler.startAuthored("local a=AgentFind('button') a.__ScriptObject=AgentFind('frame').__ScriptObject "
			"local function zero(...) assert(arg.n==0) end zero(AgentHide(a,false))", "show", 200, id).status == Status::Complete);
		TS_ASSERT(!scheduler.isAgentHidden("button"));
		TS_ASSERT(scheduler.isAgentHidden("frame"));
		scheduler.reset();
		TS_ASSERT(!scheduler.isAgentHidden("frame"));
	}
	void testAgentGetNameUsesCanonicalActiveHandleAndSerializedCase() {
		mountScenes(false, "MiXeD_Name", true);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *script =
			"m=AgentFind('MiXeD_Name') local same=AgentFind('MiXeD_Name') "
			"assert(rawequal(m,same)) "
			"local function one(...) assert(arg.n==1 and arg[1]=='MiXeD_Name') end "
			"one(AgentGetName(m)) one(AgentGetName(same)) "
			"local fake={__ScriptObject=m.__ScriptObject} "
			"assert(not pcall(AgentGetName,fake) and not pcall(AgentGetName,m.mProps)) "
			"one(AgentGetName('MiXeD_Name')) assert(not pcall(AgentGetName,'missing') and not pcall(AgentGetName,m,m)) "
			"assert(not pcall(AgentGetName) and not pcall(AgentGetName,nil)) "
			"m.__ScriptObject=AgentFind('button').__ScriptObject m.mProps={} "
			"one(AgentGetName(m)) assert(AgentGetName(AgentFind('button'))=='button')";
		auto result = scheduler.startAuthored(script, "agent-get-name", 800, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		Telltale::PropertyHandleTestAccess::deactivateFirstScene(scheduler);
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(AgentGetName,m) and not pcall(AgentGetName,'MiXeD_Name'))", "inactive-agent-get-name", 100, id).status == Status::Complete);
	}
	void testAgentGetNameReturnsMeasuredDialogParentNames() {
		for (const char *name : {"ui_dialog_parent", "ui_dialog_choice1"}) {
			mountScenes(false, name);
			Telltale::Diagnostic error;
			TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
			TS_ASSERT(scheduler.activateScene("logic", error));
			Common::String script = Common::String::format("local a=AgentFind('%s') assert(AgentGetName(a)=='%s')", name, name);
			auto result = scheduler.startAuthored(script, "measured-agent-name", 200, id);
			TS_ASSERT_EQUALS(result.error.detail, "");
			TS_ASSERT(result.status == Status::Complete);
			scheduler.reset();
		}
	}
	void testSetResourceExtensionAndCreateFromLoadedProperties() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 200, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			assert(FileSetExtention("one.two.chore","prop")=="one.two.prop")
			assert(not pcall(FileSetExtention,"../name","prop"))
			assert(not pcall(FileSetExtention,"one","../../foo"))
			assert(not pcall(FileSetExtention,"one",""))
			local props=Load(FileSetExtention("authored","prop"))
			assert(PropertyHasGlobal(props,"authored.prop"))
			local a=AgentCreate('new',props,nil,nil,'logic')
			assert(a.mProps.bool==false)
			assert(not pcall(AgentCreate,'bad',{},nil,nil,'logic'))
		)lua", "resources", 1300, id);
		TSM_ASSERT(result.error.detail.c_str(), result.status == Status::Complete);
	}

	void testCreateAgentUsesScenePropertiesAndPreservesIdentity() {
		mountScenes();
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 200, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		const auto result = scheduler.startAuthored(R"lua(
			local scene=SceneFind('logic')
			assert(not pcall(AgentCreate,'missing','absent',nil,nil,scene))
			assert(not pcall(AgentCreate,'forged','authored',nil,nil,{}))
			assert(not pcall(AgentCreate,'unsafe','../authored',nil,nil,scene))
			assert(not AgentExists('missing') and not AgentExists('forged') and not AgentExists('unsafe'))
			local a=AgentCreate('created','authored.prop',nil,nil,scene,true)
			assert(rawequal(AgentFind('created'),a) and rawequal(AgentGetScene(a),scene))
			assert(not pcall(AgentCreate,'created','authored.prop',nil,nil,scene))
			assert(AgentIsHidden(a) and AgentGetParent(a)==nil and AgentGetPos(a).x==0)
			local b=AgentCreate('other','authored',{x=3,y=4,z=5},nil,scene)
			assert(not AgentIsHidden(b) and AgentGetWorldPos(b).y==4)
			AgentAttach(a,b,false)
			assert(AgentGetWorldPos(a).z==5 and rawequal(AgentGetParent(a),b))
			assert(rawequal(AgentFind('created'),a))
		)lua", "create", 2500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testOriginalCommandRunsOnAnIndependentCoroutine() {
		mountScenes();
		auto result = scheduler.startAuthored(R"lua(
			assert(not pcall(DoString))
			assert(not pcall(DoString,{}))
			assert(not pcall(DoString,"bad expression"))
			assert(not pcall(DoString,"a=1","extra"))
			function f() a=1 Sleep(0.5) a=2 end
			DoString("f();")
			assert(a==1)
			b=3
		)lua", "commands", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		float value;
		TS_ASSERT(scheduler.readNumber("a", value) && value == 1);
		TS_ASSERT(scheduler.readNumber("b", value) && value == 3);
		TS_ASSERT(scheduler.dispatch(0.5f, 1000).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("a", value) && value == 2);
	}
	void testAgentHideThirdFlagTraversesDescendantsInAnyOrder() {
		Telltale::ByteBuffer scene = hideScene();
		mountScenes(false, "parent", false, "authored.prop", nullptr, false, &scene);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("p=AgentFind('parent') local function zero(...) assert(arg.n==0) end "
			"zero(AgentHide(p,true)) zero(AgentHide(p,false)) "
			"zero(AgentHide(p,true,false)) zero(AgentHide(p,false))", "without-descendants", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(!scheduler.isAgentHidden("child"));
		result = scheduler.startAuthored("local function zero(...) assert(arg.n==0) end zero(AgentHide(p,true,true))", "with-descendants", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.isAgentHidden("parent"));
		TS_ASSERT(scheduler.isAgentHidden("child"));
		TS_ASSERT(scheduler.isAgentHidden("grandchild"));
		TS_ASSERT(!scheduler.isAgentHidden("other"));
		TS_ASSERT(scheduler.startAuthored("AgentHide(p,false,true)", "show children", 100, id).status == Status::Complete);
		TS_ASSERT(!scheduler.isAgentHidden("child"));
		TS_ASSERT(!scheduler.isAgentHidden("grandchild"));
		TS_ASSERT(!scheduler.isAgentHidden("parent"));
	}
	void testAgentHideOnlyFollowsDescendantsWithinTheSameScene() {
		Telltale::ByteBuffer scene = hideScene(false, "external");
		mountScenes(false, "parent", false, "authored.prop", nullptr, false, &scene);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("AgentHide('parent',true,true)", "external-parent", 200, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.isAgentHidden("grandchild"));
		TS_ASSERT(!scheduler.isAgentHidden("other"));
	}
	void testAgentHideThirdFlagRejectsMalformedLaterRecordWithoutMutation() {
		Telltale::ByteBuffer scene = hideScene(true);
		mountScenes(false, "parent", false, "authored.prop", nullptr, false, &scene);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("p=AgentFind('parent') assert(not pcall(AgentHide,p,true,true)) "
			"assert(not pcall(AgentHide,p,true,0) and not pcall(AgentHide,p,true,true,nil)) "
			"assert(not pcall(AgentHide,{},true,true))", "malformed-descendant", 400, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(!scheduler.isAgentHidden("parent"));
		TS_ASSERT(!scheduler.isAgentHidden("child"));
		TS_ASSERT(scheduler.startAuthored("AgentHide(p,true,false)", "target-only-retry", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.isAgentHidden("parent"));
		TS_ASSERT(!scheduler.isAgentHidden("child"));
	}
	void testAgentHideThirdFlagRejectsUnrelatedAndTargetCyclesWithoutMutation() {
		Telltale::ByteBuffer scene = hideCycleScene();
		mountScenes(false, "parent", false, "authored.prop", nullptr, false, &scene);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("local p=AgentFind('parent') local a=AgentFind('cycleA') "
			"assert(not pcall(AgentHide,p,true,true)) assert(not pcall(AgentHide,a,true,true))",
			"cyclic-descendant", 300, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		for (const char *name : {"parent", "child", "cycleA", "cycleB"})
			TS_ASSERT(!scheduler.isAgentHidden(name));
	}
	void testSceneAddRejectsMalformedPropertyMemberReference() {
		for (const char *prop : {"nested/agent.prop", "agent.chore"}) {
			mountScenes(false, "logic_hints", true, prop);
			auto result = scheduler.startAuthored("SceneAdd('ui_main')", "invalid-reference", 100, id);
			TS_ASSERT(result.status == Status::RuntimeError);
			TS_ASSERT_EQUALS(result.error.code, "invalid_property_name");
			TS_ASSERT(scheduler.scenes().empty());
		}
	}
	void testSceneObjectHandleRecoversFromAllocationFailure() {
		mountScenes(false, "logic.scene");
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("local s=SceneFind('logic') local f=SceneGetSceneAgent Yield() f(s)",
			"scene-object-allocation", 200, id);
		TS_ASSERT(result.status == Status::Yielded);
		size_t previous = Telltale::constrainScheduler(scheduler, 0);
		result = scheduler.dispatch(0, 200);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(result.status == Status::RuntimeError);
		result = scheduler.startAuthored("collectgarbage() local s=SceneFind('logic') local a=SceneGetSceneAgent(s) "
			"local weak=setmetatable({a},{__mode='v'}) a=nil collectgarbage() "
			"assert(rawequal(weak[1],SceneGetSceneAgent(s)) and rawequal(weak[1],AgentFind('logic.scene')))",
			"scene-object-retry", 500, id);
		TS_ASSERT(result.status == Status::Complete);
	}
	void testSceneFindReturnsRootedPlainHandleForActiveResourceScene() {
		mountScenes();
		const char *setup = "calls=0 UI_Init=function() calls=calls+1 end "
			"SceneAdd('logic') SceneAdd('ui_main','UI_Init') "
			"assert(not pcall(SceneFind,'logic') and not pcall(SceneFind,'ui_main'))";
		TS_ASSERT(scheduler.startAuthored(setup, "scene-find-setup", 300, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *script = "local a=SceneFind('ui_main') "
			"assert(type(a)=='table' and getmetatable(a)==nil) "
			"local k,v=next(a) assert(k=='__ScriptObject' and type(v)=='userdata' and next(a,k)==nil) "
			"assert(rawequal(a,SceneFind('ui_main')) and calls==0) "
			"assert(not pcall(SceneFind,'logic') and not pcall(SceneFind,'missing')) "
			"local function reject(...) local ok,err=pcall(SceneFind,unpack(arg,1,arg.n)) "
			"assert(not ok and type(err)=='string') end "
			"reject() reject(nil) reject(4) reject('ui_main','extra') "
			"reject('ui_main'..string.char(0)) reject(string.rep('a',256)) "
			"a.__ScriptObject=nil a.fake=true "
			"local weak=setmetatable({}, {__mode='v'}) weak[1]=a a=nil collectgarbage() "
			"local b=SceneFind('ui_main') "
			"assert(rawequal(weak[1],b) and b.fake==true and calls==0)";
		auto result = scheduler.startAuthored(script, "scene-find", 1500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		scheduler.reset();
		TS_ASSERT(scheduler.scenes().empty());
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(SceneFind,'ui_main'))", "scene-find-reset", 100, id).status == Status::Complete);
	}
	void testSceneFindRejectsActiveRegistrationWithoutParsedResource() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.startAuthored("SceneAdd('absent')", "unbacked-setup", 100, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 1u);
		TS_ASSERT(scheduler.activateScene("absent", error));
		TS_ASSERT(scheduler.scenes()[0].active);
		auto result = scheduler.startAuthored("local ok,err=pcall(SceneFind,'absent') "
			"assert(not ok and string.find(err,'Unknown active scene'))", "unbacked-lookup", 100, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}
	void testSceneFindUsesFullStringLengthAndRecoversFromAllocationFailure() {
		mountScenes();
		const char *setup = "SceneAdd('ui_main') local f=SceneFind Yield() f('ui_main')";
		TS_ASSERT(scheduler.startAuthored(setup, "scene-find-allocation", 200, id).status == Status::Yielded);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		size_t previous = Telltale::constrainScheduler(scheduler, 0);
		auto result = scheduler.dispatch(0, 200);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT(!scheduler.isRunning(id));
		const char *retry = "collectgarbage() local a=SceneFind('ui_main') collectgarbage() "
			"assert(rawequal(a,SceneFind('ui_main'))) "
			"assert(not pcall(SceneFind,'ui_main'..string.char(0)))";
		TS_ASSERT(scheduler.startAuthored(retry, "scene-find-retry", 500, id).status == Status::Complete);
	}
	void testAgentPairAllocationFailureAndRetry() {
		char name[257];
		memset(name, 'a', sizeof(name) - 1);
		name[sizeof(name) - 1] = 0;
		mountScenes(false, name);
		const char *setup = "SceneAdd('logic') local name=string.rep('a',256) "
			"local find=AgentFind Yield() find(name)";
		TS_ASSERT(scheduler.startAuthored(setup, "allocation", 200, id).status == Status::Yielded);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		size_t previous = Telltale::constrainScheduler(scheduler, 0);
		auto result = scheduler.dispatch(0, 200);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT(!scheduler.isRunning(id));
		const char *retry = "collectgarbage() local n=string.rep('a',256) "
			"local p=AgentGetProperties(n) collectgarbage() local a=AgentFind(n) "
			"assert(rawequal(a.mProps,p) and p['Hints - Scenes Entered']==17) "
			"assert(not pcall(AgentFind,n..'x') and not pcall(AgentGetProperties,n..string.char(0)))";
		TS_ASSERT(scheduler.startAuthored(retry, "retry", 1000, id).status == Status::Complete);
	}
	void testGameLogicSetAgentSelectsActiveHandleAndReturnsNoValues() {
		mountScenes();
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *script = "local a=AgentFind('logic_hints') "
			"local function check(...) assert(arg.n==0) end "
			"check(GameLogicSetAgent(a)) collectgarbage() "
			"assert(rawequal(AgentFind('logic_hints'),a))";
		auto result = scheduler.startAuthored(script, "select", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
		scheduler.reset();
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
	}
	void testGameLogicSetAgentRejectsInvalidHandlesWithoutChangingSelection() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic') SceneAdd('ui_main')", "setup", 200, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.activateScene("ui_main", error));
		const char *script = "local a=AgentFind('logic_hints') local b=AgentFind('ui_cursor') "
			"local fake={__ScriptObject=a.__ScriptObject,mProps=a.mProps} "
			"local function rejects(...) assert(not pcall(GameLogicSetAgent,unpack(arg,1,arg.n))) end "
			"rejects() rejects(nil) rejects('logic_hints') rejects(3) rejects(fake) rejects(a,b) "
			"a.__ScriptObject=nil a.mProps=b.mProps collectgarbage() "
			"GameLogicSetAgent(a) rejects(b) rejects(fake)";
		auto result = scheduler.startAuthored(script, "reject", 1000, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
	}
	void testGameLogicSetAgentFailureDoesNotLeavePartialSelection() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints')) error('later')", "failure", 300, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
		result = scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints'))", "retry", 300, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
	}
	void testGameLogicSetAgentCancelledTaskClearsPartialSelection() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints')) Yield()", "cancel", 300, id);
		TS_ASSERT(result.status == Status::Yielded);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
		TS_ASSERT(scheduler.cancel(id, error));
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
		TS_ASSERT(scheduler.startAuthored("GameLogicSetAgent(AgentFind('logic_hints'))", "retry", 300, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
		TS_ASSERT(scheduler.cancel(id - 1, error));
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
		TS_ASSERT(scheduler.startAuthored("error('unrelated')", "unrelated", 100, id).status == Status::RuntimeError);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
	}
	void testGameLogicSetAgentGuestKillRollsBackYieldedChild() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(
			"local a=AgentFind('logic_hints') "
			"local h=ThreadStart(function() GameLogicSetAgent(a) Yield() end) "
			"assert(ThreadIsRunning(h)) ThreadKill(h) assert(not ThreadIsRunning(h))",
			"guest-kill", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
	}
	void testGameLogicSetAgentGuestKillConsumesParentRollbackMarker() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(
			"local a=AgentFind('logic_hints') "
			"local h=ThreadStart(function() GameLogicSetAgent(a) Yield() end) "
			"ThreadKill(h) GameLogicSetAgent(a)", "guest-kill-reselect", 500, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
		TS_ASSERT(scheduler.startAuthored("error('unrelated')", "unrelated", 100, id).status == Status::RuntimeError);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
	}
	void testGameLogicSetAgentChildSelectionRollsBackWithParentFailure() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		auto result = scheduler.startAuthored(
			"local a=AgentFind('logic_hints') ThreadStart(function() GameLogicSetAgent(a) end) error('parent')",
			"parent", 500, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT(scheduler.selectedGameLogicAgent().empty());
	}
	void testGameLogicSetAgentLaterChildSelectionSurvivesUnrelatedFailure() {
		mountScenes();
		TS_ASSERT(scheduler.startAuthored("SceneAdd('logic')", "setup", 100, id).status == Status::Complete);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		TS_ASSERT(scheduler.startAuthored(
			"local a=AgentFind('logic_hints') ThreadStart(function() Yield() GameLogicSetAgent(a) end)",
			"parent", 500, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 500).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
		TS_ASSERT(scheduler.startAuthored("error('unrelated')", "unrelated", 100, id).status == Status::RuntimeError);
		TS_ASSERT_EQUALS(scheduler.selectedGameLogicAgent(), "logic_hints");
	}
	void testRejectedSceneRegistrations() {
		const char *script =
			"local function reject(...) assert(not pcall(SceneAdd,unpack(arg,1,arg.n))) end "
			"reject() reject(3) reject('../x') reject('') reject('scene',2) reject('scene','') "
			"reject('scene','b',3) reject('scene',string.rep('x',256)) "
			"reject('bad'..string.char(0)..'name') reject('scene','a'..string.char(0)) "
			"SceneAdd('scene') reject('scene') "
			"for i=1,255 do SceneAdd('scene'..i) end reject('overflow') collectgarbage()";
		TS_ASSERT(scheduler.startAuthored(script, "rejections", 10000, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 256u);
		if (scheduler.scenes().size() == 256) {
			TS_ASSERT_EQUALS(scheduler.scenes()[0].name, "scene");
			TS_ASSERT_EQUALS(scheduler.scenes().back().name, "scene255");
		}
	}
	void testResourceBackedSceneAddRejectsMissingAndMalformedResources() {
		mountScenes();
		auto result = scheduler.startAuthored("SceneAdd('absent')", "missing", 100, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.code, "missing_resource");
		TS_ASSERT(scheduler.scenes().empty());
		mountScenes(true);
		result = scheduler.startAuthored("SceneAdd('logic')", "malformed", 100, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.code, "unsupported_scene");
		TS_ASSERT(scheduler.scenes().empty());
	}
	void testAgentExistsRejectsInvalidArguments() {
		const char *source =
			"local function reject(...) assert(not pcall(AgentExists,unpack(arg,1,arg.n))) end "
			"reject() reject(3) reject('a','b')";
		TS_ASSERT(scheduler.startAuthored(source, "agent-args", 500, id).status == Status::Complete);
	}
	void testAgentExistsUsesFullLengthAndReturnsBooleanForEveryString() {
		char longName[257];
		memset(longName, 'a', 256);
		longName[256] = 0;
		mountScenes(false, longName);
		const char *before =
			"local function check(v,...) assert(arg.n==1 and type(arg[1])=='boolean' and arg[1]==v) end "
			"SceneAdd('logic') check(false,AgentExists(string.rep('a',256)))";
		TS_ASSERT(scheduler.startAuthored(before, "before", 300, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.scenes().size(), 1u);
		if (scheduler.scenes().size() == 1) TS_ASSERT_EQUALS(scheduler.scenes()[0].definition.agents[0].name.size(), 256u);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.activateScene("logic", error));
		const char *after =
			"local function check(v,...) assert(arg.n==1 and type(arg[1])=='boolean' and arg[1]==v) end "
			"check(true,AgentExists(string.rep('a',256))) "
			"check(false,AgentExists(string.rep('a',255))) "
			"check(false,AgentExists(string.rep('a',257))) "
			"check(false,AgentExists('')) "
			"check(false,AgentExists(string.rep('a',256)..string.char(0)..'suffix'))";
		TS_ASSERT(scheduler.startAuthored(after, "after", 600, id).status == Status::Complete);
	}
	void testCorruptImport() {
		mountImports(true);
		const auto result = scheduler.startAuthored("require('First.lua')", "root", 500, id);
		TS_ASSERT(result.status == Status::InvalidChunk);
		TS_ASSERT_EQUALS(result.error.resource, "First.lua");
		TS_ASSERT_EQUALS(scheduler.importedCount(), 0u);
	}
	void testRetailBuildBindingReturnsBooleanFalse() {
		const char *source = "local result=IsToolBuild() assert(type(result)=='boolean' and result==false)";
		TS_ASSERT(scheduler.startAuthored(source, "retail", 100, id).status == Status::Complete);
		TS_ASSERT(!scheduler.isRunning(id));
	}

	void testRetailRegistrationBindingReturnsOneBooleanTrue() {
		const char *source =
			"local function check(...) assert(arg.n==1 and type(arg[1])=='boolean' and arg[1]==true) end "
			"check(IsRegistered())";
		const auto result = scheduler.startAuthored(source, "retail registration", 100, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Status::Complete);
	}

	void testRetailRegistrationBindingRejectsArguments() {
		const auto result = scheduler.startAuthored("IsRegistered(nil)", "retail registration", 100, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT(result.error.detail.contains("Unsupported IsRegistered arguments"));
	}

	void testMalformedBootStopsPendingTasks() {
		uint32 waiting;
		TS_ASSERT(scheduler.startAuthored("Yield()", "waiting", 100, waiting).status == Status::Yielded);
		Telltale::ByteBuffer malformed;
		const auto result = scheduler.startChunk(malformed, "_boot", 100, id);
		TS_ASSERT(result.status == Status::InvalidChunk);
		TS_ASSERT_EQUALS(result.error.resource, "_boot");
		TS_ASSERT(!scheduler.isRunning(waiting));
		TS_ASSERT(!scheduler.isRunning(id));
	}

	void setUp() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.initialize(error));
	}
	void test_native_active_trace_constraints() {
		struct Sample {
			float start;
			float zeroResume;
			float childElapsed;
			float parentElapsed;
		};
		const Sample samples[] = {
			{.328000009f, .406000018f, .119998515f, .801006138f}, // active
			{.314999998f, .375999987f, .119998664f, .801008999f}  // repeat
		};
		for (const Sample &sample : samples) {
			const Common::String log = replayActiveTrace(sample.start, sample.zeroResume, true);
			const char *mismatch = activeTraceMismatch(log);
			TSM_ASSERT(mismatch ? mismatch : "", mismatch == nullptr);
			TS_ASSERT_DIFFERS(event(log, "poll:0"), Common::String::npos);
			float elapsed = 0;
			TS_ASSERT(scheduler.readNumber("pollElapsed", elapsed));
			TS_ASSERT_DELTA(elapsed, .03f, .000002f);
			for (const char *lane : {"A", "B", "parent"}) {
				const Common::String startName = Common::String(lane) + "Start";
				const Common::String endName = Common::String(lane) + "End";
				float start = 0;
				float end = 0;
				TS_ASSERT(scheduler.readNumber(startName.c_str(), start));
				TS_ASSERT(scheduler.readNumber(endName.c_str(), end));
				const bool parent = strcmp(lane, "parent") == 0;
				TS_ASSERT_DELTA(end - start, parent ? .8f : .12f, .000002f);
				// Native samples include frame quantization and observer work.
				// The parent sample starts at the observed watcher completion.
				TS_ASSERT_DELTA(end - start, parent ? sample.parentElapsed : sample.childElapsed, .002f);
			}
		}
		const Common::String divergent = replayActiveTrace(.328000009f, .406000018f, false);
		TS_ASSERT_DIFFERS(event(divergent, "victim-resumed:0"), Common::String::npos);
		const char *mismatch = activeTraceMismatch(divergent);
		TS_ASSERT(mismatch);
		if (mismatch)
			TS_ASSERT_EQUALS(Common::String(mismatch), "victim cancellation");
	}

	void test_native_counterbalanced_trace_constraints() {
		const float times[] = {
			.318000018f, .318000018f, .383000016f, .384000003f, .384999990f,
			.387999982f, .389999986f, .390999973f, .391999960f
		};
		const char *source = R"lua(
			local function lateChild()
				mark('late-child-enter')
				Yield()
				mark('late-child-resumed')
			end
			local function resumedParent()
				Yield()
				mark('resumed-parent')
				lateHandle=ThreadStart(lateChild)
				mark('late-child-handle', type(lateHandle), ThreadIsRunning(lateHandle))
				mark('late-kill', ThreadKill(lateHandle))
				mark('late-child-now', ThreadIsRunning(lateHandle))
			end
			local function lane(name, parity)
				for slot=1,8 do
					local pair=name..slot
					local op='S'
					if math.mod(slot+math.floor((slot-1)/2),2)==parity then op='Y' end
					_G[pair..'Start']=GetTotalTime()
					mark(pair..' before', op)
					if op=='Y' then mark(pair..' after', op, Yield())
					else mark(pair..' after', op, Sleep(0)) end
					_G[pair..'End']=GetTotalTime()
				end
			end
			ThreadStart(resumedParent)
			ThreadStart(lane, 'A', 1)
			ThreadStart(lane, 'B', 0)
		)lua";
		TS_ASSERT(scheduler.dispatch(times[0], 5000).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored(Common::String(traceRecorder()) + source,
			"counterbalanced-probe", 5000, id).status == Status::Complete);
		for (int pass = 1; pass <= 8; ++pass)
			TS_ASSERT(scheduler.dispatch(times[pass], 5000).status == (pass == 8 ? Status::Complete : Status::Yielded));
		TS_ASSERT(scheduler.dispatch(.918993235f, 5000).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("mark('late-child-later', ThreadIsRunning(lateHandle))",
			"counterbalanced-probe-check", 5000, id).status == Status::Complete);
		Common::String log;
		TS_ASSERT(scheduler.readString("trace", log));
		TS_ASSERT(before(log, "resumed-parent:0", "late-child-enter:0"));
		TS_ASSERT(before(log, "late-child-enter:0", "late-child-handle:2:table:true"));
		TS_ASSERT(before(log, "late-child-handle:2:table:true", "late-kill:0"));
		TS_ASSERT(before(log, "late-kill:0", "late-child-now:1:false"));
		TS_ASSERT(before(log, "late-child-now:1:false", "late-child-later:1:false"));
		TS_ASSERT_EQUALS(event(log, "late-child-resumed:0"), Common::String::npos);
		const char *operations[] = {"YSSYYSSY", "SYYSSYYS"};
		for (int slot = 1; slot <= 8; ++slot) {
			float starts[2] = {}, ends[2] = {};
			for (int lane = 0; lane < 2; ++lane) {
				const Common::String name = Common::String::format("%c%d", 'A' + lane, slot);
				const Common::String pre = Common::String::format("%s before:1:%c", name.c_str(), operations[lane][slot - 1]);
				const Common::String post = Common::String::format("%s after:1:%c", name.c_str(), operations[lane][slot - 1]);
				TSM_ASSERT(post.c_str(), before(log, pre.c_str(), post.c_str()));
				TS_ASSERT(scheduler.readNumber((name + "Start").c_str(), starts[lane]));
				TS_ASSERT(scheduler.readNumber((name + "End").c_str(), ends[lane]));
			}
			TS_ASSERT_EQUALS(starts[0], starts[1]);
			TS_ASSERT_EQUALS(ends[0], ends[1]);
			TS_ASSERT_DELTA(ends[0] - starts[0], times[slot] - times[slot - 1], .000002f);
		}
	}

	void test_nested_tasks_and_creation_order() {
		const char *source =
			"function count(...) return arg.n end log='a' h=ThreadStart(function(...) assert(arg.n==4 and arg[1]==7 and arg[2]==nil and arg[3]==9 and arg[4]==nil) "
			"log=log..'b' assert(count(Sleep(0))==0) log=log..'d' end,7,nil,9,nil) "
			"assert(type(h)=='table' and ThreadIsRunning(h)) assert(count(Yield())==0) log=log..'c'";
		TS_ASSERT(scheduler.startAuthored(source, "parent", 1000, id).status == Status::Yielded);
		Common::String log;
		TS_ASSERT(scheduler.readString("log", log));
		TS_ASSERT_EQUALS(log, "ab");
		TS_ASSERT(scheduler.dispatch(0, 1000).status == Status::Complete);
		TS_ASSERT(scheduler.readString("log", log));
		TS_ASSERT_EQUALS(log, "abcd");
		TS_ASSERT(!scheduler.isRunning(id));
	}
	void test_sleep_snapshot_and_new_child() {
		const char *source =
			"function inner() Sleep(.5) end "
			"ThreadStart(function() inner() t=GetTotalTime() h=ThreadStart(function() Yield() done=1 end) end)";
		TS_ASSERT(scheduler.startAuthored(source, "sleep", 500, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(.25f, 500).status == Status::Yielded);
		float number = 0;
		TS_ASSERT(!scheduler.readNumber("t", number));
		TS_ASSERT(scheduler.dispatch(.5f, 500).status == Status::Yielded);
		TS_ASSERT(scheduler.readNumber("t", number));
		TS_ASSERT_EQUALS(number, .5f);
		TS_ASSERT(!scheduler.readNumber("done", number));
		TS_ASSERT(scheduler.dispatch(.5f, 500).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("done", number));
	}
	void test_kill_before_turn_and_collect_stopped_stacks() {
		const char *source =
			"weak=setmetatable({}, {__mode='v'}) "
			"h=ThreadStart(function() local x={} weak[1]=x Yield() error('resumed after kill') end) "
			"h.id=3 collectgarbage() assert(weak[1] and ThreadIsRunning(h)) "
			"function count(...) return arg.n end "
			"assert(count(ThreadKill(h))==0 and not ThreadIsRunning(h)) "
			"local k=ThreadStart(function() local y={} weak[2]=y end) assert(not ThreadIsRunning(k)) "
			"k.payload={} weak[3]=k.payload k=nil collectgarbage() "
			"assert(not weak[1] and not weak[2] and not weak[3])";
		TS_ASSERT(scheduler.startAuthored(source, "gc", 5000, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("Yield() ThreadKill(victim)", "killer", 100, id).status == Status::Yielded);
		TS_ASSERT(scheduler.startAuthored("victim=ThreadStart(function() Yield() error('killed') end)", "victim", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
	}
	void testActiveTaskCanCancelItselfBeforeCleaningUp() {
		TS_ASSERT(scheduler.startAuthored(R"lua(
			me=ThreadStart(function()
				Yield()
				ThreadKill(me)
				assert(not ThreadIsRunning(me))
				cleanedUp=true
				Yield()
				error('resumed cancelled task')
			end)
		)lua", "self-kill", 1000, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 1000).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(1, 1000).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("assert(cleanedUp and not ThreadIsRunning(me))", "check", 500, id).status == Status::Complete);
	}
	void testNestedTaskCanCancelParentWithoutLosingTheRunningStack() {
		TS_ASSERT(scheduler.startAuthored(R"lua(
			parent=ThreadStart(function()
				Yield()
				ThreadStart(function() ThreadKill(parent) end)
				assert(not ThreadIsRunning(parent))
				done=true
				Yield()
				error('resumed cancelled parent')
			end)
		)lua", "parent-kill", 1000, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 1000).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(1, 1000).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("assert(done and not ThreadIsRunning(parent))", "check", 500, id).status == Status::Complete);
	}
	void test_invalid_handles_time_and_sleep() {
		TS_ASSERT(scheduler.startAuthored("assert(not pcall(ThreadKill, {}) and not pcall(ThreadIsRunning,7)) "
			"assert(not pcall(Sleep,0/0) and not pcall(Sleep,-1) and not pcall(Sleep,1/0) and not pcall(Sleep,'1'))", "invalid", 2000, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(-1, 100).status == Status::RuntimeError);
		TS_ASSERT(scheduler.dispatch(std::numeric_limits<float>::infinity(), 100).status == Status::RuntimeError);
		TS_ASSERT(scheduler.dispatch(std::numeric_limits<float>::quiet_NaN(), 100).status == Status::RuntimeError);
		TS_ASSERT(scheduler.dispatch(1, 100).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::RuntimeError);
	}
	void test_reset_ids_and_guest_chunk() {
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.startAuthored("Yield()", "first", 100, id).status == Status::Yielded);
		uint32 old = id;
		TS_ASSERT(scheduler.cancel(id, error));
		TS_ASSERT(scheduler.cancel(id, error));
		scheduler.reset();
		TS_ASSERT(scheduler.initialize(error));
		TS_ASSERT(scheduler.startChunk(TelltaleFixtures::guestChunk(), "guest", 100, id).status == Status::Complete);
		TS_ASSERT_DIFFERS(old, id);
		TS_ASSERT(!scheduler.cancel(old, error));
		TS_ASSERT_EQUALS(error.code, "scheduler.taskId");
		TS_ASSERT(scheduler.startAuthored("assert(_G[string.char(120,0,121)]==42)", "read", 100, id).status == Status::Complete);
	}
	void test_nested_budget_and_sticky_cancel() {
		const char *source = "pcall(ThreadStart,function() local n=0 for i=1,10000 do n=n+1 end end) leaked=1";
		TS_ASSERT(scheduler.startAuthored("Yield() error('sibling survived')", "sibling", 100, id).status == Status::Yielded);
		uint32 sibling = id;
		TS_ASSERT(scheduler.startAuthored(source, "budget", 70, id).status == Status::BudgetExceeded);
		TS_ASSERT(!scheduler.isRunning(sibling));
		int polls = 0;
		scheduler.setCancelPoll([](void *context) { return ++*static_cast<int *>(context) == 2; }, &polls);
		TS_ASSERT(scheduler.startAuthored(source, "cancel", 1100, id).status == Status::Cancelled);
		TS_ASSERT_EQUALS(polls, 2);
		float leaked = 0;
		TS_ASSERT(!scheduler.readNumber("leaked", leaked));
		scheduler.setCancelPoll(nullptr, nullptr);
		TS_ASSERT(scheduler.startAuthored("ok=1", "reuse", 50, id).status == Status::Complete);
	}
	void test_sibling_failure_and_depth_limit() {
		TS_ASSERT(scheduler.startAuthored("Yield() error('broken')", "broken", 100, id).status == Status::Yielded);
		TS_ASSERT(scheduler.startAuthored("Yield() unexpected=1", "sibling", 100, id).status == Status::Yielded);
		const auto result = scheduler.dispatch(0, 100);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.resource, "broken");
		TS_ASSERT(!scheduler.isRunning(id));
		TS_ASSERT(scheduler.startAuthored("function deep() ThreadStart(deep) end deep()", "depth", 10000, id).status == Status::RuntimeError);
	}
	void test_task_cap() {
		TS_ASSERT(scheduler.startAuthored("local function f() end for i=1,4095 do ThreadStart(f) end", "cap", 100000, id).status == Status::Complete);
		TS_ASSERT_EQUALS(scheduler.startAuthored("", "overflow", 10, id).error.code, "scheduler.taskLimit");
	}
	void test_protected_root_and_handle_allocation_refusal() {
		size_t previous = Telltale::constrainScheduler(scheduler, 0);
		auto root = scheduler.startAuthored("", "root", 100, id);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT_EQUALS(root.error.code, "scheduler.allocate");
		TS_ASSERT_EQUALS(root.error.resource, "root");
		TS_ASSERT(Telltale::installSchedulerLimit(scheduler));
		auto handle = scheduler.startAuthored("local function child() end limitNextThread() ThreadStart(child)", "handle", 100, id);
		Telltale::constrainScheduler(scheduler, previous);
		TS_ASSERT_EQUALS(handle.error.detail, "Could not create task handle");
		TS_ASSERT_EQUALS(handle.error.resource, "handle");
		TS_ASSERT(scheduler.startAuthored("collectgarbage()", "reuse", 100, id).status == Status::Complete);
	}
	void test_unmanaged_coroutine_cannot_suspend_creator() {
		const char *source = "local co=coroutine.create(function() Sleep(20) end) "
			"local ok,why=coroutine.resume(co) assert(not ok and string.find(why,'outside a managed task')) "
			"assert(not pcall(Sleep,30)) Yield() done=1";
		TS_ASSERT(scheduler.startAuthored(source, "unmanaged", 500, id).status == Status::Yielded);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
		float done = 0;
		TS_ASSERT(scheduler.readNumber("done", done));
	}
	void test_two_children_share_one_budget() {
		const char *body = "function work() local n=0 for i=1,20 do n=n+1 end end ";
		Common::String once = Common::String(body) + "ThreadStart(work)";
		TS_ASSERT(scheduler.startAuthored(once, "one", 75, id).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored(once + " ThreadStart(work)", "two", 75, id).status == Status::BudgetExceeded);
	}
	void test_guest_budget_location() {
		auto result = scheduler.startChunk(TelltaleFixtures::guestChunk(), "guest", 1, id);
		TS_ASSERT(result.status == Status::BudgetExceeded);
		TS_ASSERT_EQUALS(result.error.resource, "guest");
		TS_ASSERT_EQUALS(result.error.prototype, 0U);
		TS_ASSERT_EQUALS(result.error.pc, 1U);
	}
	void test_native_function_entry() {
		const char *source = "h=ThreadStart(Yield) assert(ThreadIsRunning(h)) "
			"assert(not ThreadIsRunning(ThreadStart(assert,true,nil)))";
		TS_ASSERT(scheduler.startAuthored(source, "native", 500, id).status == Status::Complete);
		TS_ASSERT(scheduler.dispatch(0, 100).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("assert(not ThreadIsRunning(h))", "stopped", 100, id).status == Status::Complete);
	}
	void test_host_cancel_while_all_tasks_sleep() {
		TS_ASSERT(scheduler.startAuthored("Sleep(20)", "asleep", 100, id).status == Status::Yielded);
		scheduler.setCancelPoll([](void *) { return true; }, nullptr);
		auto result = scheduler.dispatch(1, 100);
		TS_ASSERT(result.status == Status::Cancelled);
		TS_ASSERT_EQUALS(result.error.resource, "asleep");
		TS_ASSERT(!scheduler.isRunning(id));
	}
	void test_cross_resource_interruption_location() {
		TS_ASSERT(scheduler.startChunk(crossResourceChunk(true), "definitions", 50, id).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("collectgarbage()", "gc", 50, id).status == Status::Complete);
		for (bool child : {false, true}) {
			const auto bytes = crossResourceChunk(false, child);
			auto budget = scheduler.startChunk(bytes, "caller", 30, id);
			TS_ASSERT(budget.status == Status::BudgetExceeded);
			TS_ASSERT_EQUALS(budget.error.resource, "definitions");
			TS_ASSERT_EQUALS(budget.error.prototype, 1U);
			TS_ASSERT_EQUALS(budget.error.pc, 0U);
			int polls = 0;
			scheduler.setCancelPoll([](void *context) { return ++*static_cast<int *>(context) == 2; }, &polls);
			auto cancel = scheduler.startChunk(bytes, "caller", 530, id);
			TS_ASSERT(cancel.status == Status::Cancelled);
			TS_ASSERT_EQUALS(cancel.error.resource, "definitions");
			TS_ASSERT_EQUALS(cancel.error.prototype, 1U);
			TS_ASSERT_EQUALS(cancel.error.pc, 0U);
			scheduler.setCancelPoll(nullptr, nullptr);
		}
		scheduler.setCancelPoll([](void *) { return true; }, nullptr);
		auto before = scheduler.startChunk(crossResourceChunk(false), "caller", 530, id);
		TS_ASSERT(before.status == Status::Cancelled);
		TS_ASSERT_EQUALS(before.error.resource, "caller");
		TS_ASSERT_EQUALS(before.error.prototype, 0xffffffffU);
		TS_ASSERT_EQUALS(before.error.pc, 0xffffffffU);
	}
	void test_rethrow_first_dependency_after_second_and_gc() {
		const char *sites[] = {"first-site", "second-site"};
		for (uint i = 0; i < ARRAYSIZE(sites); ++i) {
			TS_ASSERT(scheduler.startChunk(crossResourceChunk(true, false, "LoadScript"), sites[i], 100, id).status == Status::Complete);
			const auto capture = Common::String::format("local ok,why=pcall(spin) assert(not ok) failures[%u]=why spin=nil", i + 1);
			TS_ASSERT(scheduler.startAuthored("failures=failures or {} " + capture, "capture", 300, id).status == Status::Complete);
		}
		auto result = scheduler.startAuthored("collectgarbage() error(failures[1])", "rethrow", 300, id);
		TS_ASSERT(result.status == Status::MissingDependency);
		TS_ASSERT_EQUALS(result.error.detail, "LoadScript");
		TS_ASSERT_EQUALS(result.error.resource, "first-site");
		TS_ASSERT_EQUALS(result.error.prototype, 1U);
		TS_ASSERT_EQUALS(result.error.pc, 1U);
	}

	void test_cross_resource_errors_and_suspended_child_identity() {
		for (const char *callee : {"LoadScript", "unknownGlobal"}) {
			TS_ASSERT(scheduler.startChunk(crossResourceChunk(true, false, callee), "defines", 100, id).status == Status::Complete);
			auto result = scheduler.startChunk(crossResourceChunk(false, true), "starts", 100, id);
			TS_ASSERT(result.status == (strcmp(callee, "LoadScript") == 0 ? Status::MissingDependency : Status::RuntimeError));
			TS_ASSERT_EQUALS(result.error.resource, "defines");
			TS_ASSERT_EQUALS(result.error.prototype, 1U);
			TS_ASSERT_EQUALS(result.error.pc, 1U);
		}
		TS_ASSERT(scheduler.startChunk(crossResourceChunk(true, false, "LoadScript"), "discarded", 100, id).status == Status::Complete);
		auto saved = scheduler.startAuthored("local ok,why=pcall(spin) spin=nil collectgarbage() error(why)", "catch", 300, id);
		TS_ASSERT(saved.status == Status::MissingDependency);
		TS_ASSERT_EQUALS(saved.error.resource, "discarded");
		TS_ASSERT_EQUALS(saved.error.prototype, 1U);
		TS_ASSERT_EQUALS(saved.error.pc, 1U);
		TS_ASSERT(scheduler.startAuthored("function sleeper() Sleep(10) end", "library", 100, id).status == Status::Complete);
		TS_ASSERT(scheduler.startAuthored("ThreadStart(sleeper)", "caller", 100, id).status == Status::Complete);
		scheduler.setCancelPoll([](void *) { return true; }, nullptr);
		auto before = scheduler.dispatch(0, 100);
		TS_ASSERT(before.status == Status::Cancelled);
		TS_ASSERT_EQUALS(before.error.resource, "library");
		TS_ASSERT_EQUALS(before.error.pc, 0xffffffffU);
	}
	void test_start_global_enters_once_with_zero_arguments() {
		TS_ASSERT(scheduler.startAuthored("calls=0 function LogicInit(...) calls=calls+1 argc=arg.n end", "definitions", 200, id).status == Status::Complete);
		const auto result = scheduler.startGlobal("LogicInit", 200, id);
		TS_ASSERT(result.status == Status::Complete);
		TS_ASSERT_DIFFERS(id, 0U);
		TS_ASSERT(!scheduler.isRunning(id));
		float calls = 0, argc = -1;
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT(scheduler.readNumber("argc", argc));
		TS_ASSERT_EQUALS(calls, 1);
		TS_ASSERT_EQUALS(argc, 0);
		TS_ASSERT(scheduler.dispatch(0, 200).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 1);
	}
	void test_start_global_yield_resumes_and_can_be_cancelled() {
		TS_ASSERT(scheduler.startAuthored("calls=0 function LogicInit(...) calls=calls+1 Yield() calls=calls+1 end", "definitions", 200, id).status == Status::Complete);
		TS_ASSERT(scheduler.startGlobal("LogicInit", 200, id).status == Status::Yielded);
		uint32 first = id;
		TS_ASSERT(scheduler.isRunning(first));
		float calls = 0;
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 1);
		TS_ASSERT(scheduler.dispatch(0, 200).status == Status::Complete);
		TS_ASSERT(!scheduler.isRunning(first));
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 2);
		TS_ASSERT(scheduler.startGlobal("LogicInit", 200, id).status == Status::Yielded);
		TS_ASSERT_DIFFERS(id, first);
		Telltale::Diagnostic error;
		TS_ASSERT(scheduler.cancel(id, error));
		TS_ASSERT(!scheduler.isRunning(id));
		TS_ASSERT(scheduler.dispatch(0, 200).status == Status::Complete);
		TS_ASSERT(scheduler.readNumber("calls", calls));
		TS_ASSERT_EQUALS(calls, 3);
	}
	void test_start_global_sleeping_callback_poll_cancel_uses_defining_resource() {
		TS_ASSERT(scheduler.startAuthored("function LogicInit() Sleep(20) end", "callback-source", 200, id).status == Status::Complete);
		TS_ASSERT(scheduler.startGlobal("LogicInit", 200, id).status == Status::Yielded);
		const uint32 callback = id;
		scheduler.setCancelPoll([](void *) { return true; }, nullptr);
		const auto result = scheduler.dispatch(1, 200);
		TS_ASSERT(result.status == Status::Cancelled);
		TS_ASSERT_EQUALS(result.error.resource, "callback-source");
		TS_ASSERT_EQUALS(result.error.pc, 0xffffffffU);
		TS_ASSERT(!scheduler.isRunning(callback));
	}
	void test_start_global_rejects_invalid_and_nonfunction_names_without_task() {
		TS_ASSERT(scheduler.startAuthored("NotFunction=7", "definitions", 100, id).status == Status::Complete);
		uint32 prior = id;
		for (const Common::String &name : {Common::String(), Common::String("Missing"), Common::String("NotFunction")}) {
			id = 123;
			const auto result = scheduler.startGlobal(name, 100, id);
			TS_ASSERT(result.status == Status::RuntimeError);
			TS_ASSERT(!result.error.code.empty());
			TS_ASSERT_EQUALS(result.error.resource, name);
			TS_ASSERT_EQUALS(id, 0U);
		}
		TS_ASSERT(scheduler.startGlobal("GetTotalTime", 100, id).status == Status::Complete);
		TS_ASSERT_EQUALS(id, prior + 1);
	}
	void test_start_global_preserves_guest_error_location_and_budget() {
		TS_ASSERT(scheduler.startChunk(crossResourceChunk(true, false, "LoadScript"), "callback-source", 100, id).status == Status::Complete);
		auto result = scheduler.startGlobal("spin", 100, id);
		TS_ASSERT(result.status == Status::MissingDependency);
		TS_ASSERT_EQUALS(result.error.detail, "LoadScript");
		TS_ASSERT_EQUALS(result.error.resource, "callback-source");
		TS_ASSERT_EQUALS(result.error.prototype, 1U);
		TS_ASSERT_EQUALS(result.error.pc, 1U);
		TS_ASSERT(!scheduler.isRunning(id));
		TS_ASSERT(scheduler.startChunk(crossResourceChunk(true, false, "unknownGlobal"), "runtime-source", 100, id).status == Status::Complete);
		result = scheduler.startGlobal("spin", 100, id);
		TS_ASSERT(result.status == Status::RuntimeError);
		TS_ASSERT_EQUALS(result.error.resource, "runtime-source");
		TS_ASSERT_EQUALS(result.error.prototype, 1U);
		TS_ASSERT_EQUALS(result.error.pc, 1U);
		TS_ASSERT(!scheduler.isRunning(id));
		TS_ASSERT(scheduler.startChunk(crossResourceChunk(true), "budget-source", 100, id).status == Status::Complete);
		result = scheduler.startGlobal("spin", 30, id);
		TS_ASSERT(result.status == Status::BudgetExceeded);
		TS_ASSERT_EQUALS(result.error.resource, "budget-source");
		TS_ASSERT_EQUALS(result.error.prototype, 1U);
		TS_ASSERT(!scheduler.isRunning(id));
	}
};
