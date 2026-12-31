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


#include "telltale/script_scheduler.h"
#include "telltale/ui_text.h"
#include "telltale/lua50/lauxlib.h"
#include "common/debug.h"

namespace Telltale {
using namespace Lua50;

namespace {

enum Operation {
	kExists, kRun, kRunning, kSoloRunning, kWait, kStop, kStopAll, kGetPlayback,
	kDialogText, kBind, kUnbind, kText, kAgentName, kNextPage, kSoloData,
	kChoiceCount, kChoiceText, kChoiceLine, kChoose
};

bool dialogError(Diagnostic &error, const Common::String &resource, const Common::String &message) {
	error.code = "dialog.playback";
	error.resource = resource;
	error.detail = message;
	return false;
}

} // End of anonymous namespace

void ScriptScheduler::installDialog(State *state) {
	const luaL_reg bindings[] = {
		{"DialogExists", dialogRequest}, {"DialogRun", dialogRequest},
		{"DialogIsRunning", dialogControl}, {"DialogIsSoloItemRunning", dialogControl},
		{"DialogWait", dialogControl}, {"DialogStop", dialogControl}, {"DialogStopAll", dialogControl},
		{"DialogGetCurPlaybackController", dialogControl}, {"DialogGetText", dialogGetText},
		{"SubtitleBindDisplayAgent", subtitleControl}, {"SubtitleUnbindDisplayAgent", subtitleControl},
		{"SubtitleGetText", subtitleControl}, {"SubtitleGetAgentName", subtitleControl},
		{"TextAdvancePage", subtitleControl}, {"DialogGetSoloItemUserdata", dialogRequest},
		{"DialogGetNumChoices", dialogChoice}, {"DialogGetChoiceDispText", dialogChoice},
		{"DialogGetChoiceFirstLine", dialogChoice}, {"DialogSelectChoice", dialogChoice}
	};
	for (uint i = 0; i < ARRAYSIZE(bindings); ++i) {
		lua_pushvalue(state, 1);
		lua_pushnumber(state, i);
		lua_pushcclosure(state, bindings[i].func, 2);
		lua_setglobal(state, bindings[i].name);
	}
}

int ScriptScheduler::subtitleControl(State *state) {
	auto &scheduler = owner(state);
	auto &line = scheduler._subtitle;
	const int op = lua_tonumber(state, lua_upvalueindex(2));
	if (op == kNextPage) {
		auto *display = lua_gettop(state) == 1 ? scheduler.argumentAgent(state) : nullptr;
		if (!display)
			return luaL_error(state, "TextAdvancePage expects a display agent");
		if (display == line.display && line.advances < 0xffff)
			++line.advances;
		return 0;
	}
	const bool binding = op == kBind || op == kUnbind;
	if (lua_gettop(state) != (binding ? 2 : 1) || lua_type(state, 1) != LUA_TNUMBER ||
			!line.id || lua_tonumber(state, 1) != line.id)
		return luaL_error(state, "Expected the current subtitle ID");
	if (binding) {
		lua_remove(state, 1);
		auto *display = scheduler.argumentAgent(state);
		if (!display || (op == kUnbind && display != line.display))
			return luaL_error(state, "Invalid subtitle display agent");
		line.display = op == kBind ? display : nullptr;
		return 0;
	}
	const auto &string = op == kText ? line.text : line.target;
	lua_pushlstring(state, string.c_str(), string.size());
	return 1;
}

uint ScriptScheduler::subtitlePage(uint totalPages) const {
	// In the absence of page timestamps divide the occurrence evenly.
	// Manual input can advance the display independently of the speech.
	if (!totalPages || !_subtitle.id)
		return 0;
	const uint page = MIN((uint)(_subtitle.phase * (double)totalPages), totalPages - 1);
	return page + MIN(_subtitle.advances, totalPages - page);
}

bool ScriptScheduler::updateSubtitles(uint32 budget, Diagnostic &error) {
	// One display agent is shared by the cast. A short interjection takes
	// precedence over a longer line until its own time interval expires.
	const ActiveCue *selected = nullptr;
	for (const auto &cue : _activeCues)
		if (cue.type == CinematicCue::kSpeech && !cue.subtitle.empty() &&
				(!selected || cue.age < selected->age))
			selected = &cue;
	const bool same = selected && _subtitle.playback == selected->playback && _subtitle.cue == selected->id;
	const float phase = selected && selected->end > selected->start ?
		CLIP(selected->age / (selected->end - selected->start), 0.0f, 1.0f) : 0;
	if (same) {
		_subtitle.phase = phase;
		return true;
	}

	auto notify = [&](uint index) {
		const Common::String callback = _eventCallbacks[index];
		if (callback.empty())
			return true;
		if (index == 5 || index == 6) {
			uint32 task;
			const auto result = startCallback(callback, nullptr, budget, task);
			if (result.status == ScriptStatus::Complete || result.status == ScriptStatus::Yielded)
				return true;
			error = result.error;
			return false;
		}
		WorldEvent event;
		event.kind = WorldEvent::kDialog;
		event.id = _subtitle.id;
		return callWorld(callback, event, budget, error);
	};

	const bool active = _subtitle.id != 0;
	if (active && !notify(4))
		return false;
	_subtitle = Subtitle();
	if (!selected)
		return !active || notify(6);
	if (_lastSubtitleId >= 0x7fffffff)
		return dialogError(error, selected->member, "Subtitle ID limit reached");
	_subtitle.id = ++_lastSubtitleId;
	_subtitle.phase = phase;
	_subtitle.playback = selected->playback;
	_subtitle.cue = selected->id;
	_subtitle.text = selected->subtitle;
	_subtitle.target = selected->target;
	return (active || notify(5)) && notify(3);
}

int ScriptScheduler::dialogGetText(State *state) {
	auto &scheduler = owner(state);
	if (!scheduler._resources || lua_gettop(state) != 2)
		return luaL_error(state, "DialogGetText expects a resource and a text key");
	const bool sceneDialog = lua_istable(state, 1);
	if (sceneDialog) {
		const auto *source = propertyHandle(state, 1);
		if (!scheduler.validDialogHandle(source))
			return luaL_error(state, "Expected an active dialog resource handle");
		lua_pushlstring(state, source->string.c_str(), source->string.size());
		lua_replace(state, 1);
	}
	for (int i = 1; i <= 2; ++i) {
		// Empty keys deliberately clear hover text. The filename is still
		// required and is checked by the reader before its key lookup.
		if (lua_type(state, i) != LUA_TSTRING || (i == 1 && !lua_strlen(state, i)) ||
				lua_strlen(state, i) > 255 || memchr(lua_tostring(state, i), 0, lua_strlen(state, i)))
			return luaL_error(state, "Invalid dialog filename or text key");
	}
	char buffer[4096];
	size_t length = 0;
	bool success = false;
	{
		Common::String name(lua_tostring(state, 1)), text;
		if (!name.hasSuffixIgnoreCase(".dlg"))
			name += ".dlg";
		Diagnostic error;
		bool found = false;
		if (sceneDialog) {
			// Scene labels share a graph with playable items. A missing key
			// returns the empty string so Lua can try the player dialog.
			auto *file = lua_strlen(state, 2) ? scheduler.dialogFile(name, error) : nullptr;
			uint32 id = 0;
			if (!lua_strlen(state, 2) || (file && !file->graph.textId(lua_tostring(state, 2), id))) {
				found = true;
			} else if (file && (scheduler._dialogLanguage.size() || scheduler._dialogLanguage.load(*scheduler._resources, error))) {
				const auto *entry = scheduler._dialogLanguage.find(id);
				if (entry) {
					text = entry->text;
					found = true;
				} else {
					dialogError(error, name, "Missing language entry for object label");
				}
			}
		} else {
			found = UITextReader::lookup(*scheduler._resources, name, lua_tostring(state, 2), text, error);
		}
		if (found && text.size() <= sizeof(buffer)) {
			length = text.size();
			memcpy(buffer, text.c_str(), length);
			success = true;
		} else if (error.code == "ui_text_key") {
			success = true;
		} else {
			Common::sprintf_s(buffer, "%s: %s: %s", name.c_str(), error.code.c_str(), error.detail.c_str());
		}
	}
	if (!success)
		return luaL_error(state, "DialogGetText: %s", buffer);
	lua_pushlstring(state, buffer, length);
	return 1;
}

bool ScriptScheduler::validDialogHandle(const PropertyValue *value) const {
	if (!value || value->type != PropertyValue::kDialogResourceHandle)
		return false;
	for (const auto &file : _dialogFiles)
		if (value == &file.handle)
			return true;
	return propertyOwner(value) != nullptr;
}

ScriptScheduler::DialogFile *ScriptScheduler::dialogFile(const Common::String &name, Diagnostic &error) {
	for (auto &file : _dialogFiles) {
		if (file.name.equalsIgnoreCase(name))
			return &file;
	}
	if (!_resources || _dialogFiles.size() >= 32 || (!_dialogHistory.contains(name) && _dialogHistory.size() >= 128)) {
		dialogError(error, name, "Dialog file limit reached or resources not mounted");
		return nullptr;
	}
	DialogFile file;
	file.name = name;
	file.handle.type = PropertyValue::kDialogResourceHandle;
	file.handle.string = name;
	if (!file.graph.load(*_resources, name, error))
		return nullptr;
	_dialogFiles.push_back(Common::move(file));
	return &_dialogFiles.back();
}

uint32 ScriptScheduler::previousDialogExchange(const Common::String &filename, const Common::String &item) const {
	const auto history = _dialogHistory.find(filename);
	if (history == _dialogHistory.end())
		return 0;
	const auto previous = history->_value.previous.find(item);
	return previous == history->_value.previous.end() ? 0 : previous->_value;
}

bool ScriptScheduler::openDialog(DialogFile &file, const Common::String &item, uint scene, Diagnostic &error) {
	if (_lastDialogId == 0x7fffffff || _dialogs.size() >= 8)
		return dialogError(error, item, "Active dialog limit exceeded");
	DialogPlayback playback;
	auto &history = _dialogHistory[file.name];
	ChoreDefinition chore;
	if (!file.graph.plan(item, playback.plan, error)) {
		if (error.code != "dialog_selection" || !_selectedGameLogicAgent ||
		    !resolveProperties(*_selectedGameLogicAgent, error))
			return false;
		const uint32 previous = previousDialogExchange(file.name, item);
		if (!file.graph.select(item, _selectedGameLogicAgent->properties, _vm.randomWord(), previous, playback.plan, error))
			return false;
	}
	// Some exchanges contain only scripts or property changes. They
	// still deliver begin and end notifications on the next dispatch.
	if (!playback.plan.chore.empty() && (!readChore(playback.plan.chore, chore, error) ||
	    !bindTimeline(playback.timeline, chore, error)))
		return false;
	history.previous[item] = playback.plan.exchangeId;
	playback.name = item;
	playback.scene = scene;
	playback.id = ++_lastDialogId;
	debug(1, "Telltale dialog %u: %s / %s (%.3f s)", playback.id, item.c_str(), chore.filename.c_str(), playback.timeline.clip.duration());
	_dialogs.push_back(Common::move(playback));
	return true;
}

int ScriptScheduler::dialogRequest(State *state) {
	const int op = lua_tonumber(state, lua_upvalueindex(2));
	const bool run = op == kRun;
	const bool existsQuery = op == kExists;
	const int count = lua_gettop(state);
	if (run && count == 3)
		return conversationRequest(state);
	if (count != (existsQuery ? 3 : 2) || (existsQuery && (lua_type(state, 3) != LUA_TBOOLEAN || !lua_toboolean(state, 3))) ||
			lua_type(state, 2) != LUA_TSTRING || !lua_strlen(state, 2) || lua_strlen(state, 2) > 255 ||
			memchr(lua_tostring(state, 2), 0, lua_strlen(state, 2)))
		return luaL_error(state, "Expected a solo dialog request");
	if (existsQuery && lua_isnil(state, 1)) {
		lua_pushboolean(state, false);
		return 1;
	}
	auto &scheduler = owner(state);
	const bool named = lua_type(state, 1) == LUA_TSTRING;
	const auto *source = named ? nullptr : propertyHandle(state, 1);
	if (named) {
		if (!lua_strlen(state, 1) || lua_strlen(state, 1) > 255 || memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))
			return luaL_error(state, "Invalid dialog filename");
	} else if (!scheduler.validDialogHandle(source)) {
		return luaL_error(state, "Expected a dialog file or an active dialog resource handle");
	}
	uint scene = scheduler._scenes.size();
	if (run) {
		const auto *agent = source ? scheduler.propertyOwner(source) : nullptr;
		if (agent) {
			scene = agent->scene;
		} else {
			for (scene = 0; scene < scheduler._scenes.size(); ++scene)
				if (scheduler._scenes[scene].active && scheduler._scenes[scene].world)
					break;
			if (scene == scheduler._scenes.size())
				return luaL_error(state, "No active scene for loaded dialog");
		}
	}
	char message[384] = {};
	bool exists = false;
	uint64 symbol = 0;
	{
		Diagnostic error;
		const Common::String item(lua_tostring(state, 2), lua_strlen(state, 2));
		Common::String filename = named ? Common::String(lua_tostring(state, 1)) : source->string;
		if (!filename.hasSuffixIgnoreCase(".dlg"))
			filename += ".dlg";
		auto *file = scheduler.dialogFile(filename, error);
		if (!file || (run && !scheduler.openDialog(*file, item, scene, error))) {
			Common::sprintf_s(message, "%s: %s: %s", error.code.c_str(), error.resource.c_str(), error.detail.c_str());
		} else if (existsQuery || op == kSoloData) {
			DialogPlan plan;
			PropertySet empty;
			auto *logic = scheduler._selectedGameLogicAgent;
			// Scene scripts use DialogExists to choose a fallback when the
			// named item exists but none of its exchanges is eligible. A
			// query must not consume a random draw or advance playback.
			const uint32 previous = scheduler.previousDialogExchange(file->name, item);
			if ((!logic || scheduler.resolveProperties(*logic, error)) &&
			    file->graph.select(item, logic ? logic->properties : empty, 0, previous, plan, error)) {
				exists = true;
				symbol = plan.symbol;
			} else if (error.code != "dialog_missing" && error.code != "dialog_unavailable")
				Common::sprintf_s(message, "%s: %s: %s", error.code.c_str(), error.resource.c_str(), error.detail.c_str());
		}
	}
	if (*message)
		return luaL_error(state, "%s", message);
	if (run)
		lua_pushnumber(state, scheduler._lastDialogId);
	else if (op == kSoloData)
		lua_pushstring(state, symbol == Preferences::hash("success", 7) ? "success" : "");
	else
		lua_pushboolean(state, exists);
	return 1;
}

