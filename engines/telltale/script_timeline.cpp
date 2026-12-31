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


#include "common/debug.h"
#include "telltale/script_scheduler.h"
#include "telltale/lua50/lauxlib.h"

namespace Telltale {
using namespace Lua50;

namespace {

const uint64 kIdle = CinematicChannel::kIdle;
const uint64 kIdleFace = CinematicChannel::kIdleFace;
const uint64 kContribution = 0x9bd341586e7fb5f6ULL;
const uint64 kPosition = 0xa1fb3b4404d8c439ULL;
const uint64 kRotation = 0x53f29be330d2d613ULL;
const uint64 kTriggerEnabled = 0xc29a3430ddc312eaULL;

} // End of anonymous namespace

const uint64 ScriptScheduler::kActionVisible;

bool ScriptScheduler::mirroredTimelineTarget(const CinematicTarget &target, const CinematicTarget &bound,
											 const Common::Array<CinematicResource> &resources) {
	if (target.parent != bound.parent || target.joint != bound.joint || target.sceneAnchor != bound.sceneAnchor ||
	    target.offset.x != bound.offset.x || target.offset.y != bound.offset.y || target.offset.z != bound.offset.z ||
	    target.rotation.x != bound.rotation.x || target.rotation.y != bound.rotation.y ||
	    target.rotation.z != bound.rotation.z || target.rotation.w != bound.rotation.w)
		return false;
	bool hasNestedChore = false;
	for (uint index : target.resources) {
		if (index >= resources.size())
			return false;
		const auto &resource = resources[index];
		if (resource.type == CinematicResource::kInline || resource.type == CinematicResource::kSound)
			continue;
		if (resource.type != CinematicResource::kChore ||
		    Common::find(bound.resources.begin(), bound.resources.end(), index) == bound.resources.end())
			return false;
		hasNestedChore = true;
	}
	return hasNestedChore;
}

bool ScriptScheduler::bindTimeline(Timeline &timeline, const ChoreDefinition &chore, Diagnostic &error, AgentObject *replacement) {
	Timeline staged;
	if (!staged.clip.parse(chore, error))
		return false;
	for (const auto &resource : staged.clip.resources()) {
		if (resource.type == CinematicResource::kSound || resource.type == CinematicResource::kLanguage)
			staged.hasSound = true;
	}
	if (staged.hasSound && !staged.sounds.load(*_resources, staged.clip, error))
		return false;
	const auto &targets = staged.clip.targets();
	for (uint i = 0; i < targets.size(); ++i) {
		const Common::String &name = targets[i].name;
		uint scene, agent;
		if (replacement && name.equalsIgnoreCase("default")) {
			scene = replacement->scene;
			agent = replacement->agent;
		} else if (!activeAgent(name.c_str(), name.size(), scene, agent)) {
			bool mirrored = false;
			for (const auto &candidate : targets) {
				uint boundScene, boundAgent;
				if (candidate.name.equalsIgnoreCase(name) ||
				    !activeAgent(candidate.name.c_str(), candidate.name.size(), boundScene, boundAgent))
					continue;
				if (mirroredTimelineTarget(targets[i], candidate, staged.clip.resources())) {
					mirrored = true;
					break;
				}
			}
			if (mirrored)
				continue;
			// A chore can animate a virtual target without a scene object
			// (for example, a gaze marker or a runtime shadow). Its own
			// keys remain available through the clip for dependent tracks.
			bool virtualTarget = true;
			// Multi-actor clips can also retain the unassigned "default"
			// slot from an embedded gesture alongside its named bindings.
			const bool slot = targets.size() > 1 && name.equalsIgnoreCase("default");
			// Scene-wide audio shares the camera target. Its cues are
			// sampled by the mixer independently of actor bindings.
			const bool global = name.hasSuffixIgnoreCase(".scene");
			for (uint index : targets[i].resources) {
				const auto type = staged.clip.resources()[index].type;
				virtualTarget &= type == CinematicResource::kInline || (slot && type == CinematicResource::kChore) ||
				                 (global && type == CinematicResource::kSound);
			}
			if (virtualTarget)
				continue;
			error.code = "chore.target";
			error.resource = chore.filename;
			error.detail = "Unknown timeline agent " + name;
			return false;
		}
		AgentObject *object = agentObject(scene, agent);
		MenuValue value;
		if ((staged.clip.sample(name, kPosition, 0, value) || staged.clip.sample(name, kRotation, 0, value)) &&
				!initPosition(*object, error))
			return false;
		for (uint64 key : {kIdle, kIdleFace}) {
			if (!staged.clip.heldKey(i, key, 0))
				continue;
			if (!resolveProperties(*object, error))
				return false;
			const auto current = object->properties.entries.find(key);
			if (current != object->properties.entries.end() && current->_value.type != PropertyValue::kAnimOrChore) {
				error.code = "chore.property";
				error.resource = name;
				error.detail = "Expected an animation or chore for the idle";
				return false;
			}
		}
		if (staged.clip.targetHasPose(i))
			++object->poseEpoch;
		staged.bindings.push_back({i, object, object->poseEpoch});
	}
	timeline = Common::move(staged);
	debug(6, "Telltale bound timeline %s", chore.filename.c_str());
	return true;
}

const ScriptScheduler::IdleAudio *ScriptScheduler::idleAudio(const Common::String &file, Diagnostic &error) {
	const auto it = _idleSounds.find(file);
	if (it != _idleSounds.end())
		return &it->_value;

	auto cacheSilence = [&]() -> const IdleAudio * {
		if (_idleSounds.size() >= 256) {
			error.code = "chore.idle_audio";
			error.resource = file;
			error.detail = "Idle sound index limit exceeded";
			return nullptr;
		}
		error.clear();
		IdleAudio silent;
		silent.index = _idleSounds.size() + 1;
		_idleSounds[file] = Common::move(silent);
		return &_idleSounds[file];
	};

	ChoreDefinition chore;
	if (!ChoreReader::load(*_resources, file, chore, error)) {
		// The visual idle loader reports and caches the same missing layer.
		// Cache silence here so audio indexing cannot abort the scene first.
		if (error.code == "missing_resource")
			return cacheSilence();
		return nullptr;
	}
	if (_idleSounds.size() >= 256 || chore.bytes.size() > 16 * 1024 * 1024 - _idleAudioBytes) {
		error.code = "chore.idle_audio";
		error.resource = file;
		error.detail = "Idle sound index limit exceeded";
		return nullptr;
	}
	IdleAudio staged;
	Cinematic clip;
	if (clip.parse(chore, error)) {
		for (const auto &resource : clip.resources()) {
			if (resource.type != CinematicResource::kSound && resource.type != CinematicResource::kLanguage)
				continue;
			if (!staged.sounds.load(*_resources, clip, error))
				return nullptr;
			staged.duration = clip.duration();
			break;
		}
	} else {
		// The motion player reports unsupported idles and skips them.
		// Cache silence as well, so a frame never retries the same file.
		error.clear();
	}
	_idleAudioBytes += chore.bytes.size();
	staged.index = _idleSounds.size() + 1;
	auto &entry = _idleSounds[file];
	entry = Common::move(staged);
	return &entry;
}

bool ScriptScheduler::updateCues(Diagnostic &error) {
	_activeCues.clear();
	Common::Array<CinematicCue> sounds;
	auto collect = [&](const CinematicSound &audio, const Timeline *timeline, const AgentObject *owner,
	                   uint scene, uint32 id, float time, bool paused, float contribution = 1.0f) {
		if (scene >= _scenes.size() || !_scenes[scene].active)
			return true;
		if (!audio.sample(time, sounds) || sounds.size() > 256 - _activeCues.size()) {
			error.code = "chore.audio";
			error.resource = _scenes[scene].name;
			error.detail = "Cannot sample the active sound tracks";
			return false;
		}
		for (auto &sample : sounds) {
			_activeCues.emplace_back();
			auto &cue = _activeCues.back();
			static_cast<CinematicCue &>(cue) = Common::move(sample);
			// Controller fades are part of the cue's source gain. The mixer then
			// applies the global music/effects level once, as it does for all cues.
			cue.gain *= contribution;
			cue.playback = id;
			cue.age = time - cue.start;
			cue.speed = paused ? 0 : _scenes[scene].timeScale * (owner ? owner->idleClock.rate() : 1);
			if (cue.type == CinematicCue::kSpeech) {
				if (timeline) {
					for (const auto &binding : timeline->bindings) {
						if (binding.target == cue.targetIndex) {
							cue.actorScene = binding.object->scene;
							cue.actor = binding.object->agent;
							break;
						}
					}
				} else if (cue.target.equalsIgnoreCase("default")) {
					cue.actorScene = owner->scene;
					cue.actor = owner->agent;
				} else {
					uint targetScene, target;
					if (activeAgent(cue.target.c_str(), cue.target.size(), targetScene, target) && targetScene == scene) {
						cue.actorScene = scene;
						cue.actor = target;
					}
				}
				if (cue.actorScene == 0xffffffff) {
					error.code = "chore.speaker";
					error.resource = cue.target;
					error.detail = "Speech cue has no bound actor";
					return false;
				}
			}
		}
		return true;
	};
	for (const auto &dialog : _dialogs) {
		if (dialog.started && !dialog.cancelled && dialog.timeline.hasSound &&
		    !collect(dialog.timeline.sounds, &dialog.timeline, nullptr, dialog.scene, dialog.id, dialog.elapsed, false))
			return false;
	}
	// A cue keeps its identity when earlier controllers finish and retire.
	for (const auto &controller : _controllers) {
		if (!controller.stopped && controller.time < controller.length && controller.timeline.hasSound &&
		    !collect(controller.timeline.sounds, &controller.timeline, nullptr, controller.clockScene(), controller.playback,
		             controller.time, controller.paused, controller.contribution))
			return false;
	}
	// An idle can animate a whole scene. Sample it once for its owner,
	// not once for every character and object named in its target list.
	for (auto &object : _agentObjects) {
		if (!object.loaded || object.scene >= _scenes.size())
			continue;
		const auto &scene = _scenes[object.scene];
		if (!scene.active || !scene.world)
			continue;
		auto idle = object.properties.entries.find(kIdle);
		if (idle == object.properties.entries.end() || idle->_value.type != PropertyValue::kAnimOrChore ||
		    idle->_value.secondary.empty()) {
			object.idleSound = 0;
			continue;
		}
		const auto *audio = idleAudio(idle->_value.secondary, error);
		if (!audio)
			return false;
		if (!audio->duration) {
			object.idleSound = 0;
			continue;
		}
		const float elapsed = object.idleClock.elapsed(scene.elapsed, audio->duration);
		const float phase = fmodf(elapsed, audio->duration);
		const float cycle = floor(elapsed / (double)audio->duration);
		if (audio->index != object.idleSound || cycle != object.idleCycle) {
			object.idlePlayback = 0xa0000000U | (++_nextIdlePlayback & 0x0fffffffU);
			object.idleSound = audio->index;
		}
		object.idleCycle = cycle;
		if (!collect(audio->sounds, nullptr, &object, object.scene, object.idlePlayback, phase, false))
			return false;
	}

	// Menu layers have independent clocks, and the light transition may
	// outlast the blocking camera track. Keep their playback IDs separate
	// from both dialog IDs and the bounded controller slots.
	auto menuSounds = [&](const MenuTimeline &timeline, float seconds, uint32 playback) {
		if (!timeline.sampleSounds(seconds, sounds) || sounds.size() > 256 - _activeCues.size()) {
			error.code = "chore.menu_audio";
			error.resource = "ui_menu";
			error.detail = "Cannot sample the menu sound tracks";
			return false;
		}
		for (auto &sample : sounds) {
			_activeCues.emplace_back();
			auto &cue = _activeCues.back();
			static_cast<CinematicCue &>(cue) = Common::move(sample);
			cue.playback = 0x90000000 | playback;
			cue.age = seconds - cue.start;
		}
		return true;
	};
	return updateWalking(error) && (!_menu.task || menuSounds(_menu.timeline, _menu.elapsed, _menu.playback)) &&
	       (!_submenu.task || menuSounds(_submenu.timeline, _submenu.elapsed, _submenu.playback)) &&
	       (_transitionElapsed >= _transition.duration() || menuSounds(_transition, _transitionElapsed, _transitionPlayback));
}

void ScriptScheduler::queueTimelineProperty(AgentObject &owner, uint64 key, const MenuValue &value) {
	// Stateful switches take the last sampled value. An effect handle can
	// fire and reset several times between frames. Keep those edges in order.
	if (value.type != MenuValue::kString) {
		for (auto &item : _timelineProperties) {
			if (item.owner == &owner && item.key == key) {
				item.value = value;
				return;
			}
		}
	}
	_timelineProperties.push_back({&owner, key, value});
}

// Sample all layers before calling into Lua. A notification can itself
// resume a controller, remove its registration or start another chore.
bool ScriptScheduler::notifyTimeline(uint32 budget, Diagnostic &error) {
	Common::Array<TimelineProperty> pending;
	pending.swap(_timelineProperties);
	for (const auto &item : pending) {
		if (!_scenes[item.owner->scene].active)
			continue;
		WorldEvent event;
		event.kind = WorldEvent::kProperty;
		event.flag = item.value.boolean;
		Common::Array<Common::String> callbacks;
		for (const auto &entry : _keyCallbacks) {
			if (entry.owner == item.owner && entry.key == item.key) {
				event.property = entry.property;
				callbacks.push_back(entry.name);
			}
		}
		for (const auto &entry : _multiKeyCallbacks)
			if (entry.owner == item.owner && entry.keys.contains(item.key))
				callbacks.push_back(entry.name);
		if (item.key == kTriggerEnabled)
			event.property = "Trigger Enabled";
		else if (callbacks.empty())
			continue;
		if (!resolveProperties(*item.owner, error))
			return false;
		const bool string = item.value.type == MenuValue::kString;
		const bool command = item.key == CinematicChannel::kScriptCommand && string;
		const auto type = command ? PropertyValue::kString : string ? PropertyValue::kSoundHandle : PropertyValue::kBool;
		auto &props = item.owner->properties.entries;
		const auto found = props.find(item.key);
		const bool compatible = (string || item.value.type == MenuValue::kBool) &&
		                        (found == props.end() || found->_value.type == type);
		if (compatible && found != props.end() &&
		    (string ? found->_value.string == item.value.string : bool(found->_value.integer) == event.flag))
			continue;
		if (event.property.empty()) {
			const auto name = item.owner->propertyNames.find(item.key);
			if (name == item.owner->propertyNames.end()) {
				error.code = "chore.property";
				error.resource = _scenes[item.owner->scene].definition.agents[item.owner->agent].name;
				error.detail = Common::String::format("Unknown timeline property name for 0x%08x%08x",
				                                     uint32(item.key >> 32), uint32(item.key));
				return false;
			}
			event.property = name->_value;
		}
		if (!compatible) {
			error.code = "chore.property";
			error.resource = event.property;
			error.detail = "Timeline key does not match target property";
			return false;
		}
		if (command) {
			event.command = &item.value.string;
			props[item.key].type = PropertyValue::kString;
			props[item.key].string = item.value.string;
		} else if (string) {
			event.sound = soundResource(item.value.string);
			if (!event.sound) {
				error.code = "chore.property";
				error.resource = event.property;
				error.detail = "Invalid sound resource on timeline";
				return false;
			}
			props[item.key] = *event.sound;
		} else {
			props[item.key].type = PropertyValue::kBool;
			props[item.key].integer = event.flag;
		}
		for (const auto &name : callbacks)
			if (!callWorld(name, event, budget, error))
				return false;
	}
	return true;
}

static void sampleBlocking(const Cinematic &clip, const Common::String &name, float seconds,
                           SceneInlineVector &position, SceneInlineQuaternion &rotation) {
	// Keep the underlying pose when the blocking track releases an actor.
	// Partial transforms are composed with the other motion layers at draw time.
	MenuValue value;
	if (clip.sample(name, kContribution, seconds, value) && value.components[0] < 1)
		return;
	const float *v = value.components;
	if (clip.sample(name, kPosition, seconds, value)) {
		position.x = v[0];
		position.y = v[1];
		position.z = v[2];
	}
	if (clip.sample(name, kRotation, seconds, value)) {
		rotation.x = v[0];
		rotation.y = v[1];
		rotation.z = v[2];
		rotation.w = v[3];
	}
}

bool ScriptScheduler::applyDialogBlocking(uint scene, const Cinematic &clip, Diagnostic &error) {
	// A dialog item can stage several actors even if the exchange only
	// animates one of them. Establish their starting poses once, before
	// the exchange takes over. Props attached to joints are drawn separately.
	for (const auto &target : clip.targets()) {
		uint owner, agent;
		const auto &name = target.name;
		if (!target.parent.empty() || !target.joint.empty() ||
		    !activeAgent(name.c_str(), name.size(), owner, agent) || owner != scene)
			continue;
		MenuValue value;
		if (!clip.sample(name, kPosition, 0, value) && !clip.sample(name, kRotation, 0, value))
			continue;
		auto &object = *agentObject(scene, agent);
		if (!initPosition(object, error))
			return false;
		sampleBlocking(clip, name, 0, object.localPosition, object.localRotation);
	}
	return true;
}

void ScriptScheduler::sampleTimeline(Timeline &timeline, float seconds) {
	const float previous = timeline.lastSample;
	timeline.lastSample = seconds;
	for (const auto &binding : timeline.bindings) {
		auto &object = *binding.object;
		if (!_scenes[object.scene].active)
			continue;
		const auto &target = timeline.clip.targets()[binding.target];
		const Common::String &name = target.name;
		// A command or one-shot sound often resets to empty a few frames
		// later. Deliver both keys even when a seek crosses the whole cue.
		for (uint index : target.resources) {
			for (const auto &channel : timeline.clip.resources()[index].channels) {
				if (channel.property != CinematicChannel::kScriptCommand && channel.property != CinematicChannel::kSoundPlay)
					continue;
				for (const auto &key : channel.keys)
					if (previous < key.time && key.time <= seconds)
						queueTimelineProperty(object, channel.property, key.value);
			}
		}
		MenuValue value;
		auto sampleFlag = [&](uint64 key) {
			if (timeline.clip.sample(name, key, seconds, value) && value.type == MenuValue::kBool)
				queueTimelineProperty(object, key, value);
		};
		sampleFlag(kTriggerEnabled);
		for (const auto &entry : _keyCallbacks)
			if (entry.owner == &object)
				sampleFlag(entry.key);
		// A group can contain many unrelated keys. Visit the target's
		// channels in authored order and coalesce overlapping subscriptions.
		for (const auto &entry : _multiKeyCallbacks) {
			if (entry.owner != &object)
				continue;
			for (uint index : target.resources)
				for (const auto &channel : timeline.clip.resources()[index].channels)
					if (entry.keys.contains(channel.property))
						sampleFlag(channel.property);
		}
		for (uint64 key : {kIdle, kIdleFace}) {
			const auto *idle = timeline.clip.heldKey(binding.target, key, seconds);
			if (!idle)
				continue;
			const auto &file = idle->value.string;
			auto &current = object.properties.entries[key];
			if (current.type != PropertyValue::kAnimOrChore ||
			    (current.string.empty() ? current.secondary : current.string) != file) {
				current.type = PropertyValue::kAnimOrChore;
				current.string = file.hasSuffixIgnoreCase(".anm") ? file : Common::String();
				current.secondary = file.hasSuffixIgnoreCase(".chore") ? file : Common::String();
				// Preserve the authored start across coarse steps and after
				// the dialog ends. Only a different handle restarts the loop.
				const float elapsed = idle->time <= seconds ? seconds - idle->time : seconds;
				const float origin = _scenes[object.scene].elapsed - elapsed;
				if (key == kIdleFace) {
					object.faceIdleClock.restart(origin);
				} else {
					object.idleClock.restart(origin);
					object.idleSound = 0;
				}
			}
		}
		if (timeline.clip.sample(name, kActionVisible, seconds, value)) {
			object.hidden = !value.boolean;
			auto &scene = _scenes[object.scene];
			if (name.equalsIgnoreCase(scene.definition.filename))
				scene.hidden = object.hidden;
		}
		sampleBlocking(timeline.clip, name, seconds, object.localPosition, object.localRotation);
	}
	++_animationRevision;
}

bool ScriptScheduler::timelineSample(uint scene, uint agent, uint64 key, MenuValue &out) const {
	if (scene >= _scenes.size() || !_scenes[scene].active || agent >= _scenes[scene].definition.agents.size())
		return false;
	// A completed chore leaves its terminal keys in effect. Newer controllers
	// replace just the channels they animate, independent of all other tracks.
	bool found = false;
	for (const auto &controller : _controllers) {
		if (controller.stopped)
			continue;
		for (const auto &binding : controller.timeline.bindings) {
			if (binding.object->scene != scene || binding.object->agent != agent)
				continue;
			const auto &clip = controller.timeline.clip;
			const auto &name = clip.targets()[binding.target].name;
			MenuValue value;
			if (clip.texture(name, key, controller.time, value.string))
				value.type = MenuValue::kString;
			else if (!clip.sample(name, key, controller.time, value))
				continue;
			out = value;
			found = true;
			break;
		}
	}
	return found;
}

static int pushChoreAgents(lua_State *state) {
	const auto *clip = static_cast<const Cinematic *>(lua_touserdata(state, 1));
	lua_newtable(state);
	int index = 1;
	for (const auto &target : clip->targets()) {
		lua_pushstring(state, target.name.c_str());
		lua_rawseti(state, -2, index++);
	}
	return 1;
}

int ScriptScheduler::choreGetAgents(State *state) {
	auto &scheduler = owner(state);
	const bool named = lua_type(state, 1) == LUA_TSTRING;
	const auto *source = lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	if (lua_gettop(state) != 1 || (!named && !lua_istable(state, 1)) ||
	    (source && !scheduler.activeChoreHandle(source) &&
	     !(source->type == PropertyValue::kChoreHandle && scheduler.fromPropertyFile(source))) ||
	    (named && (!lua_strlen(state, 1) || lua_strlen(state, 1) > 255 ||
	               memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))))
		return luaL_error(state, "ChoreGetAgents expects a chore name or handle");