bool ScriptScheduler::openConversation(const Common::String &filename, const Common::String &name,
                                       const Common::String &branch, uint scene, Diagnostic &error) {
	if (_lastDialogId == 0x7fffffff || _dialogs.size() >= 8)
		return dialogError(error, name, "Active dialog limit exceeded");
	if (scene >= _scenes.size() || !_scenes[scene].world) {
		for (scene = 0; scene < _scenes.size(); ++scene)
			if (_scenes[scene].active && _scenes[scene].world)
				break;
	}
	if (scene == _scenes.size() || !_selectedGameLogicAgent)
		return dialogError(error, name, "No active world or game logic for conversation");
	DialogPlayback playback;
	playback.conversation = dialogFile(filename, error);
	if (!playback.conversation || !playback.conversation->graph.startConversation(name, branch, playback.state, error) ||
	    !resolveProperties(*_selectedGameLogicAgent, error) ||
	    (!_dialogLanguage.size() && !_dialogLanguage.load(*_resources, error)))
		return false;
	playback.name = name;
	playback.scene = scene;
	playback.id = ++_lastDialogId;
	_dialogs.push_back(Common::move(playback));
	return true;
}

int ScriptScheduler::conversationRequest(State *state) {
	auto &scheduler = owner(state);
	const bool named = lua_type(state, 1) == LUA_TSTRING;
	const auto *handle = lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	const auto *agent = handle ? scheduler.propertyOwner(handle) : nullptr;
	if (!named && !scheduler.validDialogHandle(handle))
		return luaL_error(state, "Expected a dialog file or an active speaker dialog");
	for (int i = named ? 1 : 2; i <= 3; ++i) {
		if (i == 3 && lua_isnil(state, i))
			continue;
		if (lua_type(state, i) != LUA_TSTRING || !lua_strlen(state, i) || lua_strlen(state, i) > 255 ||
		    memchr(lua_tostring(state, i), 0, lua_strlen(state, i)))
			return luaL_error(state, "Invalid dialog filename, name or branch");
	}
	char message[384] = {};
	{
		Common::String file = named ? Common::String(lua_tostring(state, 1)) : handle->string;
		if (!file.hasSuffixIgnoreCase(".dlg"))
			file += ".dlg";
		Diagnostic error;
		const char *branch = lua_isnil(state, 3) ? "" : lua_tostring(state, 3);
		if (!scheduler.openConversation(file, lua_tostring(state, 2), branch,
		                                agent ? agent->scene : scheduler._scenes.size(), error))
			Common::sprintf_s(message, "%s: %s: %s", error.code.c_str(), error.resource.c_str(), error.detail.c_str());
	}
	if (*message)
		return luaL_error(state, "%s", message);
	lua_pushnumber(state, scheduler._lastDialogId);
	return 1;
}

int ScriptScheduler::dialogChoice(State *state) {
	const int op = lua_tonumber(state, lua_upvalueindex(2));
	const double id = lua_tonumber(state, 1);
	if (lua_gettop(state) != (op == kChoiceCount ? 1 : 2) || lua_type(state, 1) != LUA_TNUMBER ||
	    !(id > 0 && id <= 0x7fffffff) || uint32(id) != id)
		return luaL_error(state, "Expected an active conversation ID");
	auto &scheduler = owner(state);
	auto *dialog = scheduler.dialogById(uint32(id));
	if (!dialog || dialog->cancelled || !dialog->conversation || dialog->state.phase != ConversationState::kWaiting ||
	    dialog->response)
		return luaL_error(state, "The dialog is not waiting for a choice");
	const auto &choices = dialog->state.choices;
	if (op == kChoiceCount) {
		lua_pushnumber(state, choices.size());
		return 1;
	}
	const double index = lua_tonumber(state, 2);
	if (lua_type(state, 2) != LUA_TNUMBER || !(index >= 1 && index <= 4096) || uint(index) != index)
		return luaL_error(state, "Invalid conversation choice");
	if (op == kChoose) {
		if (index > choices.size())
			return luaL_error(state, "Choice outside current branch");
		// The input callback must return before the next script runs.
		dialog->response = uint(index);
		return 0;
	}
	// The UI also requests text for unused slots before hiding them.
	uint32 language = 0;
	if (index <= choices.size()) {
		const auto &choice = choices[uint(index) - 1];
		language = op == kChoiceText ? choice.displayId : choice.languageIds.empty() ? 0 : choice.languageIds.front();
	}
	const auto *line = language ? scheduler._dialogLanguage.find(language) : nullptr;
	if (language && !line)
		return luaL_error(state, "Missing choice text for language entry %d", int(language));
	char buffer[4096];
	size_t length = 0;
	if (line) {
		Common::String text;
		if (line->displayText(text) && text.size() <= sizeof(buffer)) {
			length = text.size();
			memcpy(buffer, text.c_str(), length);
		}
	}
	lua_pushlstring(state, buffer, length);
	return 1;
}