	// Camera layout scripts query the authored targets before playback.
	// No active scene, controller or sound resources are needed here.
	lua_pushcfunction(state, pushChoreAgents);
	int status = 0;
	bool parsed;
	{
		Diagnostic error;
		Cinematic clip;
		ChoreDefinition chore;
		Common::String name;
		if (named)
			name = lua_tostring(state, 1);
		else if (source)
			name = source->string;
		parsed = (name.empty() ? loadedChore(state, chore) : scheduler.readChore(name, chore, error)) &&
		         clip.parse(chore, error);
		if (parsed) {
			lua_pushlightuserdata(state, &clip);
			status = lua_pcall(state, 1, 1, 0);
		}
	}
	if (!parsed)
		return luaL_error(state, "Missing or invalid chore in ChoreGetAgents");
	return status ? lua_error(state) : 1;
}

int ScriptScheduler::playTimeline(State *state, int priority, AgentObject *replacement) {
	auto &scheduler = owner(state);
	const PropertyValue *source = lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	const bool named = lua_type(state, 1) == LUA_TSTRING;
	if (!scheduler._resources || scheduler._controllers.size() >= kMaxControllers ||
			(source && !scheduler.activeChoreHandle(source) &&
			 !(replacement && source->type == PropertyValue::kChoreHandle && scheduler.fromPropertyFile(source))) ||
			(named && (!lua_strlen(state, 1) || lua_strlen(state, 1) > 255 || memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))))
		return luaL_error(state, "Expected an active chore and controller capacity");
	lua_pushcfunction(state, pushControllerTable);
	ControllerObject *controller = nullptr;
	char message[256] = {};
	{
		ChoreDefinition chore;
		Timeline timeline;
		Diagnostic error;
		Common::String name;
		if (source)
			name = source->string;
		else if (named)
			name = lua_tostring(state, 1);
		if (!(name.empty() ? loadedChore(state, chore) : scheduler.readChore(name, chore, error)) ||
				!scheduler.bindTimeline(timeline, chore, error, replacement)) {
			Common::sprintf_s(message, "ChorePlay: %s: %s: %s", name.empty() ? chore.filename.c_str() : name.c_str(), error.code.c_str(), error.detail.c_str());
		} else if (timeline.bindings.empty() && (!source || !timeline.clip.targets().empty())) {
			Common::sprintf_s(message, "ChorePlay: %s has no active target", chore.filename.c_str());
		} else if (chore.bytes.size() > scheduler._controllerByteLimit ||
				scheduler._controllerRetainedBytes > scheduler._controllerByteLimit - chore.bytes.size()) {
			Common::strlcpy(message, "ChorePlay retained chore byte limit exceeded", sizeof(message));
		} else {
			// Empty layout chores still have a duration. Their property
			// owner supplies the clock without a target binding.
			const AgentObject *actor = replacement ? replacement :
			                           source ? scheduler.propertyOwner(source) : timeline.bindings.front().object;
			scheduler._controllers.emplace_back();
			controller = &scheduler._controllers.back();
			controller->targetScene = actor->scene;
			controller->targetAgent = actor->agent;
			controller->chore = Common::move(chore);
			controller->priority = priority;
			controller->length = timeline.clip.duration();
			controller->timeline = Common::move(timeline);
		}
	}
	if (!controller)
		return luaL_error(state, "%s", message);
	lua_pushlightuserdata(state, controller);
	if (lua_pcall(state, 1, 1, 0)) {
		scheduler._controllers.pop_back();
		return lua_error(state);
	}
	controller->handle = lua_topointer(state, -1);
	if (controller->timeline.hasSound)
		controller->playback = 0x80000000U | (++scheduler._nextChorePlayback & 0x0fffffffU);
	scheduler._controllerRetainedBytes += controller->chore.bytes.size();
	scheduler.sampleTimeline(controller->timeline, 0);
	return 1;
}

} // End of namespace Telltale