ScriptScheduler::DialogPlayback *ScriptScheduler::dialogById(uint32 id) {
	for (auto &dialog : _dialogs)
		if (dialog.id == id)
			return &dialog;
	return nullptr;
}

int ScriptScheduler::dialogControl(State *state) {
	const int op = lua_tonumber(state, lua_upvalueindex(2));
	auto &scheduler = owner(state);
	if (op == kStopAll && !lua_gettop(state)) {
		for (auto &dialog : scheduler._dialogs)
			dialog.cancelled = true;
		return 0;
	}
	if (op == kRunning && !lua_gettop(state)) {
		lua_pushboolean(state, !scheduler._dialogs.empty());
		return 1;
	}
	const double id = lua_tonumber(state, 1);
	if (op == kStopAll || lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TNUMBER ||
			!(id > 0 && id <= 0x7fffffff) || uint32(id) != id)
		return luaL_error(state, "Expected a positive dialog ID");
	auto *dialog = scheduler.dialogById(uint32(id));
	switch (op) {
	case kRunning:
	case kSoloRunning:
		lua_pushboolean(state, dialog && !dialog->cancelled && (op == kRunning || !dialog->conversation));
		return 1;
	case kGetPlayback: {
		if (!dialog || !dialog->playing || dialog->cancelled) {
			lua_pushnil(state);
			return 1;
		}
		if (dialog->controller) {
			lua_pushlightuserdata(state, dialog->controller);
			lua_rawget(state, LUA_REGISTRYINDEX);
			return 1;
		}
		if (scheduler._controllers.size() >= kMaxControllers)
			return luaL_error(state, "Dialog controller limit reached");
		lua_pushcfunction(state, pushControllerTable);
		scheduler._controllers.emplace_back();
		auto &controller = scheduler._controllers.back();
		lua_pushlightuserdata(state, &controller);
		if (lua_pcall(state, 1, 1, 0)) {
			scheduler._controllers.pop_back();
			return lua_error(state);
		}
		// Keep the timeline and its clock on the dialog. A retained Lua handle
		// stays valid after this playback ends, even for a repeated exchange.
		controller.handle = lua_topointer(state, -1);
		controller.targetScene = dialog->scene;
		controller.dialogId = dialog->id;
		controller.time = dialog->elapsed;
		controller.length = dialog->timeline.clip.duration();
		dialog->controller = &controller;
		return 1;
	}
	case kWait:
		if (dialog) {
			scheduler._active->waitingDialog = dialog->id;
			return lua_yield(state, 0);
		}
		break;
	case kStop:
		if (dialog)
			dialog->cancelled = true;
		break;
	}
	return 0;
}

const Cinematic *ScriptScheduler::playingDialog(float &elapsed, uint32 &id) const {
	const Cinematic *result = nullptr;
	for (const auto &dialog : _dialogs) {
		if (!dialog.cancelled && (dialog.playing || (dialog.waiting() && dialog.timeline.clip.duration() > 0))) {
			elapsed = dialog.elapsed;
			id = dialog.id;
			result = &dialog.timeline.clip;
		}
	}
	return result;
}

bool ScriptScheduler::dialogScript(const Common::String &script, const Common::String &name, uint32 budget, Diagnostic &error) {
	if (script.empty())
		return true;
	uint32 task = 0;
	const ScriptResult result = startAuthored(script, name, budget, task);
	if (result.status == ScriptStatus::Complete || result.status == ScriptStatus::Yielded)
		return true;
	error = result.error;
	return false;
}

bool ScriptScheduler::attachDialog(DialogPlayback &dialog, AgentObject &child, const AgentObject *parent, Diagnostic &error) {
	SceneInlineTransform transform;
	const auto &record = _scenes[child.scene].definition.agents[child.agent];
	int original = -1;
	if (child.blockingDialog || !initPosition(child, error) || !SceneInlineReader::parse(record, transform, error) ||
	    !parentIndex(child.scene, child.agent, transform, original))
		return false;
	const DialogPlayback::Attachment saved = { &child, original, child.attachedParent, child.attachedJoint, child.detached };
	if (parent ? !attach(child, *parent, false) : !detach(child))
		return false;
	child.blockingDialog = dialog.id;
	dialog.attachments.push_back(saved);
	return true;
}

bool ScriptScheduler::stageDialogAttachment(DialogPlayback &dialog, AgentObject &child, const Common::String &parent,
	                                           bool attachRoot, Diagnostic &error) {
	if (parent.equalsIgnoreCase("nothing")) {
		if (!attachRoot)
			return dialogError(error, dialog.plan.chore, "Joint attachment has no parent for " +
			                   _scenes[child.scene].definition.agents[child.agent].name);
		return attachDialog(dialog, child, nullptr, error);
	}

	uint scene, agent;
	if (!activeAgent(parent.c_str(), parent.size(), scene, agent))
		return dialogError(error, dialog.plan.chore, "Unknown dialog attachment parent " + parent + " for " +
		                   _scenes[child.scene].definition.agents[child.agent].name);
	if (scene != child.scene)
		return dialogError(error, dialog.plan.chore, "Dialog attachment parent " + parent + " is in another scene for " +
		                   _scenes[child.scene].definition.agents[child.agent].name);
	return !attachRoot || attachDialog(dialog, child, agentObject(scene, agent), error);
}

bool ScriptScheduler::commitDialogActions(const DialogPlayback &dialog, Diagnostic &error) {
	const DialogPlan &plan = dialog.plan;
	Common::Array<AgentObject *> objects;
	Common::HashMap<Common::String, AgentActions> changes;

	// Props picked up in a chore can be hidden by the last visibility
	// key alone. Explicit actions below take precedence over those keys.
	const auto &clip = dialog.timeline.clip;
	for (const auto &binding : dialog.timeline.bindings) {
		const auto &object = *binding.object;
		const auto &scene = _scenes[object.scene];
		const auto &actor = scene.definition.agents[object.agent];
		if (!scene.world || !scene.active || actor.created || actor.name.equalsIgnoreCase(scene.definition.filename))
			continue;
		MenuValue value;
		if (clip.sample(clip.targets()[binding.target].name, kActionVisible, clip.duration(), value)) {
			auto &visible = changes[scene.definition.filename][actor.name].entries[kActionVisible];
			visible.type = PropertyValue::kBool;
			visible.integer = value.boolean;
		}
	}
	for (const auto &action : plan.actions) {
		uint scene, index;
		auto *object = action.agent.equalsIgnoreCase("Game Logic") ? _selectedGameLogicAgent : nullptr;
		if (!object && activeAgent(action.agent.c_str(), action.agent.size(), scene, index))
			object = agentObject(scene, index);

		PropertySet defaults;
		Common::String filename, name;
		if (object) {
			if (!resolveProperties(*object, error))
				return false;
			const auto &registration = _scenes[object->scene];
			const auto &actor = registration.definition.agents[object->agent];
			if (registration.world && !actor.created && object != _selectedGameLogicAgent) {
				filename = registration.definition.filename;
				name = actor.name;
			}
		} else {
			// A dialog can rename a location while the map is closed.
			// Verify a scene-qualified name against the actual scene
			// definition without activating its cameras or scripts.
			const size_t split = action.agent.rfind('_');
			SceneDefinition source;
			if (!_resources || split == Common::String::npos || !split ||
			    !SceneReader::loadResolved(*_resources, action.agent.substr(0, split) + ".scene", source, error))
				return dialogError(error, plan.chore, "Unknown action target " + action.agent);
			for (const auto &actor : source.agents) {
				if (!actor.name.equalsIgnoreCase(action.agent))
					continue;
				if (!authoredProperties(actor, defaults, error))
					return false;
				filename = source.filename;
				name = actor.name;
				break;
			}
			if (name.empty())
				return dialogError(error, plan.chore, "Unknown action target " + action.agent);
		}

		// Runtime visibility is a scene flag, independent of properties.
		const auto &entries = object ? object->properties.entries : defaults.entries;
		const auto found = entries.find(action.key);
		if (action.key == kActionVisible ? action.value.type != PropertyValue::kBool :
		    found == entries.end() || found->_value.type != action.value.type)
			return dialogError(error, plan.chore, "Unknown or mismatched action key on " + action.agent);
		if (!filename.empty())
			changes[filename][name].entries[action.key] = action.value;
		objects.push_back(object);
	}

	// Check the budget before publishing any part of this exchange.
	uint count = _worldActionCount;
	for (const auto &world : changes) {
		for (const auto &actor : world._value) {
			for (const auto &entry : actor._value.entries) {
				if ((!_worldActions.contains(world._key) || !_worldActions[world._key].contains(actor._key) ||
				     !_worldActions[world._key][actor._key].entries.contains(entry._key)) && ++count > 16384)
					return dialogError(error, plan.chore, "Too many persistent scene actions");
			}
		}
	}
	for (const auto &world : changes)
		for (const auto &actor : world._value)
			for (const auto &entry : actor._value.entries)
				_worldActions[world._key][actor._key].entries[entry._key] = entry._value;
	_worldActionCount = count;
	for (uint i = 0; i < plan.actions.size(); ++i) {
		if (!objects[i])
			continue;
		const auto &action = plan.actions[i];
		auto &object = *objects[i];
		if (action.key == kActionVisible)
			object.hidden = !action.value.integer;
		else {
			if (action.key == 0x1a23907d9f49150bULL && action.value.type == PropertyValue::kAnimOrChore) {
				object.idleClock.restart(_scenes[object.scene].elapsed);
				object.idleSound = 0;
			}
			object.properties.entries[action.key] = action.value;
		}
	}
	return true;
}

// Dialog examine scripts temporarily reveal a hidden, root-level usable mesh prop while it is held.
// Keep this limited to authored world props with an animated timeline so ordinary scene actors,
// attached props and script-created objects retain their own visibility lifecycle.
void ScriptScheduler::captureDialogVisibility(DialogPlayback &dialog) {
	if (dialog.visibilityCaptured)
		return;
	dialog.visibilityCaptured = true;
	for (const auto &binding : dialog.timeline.bindings) {
		AgentObject *object = binding.object;
		if (!object || object->scene >= _scenes.size() || object->agent >= _scenes[object->scene].definition.agents.size())
			continue;
		const auto &scene = _scenes[object->scene];
		const auto &agent = scene.definition.agents[object->agent];
		if (!object->hidden || !scene.active || !scene.world || agent.created ||
		    agent.name.equalsIgnoreCase(scene.definition.filename))
			continue;
		const PropertySet *properties = agentProperties(object->scene, object->agent);
		if (!properties)
			continue;
		const auto mesh = properties->entries.find(Preferences::hash("D3D Mesh", 8));
		const auto useable = properties->entries.find(Preferences::hash("Useable - Name", 14));
		if (mesh == properties->entries.end() || mesh->_value.string.empty() ||
		    useable == properties->entries.end() || useable->_value.string.empty())
			continue;
		SceneInlineTransform transform;
		Diagnostic ignored;
		if (!SceneInlineReader::parse(agent, transform, ignored) || !transform.parentName.empty())
			continue;
		const auto &target = dialog.timeline.clip.targets()[binding.target];
		bool animated = false;
		for (uint32 index : target.resources) {
			if (index < dialog.timeline.clip.resources().size()) {
				const auto type = dialog.timeline.clip.resources()[index].type;
				animated = type == CinematicResource::kAnimation || type == CinematicResource::kChore;
				if (animated)
					break;
			}
		}
		if (!animated)
			continue;
		DialogPlayback::Visibility saved;
		saved.object = object;
		saved.hidden = true;
		dialog.visibility.push_back(saved);
	}
}

void ScriptScheduler::restoreDialogVisibility(DialogPlayback &dialog) {
	for (const auto &saved : dialog.visibility) {
		AgentObject *object = saved.object;
		if (!object || object->scene >= _scenes.size() || object->agent >= _scenes[object->scene].definition.agents.size())
			continue;
		const auto &scene = _scenes[object->scene];
		const auto &agent = scene.definition.agents[object->agent];
		bool authored = false;
		for (const auto &action : dialog.plan.actions) {
			if (action.key == kActionVisible &&
			    (action.agent.equalsIgnoreCase(agent.name) ||
			     action.agent.equalsIgnoreCase(scene.name + "_" + agent.name))) {
				authored = true;
				break;
			}
		}
		if (!authored) {
			for (const auto &binding : dialog.timeline.bindings) {
				if (binding.object != object)
					continue;
				MenuValue value;
				if (dialog.timeline.clip.sample(dialog.timeline.clip.targets()[binding.target].name,
				                                kActionVisible, dialog.timeline.clip.duration(), value)) {
					authored = true;
					break;
				}
			}
		}
		if (!authored && object->hidden != saved.hidden) {
			object->hidden = saved.hidden;
			++_animationRevision;
		}
	}
	dialog.visibility.clear();
	dialog.visibilityCaptured = false;
}

bool ScriptScheduler::finishExchange(DialogPlayback &dialog, uint32 budget, Diagnostic &error) {
	const DialogPlan &plan = dialog.plan;
	// Blocking transforms are in the chore's coordinate system. Leave the
	// actor where the chore ended, but release its temporary parent before
	// guest callbacks or direct control read the actor's local position.
	for (uint i = dialog.attachments.size(); i > 0; --i) {
		const auto &saved = dialog.attachments[i - 1];
		auto &child = *saved.child;
		if (child.blockingDialog != dialog.id)
			continue; // A script has already changed this attachment.
		if (!(saved.parent < 0 ? detach(child) : attach(child, *agentObject(child.scene, saved.parent), true)))
			return dialogError(error, plan.chore, "Cannot restore dialog attachment");
		child.attachedParent = saved.attachedParent;
		child.attachedJoint = saved.attachedJoint;
		child.detached = saved.detached;
	}
	if (!selectDialogCamera(dialog, -1))
		return dialogError(error, plan.chore, "Cannot release dialog camera");
	if (!dialog.cancelled && !commitDialogActions(dialog, error))
		return false;
	restoreDialogVisibility(dialog);
	if (!dialog.cancelled) {
		if (!dialogScript(plan.exchangeEnd, plan.chore + "/exchange-end", budget, error) ||
		    !dialogScript(plan.endScript, plan.chore + "/end", budget, error))
			return false;
	}
	dialog.attachments.clear();
	dialog.playing = false;
	for (const auto &binding : dialog.timeline.bindings) {
		const auto &object = *binding.object;
		const uint64 key = (uint64(object.scene) << 32) | object.agent;
		_terminalPoses.erase(key);
		if (dialog.cancelled || binding.poseEpoch != object.poseEpoch)
			continue;
		Cinematic terminal = dialog.timeline.clip.terminalPoseSnapshot(binding.target);
		if (!terminal.targetHasPose(0))
			continue;
		TerminalPose retained;
		retained.scene = object.scene;
		retained.agent = object.agent;
		retained.target = 0;
		retained.poseEpoch = binding.poseEpoch;
		retained.clip = Common::move(terminal);
		_terminalPoses[key] = Common::move(retained);
	}
	if (dialog.controller) {
		dialog.controller->stopped = true;
		dialog.controller->dialogId = 0;
		dialog.controller = nullptr;
	}
	return true;
}

bool ScriptScheduler::advanceConversation(DialogPlayback &dialog, uint32 budget, Diagnostic &error) {
	auto &file = *dialog.conversation;
	if (!_selectedGameLogicAgent)
		return dialogError(error, dialog.name, "No active game logic for conversation");
	if (!file.graph.advance(dialog.state, dialog.response, _selectedGameLogicAgent->properties, _vm.randomWord(),
	                        _dialogHistory[file.name].exchanges, dialog.plan, error))
		return false;
	dialog.response = 0;
	dialog.timeline = Timeline();
	dialog.elapsed = 0;
	if (dialog.state.phase == ConversationState::kFinished)
		return true;
	if (dialog.state.phase == ConversationState::kWaiting) {
		if (_eventCallbacks[2].empty())
			return dialogError(error, dialog.name, "No choice callback installed");
		// A dialog can supply its own looping camera and actor blocking
		// while the player considers the choices.
		const Common::String idle = file.graph.idleChore(dialog.state);
		if (!idle.empty()) {
			ChoreDefinition chore;
			if (!readChore(idle, chore, error) || !bindTimeline(dialog.timeline, chore, error) ||
			    !sampleDialog(dialog, error))
				return false;
		}
		WorldEvent event;
		event.kind = WorldEvent::kDialog;
		event.id = dialog.id;
		return callWorld(_eventCallbacks[2], event, budget, error);
	}
	if (dialog.plan.chore.empty())
		return true;
	ChoreDefinition chore;
	if (!readChore(dialog.plan.chore, chore, error) || !bindTimeline(dialog.timeline, chore, error))
		return false;
	debug(2, "Telltale conversation %s %u %s", dialog.name.c_str(), dialog.plan.exchangeId, chore.filename.c_str());
	return true;
}

// The location of a gesture can be relative to a prop outside the
// gesture itself. Its enclosing blocking keys use that same coordinate
// system even before and after the gesture's active interval.
static bool actionParents(const ResourceStore &store, const Cinematic &clip,
                          Common::HashMap<Common::String, Common::String> &parents, Diagnostic &error) {
	uint32 bytes = 0;
	for (const auto &resource : clip.resources()) {
		if (resource.type != CinematicResource::kChore || resource.intervals.empty())
			continue;
		Diagnostic local;
		ChoreDefinition file;
		if (!ChoreReader::load(store, resource.reference, file, local))
			continue; // Motion reports a missing file if it becomes active.
		bytes += file.bytes.size();
		if (bytes > 16 * 1024 * 1024)
			return dialogError(error, file.filename, "Nested action size limit exceeded");
		Cinematic action;
		if (!action.parse(file, local) || !clip.scene().equalsIgnoreCase(action.scene()))
			continue;
		for (const auto &target : action.targets()) {
			if (!target.sceneAnchor)
				continue;
			for (const auto &owner : clip.targets()) {
				if (!owner.parent.empty() || !owner.name.equalsIgnoreCase(target.name))
					continue;
				MenuValue position;
				if (!clip.sample(owner.name, 0xa1fb3b4404d8c439ULL, 0, position))
					continue;
				for (uint index : owner.resources) {
					if (&clip.resources()[index] != &resource)
						continue;
					auto &parent = parents[owner.name];
					if (!parent.empty() && !parent.equalsIgnoreCase(target.parent))
						return dialogError(error, file.filename, "Inconsistent action parents for " + owner.name);
					parent = target.parent;
				}
			}
		}
	}
	return true;
}

bool ScriptScheduler::selectDialogCamera(DialogPlayback &dialog, int camera) {
	if (dialog.camera == camera)
		return true;
	if (dialog.camera >= 0 && !changeCamera(dialog.scene, dialog.camera, true))
		return false;
	dialog.camera = -1;
	if (camera < 0)
		return true;
	// Reusing the current navigation camera doesn't add a stack entry.
	// Only pop cameras actually pushed by this timeline.
	const auto &stack = _scenes[dialog.scene].cameraStack;
	if (!stack.empty() && stack.back() == (uint)camera)
		return true;
	if (!changeCamera(dialog.scene, camera, false))
		return false;
	dialog.camera = camera;
	return true;
}

bool ScriptScheduler::sampleDialog(DialogPlayback &dialog, Diagnostic &error) {
	sampleTimeline(dialog.timeline, dialog.elapsed);
	Common::String camera;
	if (!dialog.timeline.clip.activeCamera(dialog.elapsed, camera))
		return true;
	return selectDialogCamera(dialog, camera, error);
}

bool ScriptScheduler::selectDialogCamera(DialogPlayback &dialog, const Common::String &camera, Diagnostic &error) {
	if (camera == "- underlying camera -")
		return selectDialogCamera(dialog, -1) || dialogError(error, dialog.name, "Could not restore underlying camera");
	uint scene, agent;
	if (!activeAgent(camera.c_str(), camera.size(), scene, agent) || scene != dialog.scene)
		return dialogError(error, dialog.name, "Unknown dialog camera " + camera);
	return selectDialogCamera(dialog, agent) || dialogError(error, dialog.name, "Dialog camera switch failed");
}

bool ScriptScheduler::updateExchange(DialogPlayback &dialog, uint32 budget, Diagnostic &error) {
	const auto &plan = dialog.plan;
	if (!dialog.playing) {
		captureDialogVisibility(dialog);
		if (!dialog.cancelled && !plan.backgroundChore.empty()) {
			ChoreDefinition chore;
			Cinematic background;
			if (!readChore(plan.backgroundChore, chore, error) || !background.parse(chore, error) ||
			    !applyDialogBlocking(dialog.scene, background, error))
				return false;
		}
		Common::HashMap<Common::String, Common::String> parents;
		if (_resources && !actionParents(*_resources, dialog.timeline.clip, parents, error))
			return false;
		for (const auto &binding : dialog.timeline.bindings) {
			const auto &target = dialog.timeline.clip.targets()[binding.target];
			const auto &parent = parents.contains(target.name) ? parents[target.name] : target.parent;
			if (parent.empty())
				continue;
			auto &child = *binding.object;
			// Joint attachments use the parent's skeleton in WorldMotion.
			// Root attachments also change simulation coordinates.
			if (!stageDialogAttachment(dialog, child, parent, target.joint.empty(), error))
				return false;
		}
		dialog.playing = true;
		if (!dialog.cancelled && !dialogScript(plan.beginScript, plan.chore + "/begin", budget, error))
			return false;
		if (!dialog.cancelled && !dialogScript(plan.exchangeBegin, plan.chore + "/exchange-begin", budget, error))
			return false;
	}
	const auto &clip = dialog.timeline.clip;
	if (!dialog.cancelled && !sampleDialog(dialog, error))
		return false;
	return (!dialog.cancelled && dialog.elapsed < clip.duration()) || finishExchange(dialog, budget, error);
}

bool ScriptScheduler::updateDialogs(uint32 budget, Diagnostic &error) {
	// DialogRun returns before the begin notification. In particular, the
	// guest records its background IDs between the return and its next yield.
	const uint32 lastId = _lastDialogId;
	for (auto it = _dialogs.begin(); it != _dialogs.end() && it->id <= lastId;) {
		auto &dialog = *it;
		if (dialog.scene >= _scenes.size() || !_scenes[dialog.scene].active) {
			if (dialog.controller)
				dialog.controller->stopped = true;
			it = _dialogs.erase(it);
			continue;
		}
		WorldEvent event;
		event.kind = WorldEvent::kDialog;
		event.id = dialog.id;
		if (!dialog.started) {
			dialog.started = true;
			if (!_eventCallbacks[0].empty() && !callWorld(_eventCallbacks[0], event, budget, error))
				return false;
		}
		// A greeting, a script-only jump and a choice notification may
		// occur in the same frame. Bound loops that never reach a wait.
		for (uint step = 0; ; ++step) {
			if (step >= 32)
				return dialogError(error, dialog.name, "Too many immediate dialog transitions");
			if (dialog.conversation && !dialog.playing) {
				if (dialog.waiting()) {
					if (!dialog.cancelled && !dialog.response) {
						if (!sampleDialog(dialog, error))
							return false;
						break;
					}
					if (!selectDialogCamera(dialog, -1))
						return dialogError(error, dialog.name, "Cannot release choice camera");
				}
				if (dialog.cancelled)
					break;
				if (!advanceConversation(dialog, budget, error))
					return false;
				if (dialog.state.phase == ConversationState::kWaiting || dialog.state.phase == ConversationState::kFinished)
					break;
			}
			if (!updateExchange(dialog, budget, error))
				return false;
			if (dialog.playing || dialog.cancelled || !dialog.conversation)
				break;
		}
		if (dialog.cancelled || (!dialog.playing && dialog.state.phase == ConversationState::kFinished)) {
			if (!dialog.cancelled)
				_lastCompletedDialog = dialog.name;
			if (!_eventCallbacks[1].empty() && !callWorld(_eventCallbacks[1], event, budget, error))
				return false;
			it = _dialogs.erase(it);
			continue;
		}
		++it;
	}
	return true;
}

} // End of namespace Telltale
