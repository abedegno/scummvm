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
#include "telltale/agent_pose.h"
#include "telltale/script_audit.h"
#include "telltale/world_motion.h"
#include "common/debug.h"
#include "common/system.h"
#include "telltale/chores.h"
#include "telltale/display.h"
#include "telltale/fonts.h"
#include "telltale/ttarch.h"
#include "telltale/lua_chunk.h"
#include "telltale/lua50/lauxlib.h"
#include "telltale/lua50/ldo.h"
#include "telltale/lua50/lstate.h"
#include <float.h>

namespace Telltale {
using namespace Lua50;

static const uint64 kGameSelectable = 0xaab30d105f8b30beULL;

static bool normalizeChoreName(const Common::String &input, Common::String &name, Diagnostic &error) {
	name = input;
	if (name.empty() || name.size() > 255 || (name.contains('.') && !name.hasSuffixIgnoreCase(".chore"))) {
		error.code = "chore.name";
		error.resource = input;
		error.detail = "Expected a flat chore name or .chore filename";
		return false;
	}
	if (!name.contains('.'))
		name += ".chore";
	if (!Internal::isAsciiResourceName(name) || !name.hasSuffixIgnoreCase(".chore")) {
		error.code = "chore.name";
		error.resource = input;
		error.detail = "Invalid chore filename";
		return false;
	}
	return true;
}

bool ScriptScheduler::initialize(Diagnostic &error, const ResourceStore *resources) {
	reset();
	return initializeEnvironment(error, resources);
}

bool ScriptScheduler::initializeEnvironment(Diagnostic &error, const ResourceStore *resources) {
	_resources = resources;
	if (!_vm.initialize(error))
		return false;
	_vm.beginExecution(64);
	int status = lua_cpcall(_vm._state, install, this);
	_vm.endExecution();
	if (status) {
		reset();
		error.code = "scheduler.initialize";
		error.detail = "Could not install cooperative task functions";
		return false;
	}
	return true;
}

bool ScriptScheduler::restart(Diagnostic &error) {
	if (!_resources || _active) {
		error.code = "scheduler.restart";
		error.detail = "Restart requires an idle scheduler with mounted resources";
		return false;
	}
	// The game clock, frame samples and numeric project settings belong
	// to the session. The transition frame has already been dispatched.
	const ResourceStore *resources = _resources;
	// A script change replaces the Lua VM. The scene selected through
	// GameLogicSetAgent also holds the inventory and the previous location.
	// Move values only. Lua handles and callbacks belong to the old VM.
	Common::String scene;
	Common::HashMap<Common::String, PropertySet> logic;
	if (_selectedGameLogicAgent && !_scriptRequests.empty() && _newGame.empty()) {
		const uint index = _selectedGameLogicAgent->scene;
		const auto &source = _scenes[index];
		scene = source.name;
		if (_logicScene == scene)
			logic = Common::move(_logicState);
		for (auto &object : _agentObjects) {
			if (!object.loaded || object.scene != index)
				continue;
			const auto &agent = source.definition.agents[object.agent];
			if (!agent.created && agent.name != source.definition.filename)
				logic[agent.name] = Common::move(object.properties);
		}
	}
	if (scene.empty()) {
		_dialogHistory.clear();
		_worldActions.clear();
		_worldActionCount = 0;
	}
	resetEnvironment();
	_logicScene = Common::move(scene);
	_logicState = Common::move(logic);
	return initializeEnvironment(error, resources);
}

void ScriptScheduler::reset() {
	resetEnvironment();
	_dialogHistory.clear();
	_worldActions.clear();
	_worldActionCount = 0;
	_globalPropertySets.clear();
	_savedPreferences.clear();
	_savedArrays.clear();
	_scriptSaves = ScriptSaves();
	_profileRevision = 0;
	_frameIndex = _frameCount = 0;
	_time = 0;
}

void ScriptScheduler::resetEnvironment() {
	_vm.reset();
	_containerResources.clear();
	_preferenceArrays.clear();
	_tasks.clear();
	_dialogs.clear();
	_activeCues.clear();
	_walks.clear();
	_footsteps.clear();
	_stepLengths.clear();
	_nextFootstep = 0;
	_idleSounds.clear();
	_idleAudioBytes = _nextIdlePlayback = 0;
	_subtitle = Subtitle();
	_lastSubtitleId = 0;
	_dialogFiles.clear();
	_preloadedChore = ChoreDefinition();
	_dialogLanguage = LanguageCatalog();
	_lastDialogId = 0;
	_lastCompletedDialog.clear();
	_resources = nullptr;
	_loading.clear();
	_loaded.clear();
	_scriptRequests.clear();
	_newGame.clear();
	_saveRequest.clear();
	_scriptSaves.cursor = -1;
	_scriptSaves.replace.clear();
	_scriptSaves.load.clear();
	_quitRequested = false;
	_importAttempts = 0;
	_loadingCallback.clear();
	_notifyingLoad = false;
	for (Common::String &callback : _eventCallbacks)
		callback.clear();
	for (bool &flag : _projectOptionFlags)
		flag = false;
	_renderQualityLevel = 0;
	_propertyFiles.clear();
	_scenes.clear();
	_renderDelay = 0;
	_mappers.clear();
	memset(_pressed, 0, sizeof(_pressed));
	_cursorHit = nullptr;
	_rolloverAgent.clear();
	_hiddenHit.clear();
	_sceneOpenRequests.clear();
	_sceneRemoveRequests.clear();
	_selectedGameLogicAgent = nullptr;
	_logicScene.clear();
	_logicState.clear();
	_keyCallbacks.clear();
	_timelineProperties.clear();
	_multiKeyCallbacks.clear();
	_agentObjects.clear();
	_lineHeights.clear();
	_menu = MenuPlayback();
	_submenu = MenuPlayback();
	_transition = MenuTimeline();
	_overlay = OverlayFade();
	_overlayStart = 0;
	_transitionStart = _transitionElapsed = 0;
	_nextMenuPlayback = _transitionPlayback = 0;
	_animationRevision = 0;
	_controllers.clear();
	_terminalPoses.clear();
	_sounds.clear();
	_soundResources.clear();
	_controllerRetainedBytes = 0;
	_nextChorePlayback = 0;
	_propertyHandleSpareSlots = 0;
	_choreHandleSpareSlots = 0;
	_cursorAgent = nullptr;
	_cursorName = nullptr;
	_cursorHidden = _cursorWarp = false;
	_selectDim = 0;
	_preferences.entries.clear();
	_preferences.excludeFromSaveGames = false;
	_active = nullptr;
	_failure = {ScriptStatus::Complete, {}};
}

static char handleMapKey;
static char nativeEntryKey;
static char sceneHandleMapKey;
char ScriptScheduler::propertyHandleMapKey;
char ScriptScheduler::choreHandleMapKey;
char ScriptScheduler::meshHandleMapKey;

static void pushHandleMap(lua_State *state) {
	lua_pushlightuserdata(state, &handleMapKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
}

static int retailFalse(lua_State *state) {
	lua_pushboolean(state, 0);
	return 1;
}

static int isRegistered(lua_State *state) {
	if (lua_gettop(state) != 0)
		return luaL_error(state, "Unsupported IsRegistered arguments");
	lua_pushboolean(state, 1);
	return 1;
}

static int localizationGetEnabled(lua_State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "Unsupported LocalizationGetEnabled arguments");
	const char *key = lua_tostring(state, 1);
	const size_t size = lua_strlen(state, 1);
	if ((size == 3 && !memcmp(key, "Wii", size)) || (size == 4 && !memcmp(key, "XBox", size)))
		return retailFalse(state);
	return luaL_error(state, "Unsupported LocalizationGetEnabled key");
}

int ScriptScheduler::install(State *state) {
	// Weak keys allow discarded handles and their script-owned fields to be collected.
	for (char *key : {&handleMapKey, &propertyHandleMapKey, &choreHandleMapKey}) {
		lua_pushlightuserdata(state, key);
		lua_newtable(state);
		lua_newtable(state);
		lua_pushliteral(state, "__mode");
		lua_pushliteral(state, "k");
		lua_rawset(state, -3);
		lua_setmetatable(state, -2);
		lua_rawset(state, LUA_REGISTRYINDEX);
	}
	lua_pushlightuserdata(state, &sceneHandleMapKey);
	lua_newtable(state);
	lua_rawset(state, LUA_REGISTRYINDEX);
	// Strong values keep a mesh resource's Lua identity stable for this VM.
	lua_pushlightuserdata(state, &meshHandleMapKey);
	lua_newtable(state);
	lua_rawset(state, LUA_REGISTRYINDEX);
	// Lua 5.0 coroutine entry requires a Lua frame, including for a native target.
	static const char wrapper[] = "local unpack=unpack return function(f,...) f(unpack(arg)) end";
	lua_pushlightuserdata(state, &nativeEntryKey);
	if (luaL_loadbuffer(state, wrapper, sizeof(wrapper) - 1, "=native task entry"))
		return lua_error(state);
	lua_call(state, 0, 1);
	lua_rawset(state, LUA_REGISTRYINDEX);
	auto *scheduler = static_cast<ScriptScheduler *>(lua_touserdata(state, 1));
	lua_pushlightuserdata(state, &eventFactoryKey);
	lua_pushvalue(state, 1);
	lua_pushcclosure(state, buildInputEvent, 1);
	lua_rawset(state, LUA_REGISTRYINDEX);
	const luaL_reg bindings[] = {{"IsToolBuild", retailFalse}, {"IsRegistered", isRegistered},
		{"LoadScript", scheduler->_resources ? loadScriptRequest : ScriptVM::unavailableLoadScript},
		 {"Print", scriptPrint}, {"SymbolToString", symbolToString}, {"SaveGame", saveGame},
		{"ThreadStart", threadStart}, {"ThreadKill", threadKill},
		{"ThreadIsRunning", threadIsRunning}, {"Yield", yield}, {"Sleep", sleep}, {"GetTotalTime", totalTime},
		{"GetFrameTime", frameTime}, {"GetAverageFrameTime", averageFrameTime}, {"PropertyExists", propertyExists},
		{"RenderSetAgentSelectableAE", renderSetSelectable}, {"RenderSetSelectDimAmountAE", selectDimAmount},
		{"PropertyAddKeyCallback", propertyAddKeyCallback}, {"PropertyClearKeyCallbacks", propertyClearKeyCallbacks},
		{"PropertyAddMultiKeyCallback", propertyAddMultiKeyCallback}, {"PropertyRemoveMultiKeyCallback", propertyRemoveMultiKeyCallback},
		{"PropertyHasGlobal", propertyHasGlobal}, {"PropertyDontSaveInSaveGames", propertyDontSaveInSaveGames},
		{"PropertyRemove", propertyRemove}, {"PropertyMakeLocal", propertyMakeLocal},
		{"PropertySet", propertySet}, {"PropertyGet", propertyGet},
		{"InputPCIsVKeyPressed", keyPressed}, {"InputPCMouseButtonsAreSwapped", retailFalse},
		{"CursorSetAtScreenCenter", cursorCenter},
		{"CursorGetPos", cursorGetPos}, {"CursorSetPos", cursorSetPos}, {"CursorGetAgent", cursorGetAgent},
		{"CursorSet", cursorSet}, {"CursorHide", cursorHide}, {"CursorHidden", cursorHidden}};
	for (const auto &binding : bindings) {
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, binding.func, 1);
		lua_setglobal(state, binding.name);
	}
	lua_getglobal(state, "os");
	lua_pushliteral(state, "date");
	lua_pushvalue(state, 1);
	lua_pushcclosure(state, scriptDate, 1);
	lua_rawset(state, -3);
	lua_pop(state, 1);
	installContainers(state);
	installWorld(state);
	installDialog(state);
	const char *projectOptions[] = {"DialogSetBGChoreBehaviorVersion2", "TextRenderEmptyChars",
		"WalkAnimatorUseCurrentPriorities", "RenderUseLightsRadiusForDistances", "RenderForce_16_by_9_AspectRatio"};
	for (uint slot = 0; slot < ARRAYSIZE(projectOptions); ++slot) {
		lua_pushvalue(state, 1);
		lua_pushnumber(state, slot);
		lua_pushcclosure(state, projectOption, 2);
		lua_setglobal(state, projectOptions[slot]);
	}
	const luaL_reg projectBindings[] = {{"IsEnginePC", isEnginePC}, {"IsEditorMode", isEditorMode},
		{"RenderGetQualityLevels", renderGetQualityLevels},
		{"RenderGetDisplayResolutions", renderGetDisplayResolutions}, {"RenderSetCurQualityLevel", renderSetCurQualityLevel},
		{"RenderSetScreenSize", renderSetScreenSize}, {"RegistrySetValue", registrySetValue}};
	for (const auto &binding : projectBindings) {
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, binding.func, 1);
		lua_setglobal(state, binding.name);
	}
	const char *eventBindings[] = {"DialogUISetDlgBeginCallback", "DialogUISetDlgEndCallback", "DialogUISetNewChoiceCallback",
		"SubtitleSetCreateCallback", "SubtitleSetDestroyCallback", "SubtitleSetBeginSequenceCallback", "SubtitleSetEndSequenceCallback",
		"DialogSetExchangeRepeatedCallback"};
	for (uint i = 0; i < ARRAYSIZE(eventBindings); ++i) {
		lua_pushvalue(state, 1);
		lua_pushnumber(state, i);
		lua_pushcclosure(state, setEventCallback, 2);
		lua_setglobal(state, eventBindings[i]);
	}
	const luaL_reg sceneBindings[] = {{"SceneAdd", sceneAdd}, {"SceneFind", sceneFind}, {"AgentExists", agentExists},
		{"SceneIsActive", sceneIsActive}, {"SceneHide", sceneHide}, {"SceneIsHidden", sceneIsHidden}, {"SceneGetSceneAgent", sceneGetSceneAgent}, {"AgentHide", agentHide},
		{"PathAgentSetSpeedScale", pathAgentSetSpeedScale}, {"PathAgentStop", pathAgentStop},
		{"PathAgentIsPathing", pathAgentIsPathing}, {"PathAgentFacePos", pathAgentFacePos},
		{"PathAgentGetUsePosition", pathAgentGetUsePosition},
		{"PathAgentTo", pathAgentTo}, {"PathAgentToAndWait", pathAgentToAndWait},
		{"SceneSetWalkBoxes", sceneSetWalkBoxes},
		{"PathAgentGetWalkBoxes", pathAgentGetWalkBoxes}, {"WalkBoxesPosOnWalkBoxes", walkBoxesPosOnWalkBoxes},
		{"WalkBoxesGetClickPos", walkBoxesGetClickPos}, {"WalkBoxesEnableAll", walkBoxesEnableAll},
		{"WalkBoxesDisableTri", walkBoxesDisableTri}, {"WalkBoxesDisableAreaAroundAgent", walkBoxesDisableAreaAroundAgent},
		{"AgentGetRightVec", agentGetRightVec}, {"AgentGetForwardVec", agentGetForwardVec},
		{"AgentRotateToLocal", agentRotateToLocal}, {"AgentRotateToWorld", agentRotateToWorld},
		{"MathRotateAroundAxis", rotateAroundAxis}, {"AgentGetCamera", agentGetCamera},
		{"CameraGetScreenPosFromWorldPos", cameraProject},
		{"ShaderOverrideTexture", shaderOverrideTexture}, {"AgentIsUnderCursor", agentIsUnderCursor}, {"AgentSetSelectable", agentSetSelectable}, {"AgentIsHidden", agentIsHidden}, {"AgentGetScene", agentGetScene},
		{"InputMapperIsActive", inputMapperIsActive}, {"InputMapperActivate", inputMapperActivate}, {"InputMapperDeactivate", inputMapperDeactivate}, {"RolloverResetStatus", rolloverResetStatus},
		{"AgentRestore", agentRestore}, {"AgentGetPos", agentGetPos}, {"AgentSetPos", agentSetPos},
		{"AgentGetScreenPos", agentGetScreenPos}, {"AgentSetWorldPosFromScreenPos", agentSetWorldPosFromScreenPos},
		{"AgentGetRot", agentGetRot}, {"AgentGetWorldRot", agentGetWorldRot},
		{"AgentSetRot", agentSetRot}, {"AgentSetWorldRot", agentSetWorldRot}, {"AgentDetach", agentDetach},
		{"AgentAttachToNode", agentAttachToNode}, {"ShaderSetLightGroup", shaderSetLightGroup},
		{"AgentAttach", agentAttach}, {"AgentGetParent", agentGetParent}, {"AgentGetName", agentGetName}, {"TextGetLineHeight", textGetLineHeight},
		{"TextGetNumLines", textGetNumLines},
		{"AgentGetAnglesTo", agentGetAnglesTo}, {"AgentGetSelectionCenter", agentGetSelectionCenter},
		{"AgentSetWorldPos", agentSetWorldPos}, {"AgentGetWorldPos", agentGetWorldPos},
		{"SceneGetAgentSceneProps", sceneGetAgentSceneProps}, {"AgentGetSceneProperties", agentGetSceneProperties},
		{"AgentFind", agentFind}, {"AgentCreate", agentCreate}, {"AgentGetProperties", agentGetProperties},
		{"GameLogicSetAgent", gameLogicSetAgent}};
	for (const auto &binding : sceneBindings) {
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, binding.func, 1);
		lua_setglobal(state, binding.name);
	}
	if (scheduler->_resources) {
		installSound(state);
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, sceneOpen, 1);
		lua_setglobal(state, "SceneOpen");
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, sceneRemove, 1);
		lua_setglobal(state, "SceneRemove");
	}
	const luaL_reg controllerBindings[] = {{"ChorePlay", chorePlay}, {"ControllerGetLength", controllerGetLength},
		{"ControllerSetTime", controllerSetTime}, {"ControllerIsPlaying", controllerIsPlaying},
		{"ControllerStop", controllerStop}, {"ControllerKill", controllerKill}, {"ControllerWait", controllerWait},
		{"PlayAnimation", playAnimation}, {"ControllerGetTime", controllerGetTime},
		{"ControllerGetContribution", controllerGetContribution}, {"ControllerFadeTo", controllerFadeTo}};
	for (const auto &binding : controllerBindings) {
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, binding.func, 1);
		lua_setglobal(state, binding.name);
	}
	if (scheduler->_resources) {
		lua_pushvalue(state, 1);
		lua_pushcclosure(state, chorePlayAndWait, 1);
		lua_setglobal(state, "ChorePlayAndWait");
		// A Lua caller can suspend in the imported chunk without crossing a native frame.
		static const char importWrapper[] =
			"return function(begin,finish) return function(...) "
			"local f=begin(arg.n,arg[1]) if f then f() finish() end return true end end";
		if (luaL_loadbuffer(state, importWrapper, sizeof(importWrapper) - 1, "=script import"))
			return lua_error(state);
		lua_call(state, 0, 1);
		for (lua_CFunction function : {beginImport, finishImport}) {
			lua_pushvalue(state, 1);
			lua_pushcclosure(state, function, 1);
		}
		lua_call(state, 2, 1);
		lua_setglobal(state, "require");
		const luaL_reg imports[] = {{"NewGame", newGame}, {"EngineQuit", engineQuit},
			{"DoString", doString}, {"Load", loadResource}, {"PreLoad", preLoad},
			{"ChoreGetAgents", choreGetAgents}, {"GetTextFileContents", getTextFileContents},
			{"MeshGetDiffuseTexture", meshGetDiffuseTexture}, {"ControllerSetScene", controllerSetScene},
			{"FileGetUserDirectory", fileGetUserDirectory}, {"FileFindFirst", fileFindFirst}, {"FileFindNext", fileFindNext},
			{"FileExists", fileExists}, {"FileDelete", fileDelete}, {"Save", savePreferences}, {"LoadGame", loadGame},
			{"GarbageCollect", garbageCollect}, {"ResourceSetLoadingCall", setLoadingCallback},
			{"RenderFullscreenTexture", renderFullscreenTexture}, {"IsRunningFromMaya", retailFalse},
			{"GetPreferences", getPreferences}, {"IsEngineWii", retailFalse}, {"LocalizationGetEnabled", localizationGetEnabled}};
		for (const auto &binding : imports) {
			lua_pushvalue(state, 1);
			lua_pushcclosure(state, binding.func, 1);
			lua_setglobal(state, binding.name);
		}
	}
	// Report the real global table before any game script can replace a
	// binding. This also includes functions provided by the Lua runtime.
	if (gDebugLevel >= 5 && scheduler->_resources) {
		lua_pushnil(state);
		while (lua_next(state, LUA_GLOBALSINDEX)) {
			if (lua_type(state, -2) == LUA_TSTRING && lua_isfunction(state, -1))
				debug(5, "Telltale Lua binding %s", lua_tostring(state, -2));
			lua_pop(state, 1);
		}
		debug(5, "Telltale Lua bindings complete");
		if (gDebugLevel >= 6)
			ScriptAudit::traceBindings(state);
	}
	return 0;
}

int ScriptScheduler::engineQuit(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "EngineQuit expects no arguments");
	owner(state)._quitRequested = true;
	return 0;
}

int ScriptScheduler::newGame(State *state) {
	auto &scheduler = owner(state);
	if (!scheduler._newGame.empty() || !scheduler._scriptRequests.empty())
		return luaL_error(state, "A script transition is already pending");
	loadScriptRequest(state);
	scheduler._newGame = scheduler._scriptRequests.back();
	scheduler._scriptRequests.pop_back();
	return 0;
}

int ScriptScheduler::loadScriptRequest(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "LoadScript expects one .lua filename");
	const size_t length = lua_strlen(state, 1);
	const char *raw = lua_tostring(state, 1);
	if (!length || length > 255 || memchr(raw, '\0', length))
		return luaL_error(state, "LoadScript expects one flat .lua filename of at most 255 bytes");
	if (!scheduler._newGame.empty())
		return luaL_error(state, "A new game is already pending");
	if (scheduler._scriptRequests.size() >= 32)
		return luaL_error(state, "LoadScript request limit exceeded");
	bool valid = false;
	{
		Common::String name(raw, length);
		valid = name.hasSuffixIgnoreCase(".lua") &&
			Internal::isFlatResourceName(name.substr(0, name.size() - 4));
		if (valid)
			scheduler._scriptRequests.push_back(name);
	}
	if (!valid)
		return luaL_error(state, "LoadScript expects one flat .lua filename");
	return 0;
}

int ScriptScheduler::projectOption(State *state) {
	const uint slot = static_cast<uint>(lua_tonumber(state, lua_upvalueindex(2)));
	if (slot >= 5)
		return luaL_error(state, "Invalid project option slot");
	const bool noArgument = slot == 0 || slot == 2;
	if (lua_gettop(state) != (noArgument ? 0 : 1) || (!noArgument && lua_type(state, 1) != LUA_TBOOLEAN))
		return luaL_error(state, "Invalid project option arguments");
	owner(state)._projectOptionFlags[slot] = noArgument || lua_toboolean(state, 1);
	return 0;
}

int ScriptScheduler::isEnginePC(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "IsEnginePC expects no arguments");
	owner(state);
	lua_pushboolean(state, true);
	return 1;
}

int ScriptScheduler::isEditorMode(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "IsEditorMode expects no arguments");
	lua_pushboolean(state, false);
	return 1;
}

int ScriptScheduler::renderGetDisplayResolutions(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "RenderGetDisplayResolutions expects no arguments");
	// Only advertise internal game modes the renderer can actually select.
	lua_newtable(state);
	lua_newtable(state);
	lua_pushliteral(state, "x");
	lua_pushnumber(state, kScreenWidth);
	lua_rawset(state, -3);
	lua_pushliteral(state, "y");
	lua_pushnumber(state, kScreenHeight);
	lua_rawset(state, -3);
	lua_rawseti(state, -2, 1);
	return 1;
}

int ScriptScheduler::renderSetScreenSize(State *state) {
	// The same single game-space mode is exposed by RenderGetDisplayResolutions.
	// ScummVM scales that surface to the host window or physical display.
	if (lua_gettop(state) != 2 || lua_type(state, 1) != LUA_TNUMBER || lua_type(state, 2) != LUA_TNUMBER ||
	    lua_tonumber(state, 1) != kScreenWidth || lua_tonumber(state, 2) != kScreenHeight)
		return luaL_error(state, "Unsupported internal display resolution");
	return 0;
}

int ScriptScheduler::renderGetQualityLevels(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "RenderGetQualityLevels expects no arguments");
	owner(state);
	lua_newtable(state);
	for (int level = 1; level <= 9; ++level) {
		lua_pushnumber(state, level);
		lua_rawseti(state, -2, level);
	}
	return 1;
}

int ScriptScheduler::renderSetCurQualityLevel(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TNUMBER)
		return luaL_error(state, "RenderSetCurQualityLevel expects one numeric level");
	const double level = lua_tonumber(state, 1);
	if (!(level >= 1 && level <= 9) || level != static_cast<int>(level))
		return luaL_error(state, "Invalid render quality level");
	owner(state)._renderQualityLevel = static_cast<uint>(level);
	return 0;
}

const PropertySet *ScriptScheduler::cursorProperties() const {
	if (!_cursorAgent || _cursorAgent->scene >= _scenes.size() || !_scenes[_cursorAgent->scene].active)
		return nullptr;
	return &_cursorAgent->properties;
}

int ScriptScheduler::cursorSet(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1)
		return luaL_error(state, "Unsupported CursorSet arguments (expected one cursor)");
	// World objects supply a Handle<PropertySet> through the useable
	// properties. UI scripts also pass the short cursor names directly.
	const auto *handle = lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	if (handle && (!scheduler.propertyOwner(handle) || handle->type != PropertyValue::kPropertySetHandle))
		return luaL_error(state, "Unsupported CursorSet property handle");
	if (!handle && lua_istable(state, 1)) {
		auto *object = scheduler.rootedAgentObject(state, true);
		if (!object || !scheduler.loadProperties(*object))
			return luaL_error(state, "Unsupported CursorSet properties");
		const auto &props = object->properties.entries;
		const auto texture = props.find(Preferences::hash("Cursor Texture", 14));
		const auto size = props.find(Preferences::hash("Cursor Size", 11));
		if (texture == props.end() || texture->_value.type != PropertyValue::kTextureHandle ||
		    texture->_value.string.empty() || size == props.end() || size->_value.type != PropertyValue::kFloat ||
		    !(size->_value.components[0] > 0 && size->_value.components[0] <= 256))
			return luaL_error(state, "Unsupported CursorSet texture or size");
		scheduler._cursorAgent = object;
		scheduler._cursorName = nullptr;
		return 0;
	}
	if (!handle && lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "Unsupported CursorSet argument type");
	for (const char *supported : {"cursor_off", "cursor_on"}) {
		if (handle ? handle->string.equalsIgnoreCase(Common::String(supported) + ".prop") :
		    lua_strlen(state, 1) == strlen(supported) && !memcmp(lua_tostring(state, 1), supported, strlen(supported))) {
			scheduler._cursorAgent = nullptr;
			scheduler._cursorName = supported;
			return 0;
		}
	}
	return luaL_error(state, "Unsupported CursorSet name");
}

int ScriptScheduler::cursorHide(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TBOOLEAN)
		return luaL_error(state, "Unsupported CursorHide arguments (expected one boolean)");
	owner(state)._cursorHidden = lua_toboolean(state, 1);
	return 0;
}

int ScriptScheduler::cursorHidden(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "Unsupported CursorHidden arguments (expected no arguments)");
	lua_pushboolean(state, owner(state)._cursorHidden);
	return 1;
}

static char preferenceTableKey;

static bool validCallbackString(lua_State *state, int index) {
	if (lua_type(state, index) != LUA_TSTRING)
		return false;
	const size_t length = lua_strlen(state, index);
	return length && length <= 4096 && !memchr(lua_tostring(state, index), 0, length);
}

static const char *projectPropertyResource(lua_State *state) {
	if (!validCallbackString(state, 1) || !validCallbackString(state, 2))
		return nullptr;
	const char *resource = lua_tostring(state, 1);
	const char *key = lua_tostring(state, 2);
	if (!strcmp(resource, "module_camera"))
		return !strcmp(key, "Clip Plane - Far") ? "module_camera" : nullptr;
	if (strcmp(resource, "prefs_audio"))
		return nullptr;
	for (const char *supported : {"Volume Master", "Volume Music", "Volume Sound", "Volume Voice", "Volume Ambient",
			"Audio Mix Master", "Audio Mix Music", "Audio Mix Sound", "Audio Mix Voice", "Audio Mix Ambient"}) {
		if (!strcmp(key, supported))
			return "prefs_audio";
	}
	return nullptr;
}

PropertyValue *ScriptScheduler::numericResourceProperty(const char *resource, uint64 key) {
	if (!_resources)
		return nullptr;
	auto existing = _globalPropertySets.find(resource);
	if (existing == _globalPropertySets.end()) {
		PropertySet staged;
		Diagnostic error;
		const Common::String filename = Common::String(resource) + ".prop";
		if (!PropertySetReader::load(*_resources, filename, staged, error)) {
			fail(_active->resource, error.code.c_str(), error.resource.c_str());
			return nullptr;
		}
		_globalPropertySets[resource] = staged;
		existing = _globalPropertySets.find(resource);
	}
	auto value = existing->_value.entries.find(key);
	if (value == existing->_value.entries.end() ||
			(value->_value.type != PropertyValue::kInt && value->_value.type != PropertyValue::kFloat))
		return nullptr;
	return &value->_value;
}

int ScriptScheduler::propertySet(State *state) {
	if (lua_gettop(state) == 3 && lua_istable(state, 1) && validCallbackString(state, 2)) {
		auto &scheduler = owner(state);
		if (!scheduler.scenePropertyObject(state) && !scheduler.propertyCallbackOwner(state))
			return luaL_error(state, "Invalid PropertySet owner");
		lua_settop(state, 3);
		lua_settable(state, 1);
		return 0;
	}
	if (lua_gettop(state) != 3 || lua_type(state, 3) != LUA_TNUMBER)
		return luaL_error(state, "PropertySet expects resource, key and number");
	const char *resource = projectPropertyResource(state);
	if (!resource)
		return luaL_error(state, "Unsupported PropertySet resource or key");
	auto &scheduler = owner(state);
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	PropertyValue *value = scheduler.numericResourceProperty(resource, key);
	if (!value)
		return luaL_error(state, "Missing or nonnumeric PropertySet value");
	const double number = lua_tonumber(state, 3);
	if (value->type == PropertyValue::kInt) {
		if (!(number >= -2147483648.0 && number <= 2147483647.0) || number != int32(number))
			return luaL_error(state, "Invalid integer PropertySet value");
		value->integer = int32(number);
	} else {
		if (!(number >= -FLT_MAX && number <= FLT_MAX))
			return luaL_error(state, "Invalid float PropertySet value");
		value->components[0] = static_cast<float>(number);
	}
	return 0;
}

int ScriptScheduler::propertyGet(State *state) {
	if (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TSTRING)
		return luaL_error(state, "PropertyGet expects resource and key");
	auto &scheduler = owner(state);
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	const char *resource = projectPropertyResource(state);
	if (!resource) {
		AgentObject *object = nullptr;
		if (lua_istable(state, 1)) {
			if (scheduler.scenePropertyObject(state)) {
				lua_gettable(state, 1);
				return 1;
			}
			const void *target = scheduler.propertyCallbackOwner(state);
			if (target == &scheduler._preferences)
				return preferenceIndex(state);
			if (target)
				object = scheduler.rootedAgentObject(state, true);
		} else if (lua_type(state, 1) == LUA_TSTRING) {
			object = scheduler.namedAgent(state);
		}
		if (!object || !scheduler.loadProperties(*object))
			return luaL_error(state, "Unsupported PropertyGet resource or key");
		return pushPropertyValue(state, lookupAgentProperty(state, *object, key));
	}
	const PropertyValue *value = scheduler.numericResourceProperty(resource, key);
	if (!value)
		return luaL_error(state, "Missing or nonnumeric PropertyGet value");
	lua_pushnumber(state, value->type == PropertyValue::kInt ? value->integer : value->components[0]);
	return 1;
}

int ScriptScheduler::setEventCallback(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "Invalid dialog or subtitle callback name");
	const size_t length = lua_strlen(state, 1);
	const char *name = lua_tostring(state, 1);
	const uint slot = static_cast<uint>(lua_tonumber(state, lua_upvalueindex(2)));
	if ((!length && slot != 7) || length > 255 || memchr(name, 0, length))
		return luaL_error(state, "Invalid dialog or subtitle callback name");
	owner(state)._eventCallbacks[slot] = Common::String(name, length);
	return 0;
}

const void *ScriptScheduler::propertyCallbackOwner(State *state) {
	if (!lua_istable(state, 1))
		return nullptr;
	lua_pushlightuserdata(state, &preferenceTableKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	const bool isPreferences = lua_rawequal(state, 1, -1);
	lua_pop(state, 1);
	if (isPreferences)
		return &_preferences;
	return rootedAgentObject(state, true);
}

int ScriptScheduler::symbolToString(State *state) {
	// Property callbacks expose the registered spelling of the key.
	if (lua_gettop(state) != 1 || !validCallbackString(state, 1))
		return luaL_error(state, "SymbolToString expects a property name");
	return 1;
}

int ScriptScheduler::scriptPrint(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 4096)
		return luaL_error(state, "Print expects one bounded message");
	debug(4, "Telltale: %s", lua_tostring(state, 1));
	return 0;
}

int ScriptScheduler::scriptDate(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "Expected no date format arguments");
	const auto &value = owner(state)._scriptSaves.date;
	if (!value.empty()) {
		lua_pushstring(state, value.c_str());
		return 1;
	}
	if (!g_system)
		return luaL_error(state, "Expected a backend clock");
	TimeDate now = {};
	g_system->getTimeAndDate(now);
	char date[40];
	Common::sprintf_s(date, "%02d/%02d/%04d %02d:%02d:%02d", now.tm_mon + 1, now.tm_mday, now.tm_year + 1900,
	                  now.tm_hour, now.tm_min, now.tm_sec);
	lua_pushstring(state, date);
	return 1;
}

int ScriptScheduler::saveGame(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2 || lua_type(state, 1) != LUA_TSTRING || lua_type(state, 2) != LUA_TBOOLEAN ||
			lua_strlen(state, 1) <= 5 || lua_strlen(state, 1) > 128 || !scheduler._saveRequest.empty() || !scheduler._scriptSaves.load.empty())
		return luaL_error(state, "Expected one save request with a filename and flag");
	{
		const Common::String name(lua_tostring(state, 1), lua_strlen(state, 1));
		if (Internal::isAsciiResourceName(name) && name[0] != '.' && name.hasSuffixIgnoreCase(".save") &&
		    (ScriptSaves::validName(name) ? scheduler._scriptSaves.record(name) : scheduler._scriptSaves.replace.empty())) {
			scheduler._saveRequest = name;
			++scheduler._profileRevision;
			return 0;
		}
	}
	return luaL_error(state, "Invalid save filename");
}

int ScriptScheduler::propertyExists(State *state) {
	if (lua_gettop(state) != 2 || !validCallbackString(state, 2))
		return luaL_error(state, "Expected a property set and key");
	auto &scheduler = owner(state);
	const auto key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	auto *object = scheduler.rootedAgentObject(state, true);
	if (!object || !scheduler.loadProperties(*object))
		return luaL_error(state, "Invalid PropertyExists property set");
	lua_pushboolean(state, lookupAgentProperty(state, *object, key) != nullptr);
	return 1;
}

int ScriptScheduler::propertyAddKeyCallback(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 3 || !validCallbackString(state, 2) || !validCallbackString(state, 3))
		return luaL_error(state, "Invalid PropertyAddKeyCallback arguments");
	const void *receiver = scheduler.propertyCallbackOwner(state);
	if (!receiver)
		return luaL_error(state, "Invalid property callback owner");
	if (scheduler._keyCallbacks.size() >= kMaxKeyCallbacks)
		return luaL_error(state, "Property callback limit reached");
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	scheduler._keyCallbacks.push_back({receiver, key, lua_tostring(state, 3), lua_tostring(state, 2)});
	return 0;
}

int ScriptScheduler::propertyAddMultiKeyCallback(State *state) {
	return propertyMultiKeyCallback(state, true);
}

int ScriptScheduler::propertyRemoveMultiKeyCallback(State *state) {
	return propertyMultiKeyCallback(state, false);
}

int ScriptScheduler::propertyMultiKeyCallback(State *state, bool add) {
	if (lua_gettop(state) != 4 || !validCallbackString(state, 2) || lua_strlen(state, 2) > 255 ||
			!validCallbackString(state, 3) || lua_strlen(state, 3) > 255 || lua_type(state, 4) != LUA_TBOOLEAN)
		return luaL_error(state, "Expected property set, source file, callback name and parent flag");
	auto &scheduler = owner(state);
	AgentObject *receiver = scheduler.rootedAgentObject(state, true);
	if (!receiver || !scheduler._resources)
		return luaL_error(state, "Invalid property callback owner");
	auto &callbacks = scheduler._multiKeyCallbacks;
	if (add && callbacks.size() >= 64)
		return luaL_error(state, "Property group callback limit reached");
	{
		MultiKeyCallback callback;
		callback.owner = receiver;
		callback.file = lua_tostring(state, 2);
		if (!callback.file.hasSuffixIgnoreCase(".prop"))
			callback.file += ".prop";
		callback.name = lua_tostring(state, 3);
		callback.parents = lua_toboolean(state, 4);
		if (!add) {
			for (uint i = callbacks.size(); i > 0; --i) {
				const auto &item = callbacks[i - 1];
				if (item.owner == receiver && item.file.equalsIgnoreCase(callback.file) &&
						item.name == callback.name && item.parents == callback.parents)
					callbacks.remove_at(i - 1);
			}
			return 0;
		}

		// Subscriptions without inheritance watch only keys declared in this
		// file, even when the receiving agent uses many inherited sets.
		Diagnostic error;
		PropertySet props;
		bool ok = false;
		if (Internal::isAsciiResourceName(callback.file) && callback.file[0] != '.') {
			if (callback.parents) {
				ok = PropertySetReader::load(*scheduler._resources, callback.file, props, error);
			} else {
				ByteBuffer bytes;
				Common::String archive;
				ok = scheduler._resources->read(Common::Path(callback.file), bytes, archive, error, 65536) &&
				     PropertySetReader::parse(bytes, props, error);
			}
		}
		if (ok) {
			for (const auto &entry : props.entries)
				callback.keys[entry._key] = true;
			callbacks.push_back(Common::move(callback));
			return 0;
		}
	}
	return luaL_error(state, "Could not resolve callback property set %s", lua_tostring(state, 2));
}

int ScriptScheduler::notifyAgentProperty(State *state, uint64 key) {
	auto *receiver = static_cast<AgentObject *>(lua_touserdata(state, lua_upvalueindex(2)));
	if (lua_topointer(state, 1) == receiver->sceneProxy) {
		// A per-instance assignment hides changes to its scene layer until
		// PropertyRemove discards the assignment.
		if (receiver->overrides.contains(key))
			return 0;
		receiver->properties.entries[key] = receiver->propertyDefaults.entries[key];
	} else {
		receiver->overrides[key] = true;
	}
	return notifyProperty(state, receiver, key);
}

int ScriptScheduler::notifyProperty(State *state, const void *receiver, uint64 key) {
	const auto &scheduler = owner(state);
	// Snapshot the names on the Lua stack. A callback may unregister itself
	// or change another property. No native iterator survives the guest call.
	int count = 0;
	auto append = [&](const Common::String &name) {
		if (!count)
			lua_newtable(state);
		lua_pushlstring(state, name.c_str(), name.size());
		lua_rawseti(state, -2, ++count);
	};
	for (const auto &entry : scheduler._keyCallbacks)
		if (entry.owner == receiver && entry.key == key)
			append(entry.name);
	for (const auto &entry : scheduler._multiKeyCallbacks)
		if (entry.owner == receiver && entry.keys.contains(key))
			append(entry.name);
	for (int i = 1; i <= count; ++i) {
		lua_rawgeti(state, -1, i);
		lua_rawget(state, LUA_GLOBALSINDEX);
		lua_pushvalue(state, 2);
		lua_pushvalue(state, 3);
		lua_call(state, 2, 0);
	}
	return 0;
}

int ScriptScheduler::propertyClearKeyCallbacks(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2 || !validCallbackString(state, 2))
		return luaL_error(state, "Invalid PropertyClearKeyCallbacks arguments");
	const void *receiver = scheduler.propertyCallbackOwner(state);
	if (!receiver)
		return luaL_error(state, "Invalid property callback owner");
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	auto &callbacks = scheduler._keyCallbacks;
	for (uint i = callbacks.size(); i > 0; --i) {
		const auto &entry = callbacks[i - 1];
		if (entry.owner != receiver || entry.key != key)
			continue;
		// Group subscriptions outlive individual callbacks. Keep the
		// registered spelling even if the clear used different casing.
		for (const auto &group : scheduler._multiKeyCallbacks)
			if (group.owner == receiver && group.keys.contains(key))
				group.owner->propertyNames[key] = entry.property;
		callbacks.remove_at(i - 1);
	}
	return 0;
}

int ScriptScheduler::propertyRemove(State *state) {
	if (lua_gettop(state) != 2 || !validCallbackString(state, 2))
		return luaL_error(state, "Invalid PropertyRemove arguments");
	auto &scheduler = owner(state);
	AgentObject *object = scheduler.rootedAgentObject(state, true);
	if (!object)
		return luaL_error(state, "Invalid PropertyRemove owner");
	if (!scheduler.loadProperties(*object))
		return luaL_error(state, "Could not load agent properties");
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	scheduler.removeAgentOverride(*object, key);
	return 0;
}

void ScriptScheduler::removeAgentOverride(AgentObject &object, uint64 key) {
	if (key == kGameSelectable)
		object.selectable = -1;
	object.overrides.erase(key);
	object.localizedKeys.erase(key);
	auto original = object.propertyDefaults.entries.find(key);
	if (original == object.propertyDefaults.entries.end())
		object.properties.entries.erase(key);
	else
		object.properties.entries[key] = original->_value;
}

int ScriptScheduler::propertyDontSaveInSaveGames(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1 || scheduler.propertyCallbackOwner(state) != &scheduler._preferences)
		return luaL_error(state, "PropertyDontSaveInSaveGames expects the preferences table");
	scheduler._preferences.excludeFromSaveGames = true;
	return 0;
}

int ScriptScheduler::propertyMakeLocal(State *state) {
	if (lua_gettop(state) != 2 || !validCallbackString(state, 2))
		return luaL_error(state, "Invalid PropertyMakeLocal arguments");
	auto &scheduler = owner(state);
	if (scheduler.propertyCallbackOwner(state) == &scheduler._preferences) {
		Preference *value = findPreference(state);
		if (!value || value->type != Preference::kArray)
			return luaL_error(state, "PropertyMakeLocal requires an array preference");
		lua_pushboolean(state, !value->localized);
		value->localized = true;
		return 1;
	}
	AgentObject *object = scheduler.rootedAgentObject(state, true);
	if (!object)
		return luaL_error(state, "Invalid PropertyMakeLocal owner");
	if (!scheduler.loadProperties(*object))
		return luaL_error(state, "Could not load agent properties");
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	auto found = object->properties.entries.find(key);
	if (found == object->properties.entries.end() ||
	    (found->_value.type != PropertyValue::kStringArray && found->_value.type != PropertyValue::kSoundArray &&
	     found->_value.type != PropertyValue::kChoreArray))
		return luaL_error(state, "Unsupported PropertyMakeLocal key");
	const bool newlyLocal = !object->localizedKeys.contains(key);
	if (newlyLocal)
		object->localizedKeys[key] = true;
	lua_pushboolean(state, newlyLocal);
	return 1;
}

bool ScriptScheduler::loadPreferences() {
	if (!_savedPreferences.empty()) {
		_preferences.entries = _savedPreferences;
		_preferenceArrays = _savedArrays;
		return true;
	}
	Diagnostic error;
	if (_preferences.load(*_resources, error))
		return true;
	fail(_active->resource, error.code.c_str(), error.resource.c_str());
	return false;
}

int ScriptScheduler::getPreferences(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state))
		return luaL_error(state, "GetPreferences expects no arguments");
	lua_pushlightuserdata(state, &preferenceTableKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	if (!lua_isnil(state, -1))
		return 1;
	lua_pop(state, 1);
	if (!scheduler.loadPreferences())
		return luaL_error(state, "Could not load preferences");
	lua_newtable(state);
	lua_pushliteral(state, "__ScriptObject");
	lua_newuserdata(state, 1);
	lua_rawset(state, -3);
	lua_newtable(state);
	lua_pushliteral(state, "__metatable");
	lua_newtable(state);
	lua_rawset(state, -3);
	const luaL_reg methods[] = {{"__index", preferenceIndex}, {"__newindex", preferenceWrite}};
	for (const auto &method : methods) {
		lua_pushstring(state, method.name);
		lua_pushvalue(state, lua_upvalueindex(1));
		lua_pushcclosure(state, method.func, 1);
		lua_rawset(state, -3);
	}
	lua_setmetatable(state, -2);
	lua_pushlightuserdata(state, &preferenceTableKey);
	lua_pushvalue(state, -2);
	lua_rawset(state, LUA_REGISTRYINDEX);
	return 1;
}

Preference *ScriptScheduler::findPreference(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_type(state, 2) != LUA_TSTRING || lua_strlen(state, 2) > 4096)
		luaL_error(state, "Invalid preference key");
	const char *name = lua_tostring(state, 2);
	uint64 key = Preferences::hash(name, lua_strlen(state, 2));
	auto it = scheduler._preferences.entries.find(key);
	if (it == scheduler._preferences.entries.end())
		return nullptr;
	return &it->_value;
}

int ScriptScheduler::preferenceIndex(State *state) {
	Preference *value = findPreference(state);
	if (!value) {
		const char *name = lua_tostring(state, 2);
		if (lua_strlen(state, 2) == 13 && (!memcmp(name, "Window Size X", 13) || !memcmp(name, "Window Size Y", 13))) {
			lua_pushnil(state);
			return 1;
		}
		return luaL_error(state, "Unknown preference: %s", name);
	}
	switch (value->type) {
	case Preference::kBool:
		lua_pushboolean(state, value->integer);
		break;
	case Preference::kInt:
		lua_pushnumber(state, value->integer);
		break;
	case Preference::kFloat:
		lua_pushnumber(state, value->components[0]);
		break;
	case Preference::kArray: {
		auto &scheduler = owner(state);
		const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
		auto &array = scheduler._preferenceArrays[key];
		array.type = PropertyValue::kStringArray;
		scheduler.pushPropertyHandle(state, array);
		break;
	}
	case Preference::kSoundHandle: {
		auto &scheduler = owner(state);
		auto *handle = scheduler.soundResource(value->string);
		if (!handle)
			return luaL_error(state, "Invalid sound resource");
		scheduler.pushPropertyHandle(state, *handle);
		break;
	}
	case Preference::kString:
		lua_pushlstring(state, value->string.c_str(), value->string.size());
		break;
	case Preference::kVector:
		lua_newtable(state);
		lua_pushliteral(state, "x");
		lua_pushnumber(state, value->components[0]);
		lua_rawset(state, -3);
		lua_pushliteral(state, "y");
		lua_pushnumber(state, value->components[1]);
		lua_rawset(state, -3);
		break;
	default:
		return luaL_error(state, "Unsupported preference conversion: %s", lua_tostring(state, 2));
	}
	return 1;
}

int ScriptScheduler::preferenceWrite(State *state) {
	Preference *value = findPreference(state);
	if (!value)
		return luaL_error(state, "Unknown preference: %s", lua_tostring(state, 2));
	int type = lua_type(state, 3);
	if (value->type == Preference::kInt && type == LUA_TNUMBER) {
		double n = lua_tonumber(state, 3);
		if (!(n >= -2147483648.0 && n <= 2147483647.0) || n != int32(n))
			return luaL_error(state, "Invalid integer preference");
		value->integer = int32(n);
	} else if (value->type == Preference::kFloat && type == LUA_TNUMBER) {
		const double number = lua_tonumber(state, 3);
		if (!(number >= -FLT_MAX && number <= FLT_MAX))
			return luaL_error(state, "Invalid float preference");
		value->components[0] = static_cast<float>(number);
	} else if (value->type == Preference::kBool && type == LUA_TBOOLEAN) {
		value->integer = lua_toboolean(state, 3);
	} else if (value->type == Preference::kString && type == LUA_TSTRING && lua_strlen(state, 3) <= 4096) {
		value->string = Common::String(lua_tostring(state, 3), lua_strlen(state, 3));
	} else if (value->type == Preference::kVector && type == LUA_TTABLE && !strcmp(lua_tostring(state, 2), "Fullscreen Size")) {
		lua_pushliteral(state, "x");
		lua_rawget(state, 3);
		lua_pushliteral(state, "y");
		lua_rawget(state, 3);
		if (lua_type(state, -2) != LUA_TNUMBER || lua_type(state, -1) != LUA_TNUMBER ||
		    lua_tonumber(state, -2) != kScreenWidth || lua_tonumber(state, -1) != kScreenHeight)
			return luaL_error(state, "Unsupported fullscreen size");
		lua_pop(state, 2);
		value->components[0] = kScreenWidth;
		value->components[1] = kScreenHeight;
	} else {
		return luaL_error(state, "Unsupported preference assignment: %s", lua_tostring(state, 2));
	}
	const uint64 key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	return notifyProperty(state, &owner(state)._preferences, key);
}

int ScriptScheduler::setLoadingCallback(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 255)
		return luaL_error(state, "Expected one loading callback string");
	const char *text = lua_tostring(state, 1);
	const uint length = lua_strlen(state, 1);
	if (length) {
		if (length < 3 || text[length - 2] != '(' || text[length - 1] != ')')
			return luaL_error(state, "Expected a loading function without arguments");
		for (uint i = 0; i < length - 2; ++i) {
			const char c = text[i];
			if (c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(i && c >= '0' && c <= '9'))
				return luaL_error(state, "Invalid loading function name");
		}
	}
	scheduler._loadingCallback = Common::String(text, length);
	return 0;
}

int ScriptScheduler::notifyLoaded(State *state) {
	if (_loadingCallback.empty() || _notifyingLoad)
		return 0;
	// Startup registers the function before the module that defines it.
	// Resolve the global directly, without evaluating a command string.
	lua_pushlstring(state, _loadingCallback.c_str(), _loadingCallback.size() - 2);
	lua_rawget(state, LUA_GLOBALSINDEX);
	if (lua_isnil(state, -1)) {
		lua_pop(state, 1);
		return 0;
	}
	_notifyingLoad = true;
	const int status = lua_pcall(state, 0, 0, 0);
	_notifyingLoad = false;
	return status ? lua_error(state) : 0;
}

int ScriptScheduler::renderFullscreenTexture(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2 || lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 249 ||
	    lua_type(state, 2) != LUA_TBOOLEAN || !lua_toboolean(state, 2))
		return luaL_error(state, "Expected a fullscreen texture and presentation flag");
	bool ok = false;
	{
		Common::String name(lua_tostring(state, 1), lua_strlen(state, 1));
		if (!name.empty() && !name.contains('.') && Internal::isAsciiResourceName(name)) {
			name += ".d3dtx";
			Diagnostic error;
			ok = !scheduler._loadingDisplay || scheduler._loadingDisplay->drawLoading(*scheduler._resources, name, error);
			if (!ok)
				scheduler.fail(name, "loading.texture", error.detail.c_str());
		}
	}
	return ok ? 0 : luaL_error(state, "Could not present loading texture");
}

int ScriptScheduler::sceneAdd(State *state) {
	ScriptScheduler &scheduler = owner(state);
	const int count = lua_gettop(state);
	if (count != 1 && count != 2)
		return luaL_error(state, "SceneAdd expects a name and optional callback");
	for (int i = 1; i <= count; ++i) {
		if (lua_type(state, i) != LUA_TSTRING || !lua_strlen(state, i) || lua_strlen(state, i) > 255 ||
				memchr(lua_tostring(state, i), 0, lua_strlen(state, i)))
			return luaL_error(state, "Invalid SceneAdd name or callback");
	}
	const char *name = lua_tostring(state, 1);
	if (!Internal::isFlatResourceName(name))
		return luaL_error(state, "Expected a flat scene name");
	if (scheduler._scenes.size() >= 256)
		return luaL_error(state, "Scene registration limit reached");
	for (const auto &entry : scheduler._scenes) {
		if (entry.name == name && !entry.removed)
			return luaL_error(state, "Duplicate scene name");
	}
	if (!scheduler.registerScene(name, count == 2 ? lua_tostring(state, 2) : ""))
		return luaL_error(state, "Could not load scene resource");
	return 0;
}

int ScriptScheduler::sceneOpen(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 2 || lua_type(state, 1) != LUA_TSTRING || lua_type(state, 2) != LUA_TSTRING)
		return luaL_error(state, "SceneOpen expects a scene and callback name");
	Common::String names[2];
	for (int i = 1; i <= 2; ++i) {
		const size_t length = lua_strlen(state, i);
		const char *raw = lua_tostring(state, i);
		if (!length || length > 255 || memchr(raw, '\0', length))
			return luaL_error(state, "Invalid SceneOpen name");
		names[i - 1] = Common::String(raw, length);
		if (!Internal::isFlatResourceName(names[i - 1]))
			return luaL_error(state, "Expected a flat SceneOpen name");
	}
	if (scheduler._sceneOpenRequests.size() >= 32)
		return luaL_error(state, "SceneOpen request limit reached");
	for (const auto &request : scheduler._sceneOpenRequests) {
		if (request.scene == names[0])
			return luaL_error(state, "Duplicate SceneOpen request");
	}
	for (const auto &scene : scheduler._scenes) {
		if (scene.name == names[0])
			return luaL_error(state, "Scene already registered");
	}
	scheduler._sceneOpenRequests.push_back({names[0], names[1]});
	return 0;
}

int ScriptScheduler::sceneRemove(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "SceneRemove expects one scene name string");
	const size_t length = lua_strlen(state, 1);
	const char *raw = lua_tostring(state, 1);
	if (!length || length > 255 || memchr(raw, '\0', length))
		return luaL_error(state, "Invalid SceneRemove name");
	Common::String name(raw, length);
	if (name.hasSuffixIgnoreCase(".scene"))
		name.erase(name.size() - 6);
	if (!Internal::isFlatResourceName(name))
		return luaL_error(state, "Expected a flat SceneRemove name");
	bool removed = false, active = false;
	for (const auto &scene : scheduler._scenes) {
		if (scene.name != name || scene.definition.filename.empty())
			continue;
		removed |= scene.removed;
		active |= scene.active;
	}
	// Both a dialog's yielding end script and the enclosing scene script
	// may release the same display scene. A completed removal is harmless.
	if (!active) {
		if (removed)
			return 0;
		return luaL_error(state, "Unknown active scene for SceneRemove");
	}
	for (const auto &queued : scheduler._sceneRemoveRequests) {
		if (queued == name)
			return luaL_error(state, "Duplicate SceneRemove request");
	}
	if (scheduler._sceneRemoveRequests.size() >= 32)
		return luaL_error(state, "SceneRemove request limit reached");
	scheduler._sceneRemoveRequests.push_back(name);
	return 0;
}

bool ScriptScheduler::applySceneRemovals(Diagnostic &error) {
	error.clear();
	for (const auto &name : _sceneRemoveRequests) {
		bool active = false;
		for (const auto &scene : _scenes) {
			if (scene.name == name && scene.active && !scene.definition.filename.empty()) {
				active = true;
				break;
			}
		}
		if (!active) {
			error.code = "invalid_scene_remove_request";
			error.resource = name;
			error.detail = "SceneRemove request no longer refers to an active scene";
			return false;
		}
	}
	for (const auto &name : _sceneRemoveRequests) {
		for (auto &scene : _scenes) {
			if (scene.name == name && scene.active) {
				scene.active = false;
				scene.removed = true;
				break;
			}
		}
	}
	if (!_sceneRemoveRequests.empty()) {
		Common::Array<uint64> stalePoses;
		for (const auto &pose : _terminalPoses)
			if (pose._value.scene >= _scenes.size() || !_scenes[pose._value.scene].active)
				stalePoses.push_back(pose._key);
		for (uint64 key : stalePoses)
			_terminalPoses.erase(key);
		for (auto &controller : _controllers) {
			if (controller.ownerScene >= 0 && !_scenes[controller.ownerScene].active)
				controller.stopped = true;
		}
	}
	if (_selectedGameLogicAgent && !_scenes[_selectedGameLogicAgent->scene].active)
		rollbackGameLogicSelection();
	_sceneRemoveRequests.clear();
	return true;
}

bool ScriptScheduler::realizeSceneOpen(uint requestIndex, Diagnostic &error) {
	error.clear();
	if (requestIndex >= _sceneOpenRequests.size()) {
		error.code = "invalid_scene_open_request";
		error.detail = "SceneOpen request index is out of range";
		return false;
	}
	const SceneOpenRequest &request = _sceneOpenRequests[requestIndex];
	error.resource = request.scene;
	if (!_resources) {
		error.code = "missing_resource_store";
		error.detail = "SceneOpen requires a resource store";
		return false;
	}
	for (const auto &scene : _scenes) {
		if (scene.name == request.scene) {
			error.code = "duplicate_scene";
			error.detail = "Scene is already registered";
			return false;
		}
	}
	SceneRegistration registration;
	registration.name = request.scene;
	registration.world = true;
	registration.callback = request.callback;
	if (!SceneReader::loadResolved(*_resources, request.scene, registration.definition, error))
		return false;
	registration.active = true;
	registration.hidden = registration.definition.initiallyHidden;
	_scenes.push_back(registration);
	error.clear();
	return true;
}

int ScriptScheduler::activeSceneIndex(State *state, int index) const {
	const int type = lua_type(state, index);
	if (type == LUA_TSTRING) {
		const size_t length = lua_strlen(state, index);
		const char *name = lua_tostring(state, index);
		auto matches = [&](const Common::String &value) {
			return length && value.size() == length && !scumm_strnicmp(value.c_str(), name, length);
		};
		for (uint i = 0; i < _scenes.size(); ++i) {
			const auto &scene = _scenes[i];
			if (scene.active && !scene.definition.filename.empty() && (matches(scene.name) || matches(scene.definition.filename)))
				return i;
		}
	} else if (type == LUA_TTABLE) {
		lua_pushlightuserdata(state, &sceneHandleMapKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		for (uint i = 0; i < _scenes.size(); ++i) {
			if (!_scenes[i].active)
				continue;
			lua_rawgeti(state, -1, i + 1);
			const bool matches = lua_rawequal(state, index, -1);
			lua_pop(state, 1);
			if (matches) {
				lua_pop(state, 1);
				return i;
			}
		}
		lua_pop(state, 1);
	}
	return -1;
}

int ScriptScheduler::sceneFind(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "SceneFind expects one scene name string");
	const int scene = owner(state).activeSceneIndex(state);
	if (scene < 0)
		return luaL_error(state, "Unknown active scene");
	return pushScene(state, scene);
}

int ScriptScheduler::pushScene(State *state, int scene) {
	lua_pushlightuserdata(state, &sceneHandleMapKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	lua_rawgeti(state, -1, scene + 1);
	if (!lua_isnil(state, -1))
		return 1;
	lua_pop(state, 1);
	lua_newtable(state);
	lua_pushliteral(state, "__ScriptObject");
	lua_newuserdata(state, 0);
	lua_rawset(state, -3);
	lua_pushvalue(state, -1);
	lua_rawseti(state, -3, scene + 1);
	return 1;
}

int ScriptScheduler::sceneHide(State *state) {
	if (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TBOOLEAN)
		return luaL_error(state, "SceneHide expects a scene and a boolean");
	auto &scheduler = owner(state);
	const int scene = scheduler.activeSceneIndex(state);
	if (scene < 0)
		return luaL_error(state, "Unknown active scene");
	scheduler._scenes[scene].hidden = lua_toboolean(state, 2);
	return 0;
}

int ScriptScheduler::sceneIsActive(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1 || (lua_type(state, 1) != LUA_TSTRING && !lua_istable(state, 1)))
		return luaL_error(state, "SceneIsActive expects one scene name or handle");
	const bool active = scheduler.activeSceneIndex(state) >= 0;
	if (!active && lua_istable(state, 1)) {
		return luaL_error(state, "Invalid active scene handle");
	}
	lua_pushboolean(state, active);
	return 1;
}

int ScriptScheduler::sceneIsHidden(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "SceneIsHidden expects one scene");
	auto &scheduler = owner(state);
	const int scene = scheduler.activeSceneIndex(state);
	if (scene < 0)
		return luaL_error(state, "Unknown active scene");
	lua_pushboolean(state, scheduler._scenes[scene].hidden);
	return 1;
}

int ScriptScheduler::sceneGetSceneAgent(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1 || (!lua_istable(state, 1) && lua_type(state, 1) != LUA_TSTRING))
		return luaL_error(state, "SceneGetSceneAgent expects one scene name or handle");
	const int scene = scheduler.activeSceneIndex(state);
	if (scene < 0)
		return luaL_error(state, "Invalid active scene handle");
	const auto &definition = scheduler._scenes[scene].definition;
	for (uint agent = 0; agent < definition.agents.size(); ++agent) {
		const auto &record = definition.agents[agent];
		if (record.name == definition.filename && !record.propertyResources.empty()) {
			pushAgentPair(state, *scheduler.agentObject(scene, agent));
			lua_rawgeti(state, -1, 1);
			return 1;
		}
	}
	return luaL_error(state, "Missing scene-object agent or property reference");
}

bool ScriptScheduler::registerScene(const Common::String &name, const Common::String &callback) {
	SceneRegistration registration;
	registration.name = name;
	registration.callback = callback;
	if (_resources) {
		Diagnostic error;
		if (!SceneReader::loadResolved(*_resources, name, registration.definition, error)) {
			fail(_active->resource, error.code.c_str(), error.resource.c_str());
			return false;
		}
	}
	registration.hidden = registration.definition.initiallyHidden;
	_scenes.push_back(registration);
	return true;
}

bool ScriptScheduler::activateScene(const Common::String &name, Diagnostic &error) {
	error.clear();
	for (uint i = 0; i < _scenes.size(); ++i) {
		auto &scene = _scenes[i];
		if (scene.name == name && !scene.removed) {
			// SceneAdd can bring up another navigable scene over the
			// current one, complete with its own camera and path agent.
			if (!scene.world && !scene.definition.filename.empty()) {
				const auto *boxes = walkBoxesHandle(i);
				scene.world = boxes && !boxes->string.empty();
				// Composite displays can contain a full character rig in
				// front of the underlying scene, without a walk mesh.
				if (!scene.world && scene.name == "ui_examine") {
					for (const auto &actor : scene.definition.agents)
						for (const auto &file : actor.propertyResources)
							if (file.equalsIgnoreCase("module_skeleton.prop"))
								scene.animatedOverlay = true;
				}
			}
			scene.active = true;
			return true;
		}
	}
	error.code = "missing_scene";
	error.resource = name;
	error.detail = "Scene is not registered";
	return false;
}

int ScriptScheduler::agentExists(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "AgentExists expects one agent name string");
	uint scene, agent;
	lua_pushboolean(state, scheduler.activeAgent(lua_tostring(state, 1), lua_strlen(state, 1), scene, agent));
	return 1;
}

bool ScriptScheduler::activeAgent(const char *name, size_t length, uint &scene, uint &agent) const {
	for (scene = 0; scene < _scenes.size(); ++scene) {
		if (!_scenes[scene].active)
			continue;
		const auto &agents = _scenes[scene].definition.agents;
		for (agent = 0; agent < agents.size(); ++agent) {
			if (agents[agent].name.size() == length && !scumm_strnicmp(agents[agent].name.c_str(), name, length))
				return true;
		}
	}
	return false;
}

Common::String ScriptScheduler::selectedGameLogicAgent() const {
	if (!_selectedGameLogicAgent)
		return {};
	return _scenes[_selectedGameLogicAgent->scene].definition.agents[_selectedGameLogicAgent->agent].name;
}

ScriptScheduler::AgentObject *ScriptScheduler::namedAgent(State *state) {
	uint scene, agent;
	if (!activeAgent(lua_tostring(state, 1), lua_strlen(state, 1), scene, agent))
		return nullptr;
	return agentObject(scene, agent);
}

static bool initiallyHidden(const ScriptScheduler::SceneRegistration &registration, uint agent) {
	const auto &record = registration.definition.agents[agent];
	if (record.name.equalsIgnoreCase(registration.definition.filename))
		return registration.hidden;
	if (record.created)
		return false;
	PropertySet values;
	Diagnostic error;
	if (!SceneInlineReader::overrides(record, values, error))
		return false;
	const auto visible = values.entries.find(0x2aa2de83fb51649cULL);
	return visible != values.entries.end() && visible->_value.type == PropertyValue::kBool && !visible->_value.integer;
}

ScriptScheduler::AgentObject *ScriptScheduler::agentObject(uint scene, uint agent) {
	auto &slot = agentSlot(scene, agent);
	if (slot.object)
		return slot.object;
	_agentObjects.emplace_back();
	auto &object = _agentObjects.back();
	object.scene = scene;
	object.agent = agent;
	object.hidden = initiallyHidden(_scenes[scene], agent);
	slot.object = &object;
	return &object;
}

void ScriptScheduler::pushPropertyProxy(State *state, AgentObject &object) {
	lua_newtable(state);
	const int proxy = lua_gettop(state);
	lua_pushliteral(state, "__ScriptObject");
	lua_newuserdata(state, 0);
	lua_rawset(state, proxy);
	lua_newtable(state);
	const luaL_reg methods[] = {{"__index", agentPropertyIndex}, {"__newindex", agentPropertyWrite}};
	for (const auto &method : methods) {
		lua_pushstring(state, method.name);
		lua_pushvalue(state, lua_upvalueindex(1));
		lua_pushlightuserdata(state, &object);
		lua_pushcclosure(state, method.func, 2);
		lua_rawset(state, -3);
	}
	lua_setmetatable(state, proxy);
}

void ScriptScheduler::pushAgentPair(State *state, AgentObject &object) {
	lua_pushlightuserdata(state, &object);
	lua_rawget(state, LUA_REGISTRYINDEX);
	if (!lua_isnil(state, -1))
		return;
	lua_pop(state, 1);
	lua_newtable(state);
	const int pair = lua_gettop(state);
	lua_newtable(state);
	const int handle = lua_gettop(state);
	lua_pushliteral(state, "__ScriptObject");
	lua_newuserdata(state, 0);
	lua_rawset(state, handle);
	pushPropertyProxy(state, object);
	const int proxy = lua_gettop(state);
	lua_pushliteral(state, "mProps");
	lua_pushvalue(state, proxy);
	lua_rawset(state, handle);
	// Publish both rooted tables together. An allocation failure leaves the pair retryable.
	const void *proxyIdentity = lua_topointer(state, proxy);
	const void *handleIdentity = lua_topointer(state, handle);
	lua_rawseti(state, pair, 2);
	lua_rawseti(state, pair, 1);
	lua_pushlightuserdata(state, &object);
	lua_pushvalue(state, pair);
	lua_rawset(state, LUA_REGISTRYINDEX);
	object.proxy = proxyIdentity;
	object.handle = handleIdentity;
}

int ScriptScheduler::agentFind(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING)
		return luaL_error(state, "AgentFind expects one agent name");
	auto *object = scheduler.namedAgent(state);
	if (!object)
		return luaL_error(state, "Unknown active agent");
	pushAgentPair(state, *object);
	lua_rawgeti(state, -1, 1);
	return 1;
}

int ScriptScheduler::agentGetName(State *state) {
	auto &scheduler = owner(state);
	auto *object = lua_gettop(state) == 1 ? scheduler.argumentAgent(state) : nullptr;
	if (!object)
		return luaL_error(state, "AgentGetName expects one active agent");
	const auto &name = scheduler._scenes[object->scene].definition.agents[object->agent].name;
	lua_pushlstring(state, name.c_str(), name.size());
	return 1;
}

uint ScriptScheduler::textMetric(AgentObject &object, bool countLines) {
	if (!_resources)
		return 0;
	const auto &record = _scenes[object.scene].definition.agents[object.agent];
	SceneInlineTransform transform;
	Diagnostic error;
	if (!record.inlineBytes.empty() && !SceneInlineReader::parse(record, transform, error))
		return 0;
	Common::String name = transform.textFont;
	if (name.empty()) {
		if (!loadProperties(object))
			return 0;
		const auto it = object.properties.entries.find(Preferences::hash("Text Font", 9));
		if (it == object.properties.entries.end() || it->_value.type != PropertyValue::kFontHandle)
			return 0;
		name = it->_value.string;
	}
	if (!FontReader::validName(name))
		return 0;
	auto cached = _lineHeights.find(name);
	if (!countLines && cached != _lineHeights.end())
		return cached->_value;
	FontDefinition font;
	if (!FontReader::load(*_resources, name, font, error)) {
		fail(_active->resource, error.code.c_str(), name.c_str());
		return 0;
	}
	_lineHeights[name] = font.lineHeight;
	if (!countLines)
		return font.lineHeight;
	if (!loadProperties(object))
		return 0;
	const auto &entries = object.properties.entries;
	const auto text = entries.find(Preferences::hash("Text String", 11));
	if (text == entries.end() || text->_value.type != PropertyValue::kString)
		return 0;
	auto metric = [&](const char *key, float fallback) {
		const auto it = entries.find(Preferences::hash(key, strlen(key)));
		return it != entries.end() && it->_value.type == PropertyValue::kFloat ? it->_value.components[0] : fallback;
	};
	Common::Array<FontLine> lines;
	if (!layoutText(text->_value.string, font.glyphs, metric("Text Width", 0), metric("Text Kerning", 1), lines))
		return 0;
	return lines.size();
}

static int pushFileText(lua_State *state) {
	const auto *data = static_cast<const ByteBuffer *>(lua_touserdata(state, 1));
	lua_pushlstring(state, data->empty() ? "" : (const char *)data->data(), data->size());
	return 1;
}

int ScriptScheduler::getTextFileContents(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 255 ||
	    memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))
		return luaL_error(state, "GetTextFileContents expects a text resource name");
	lua_pushcfunction(state, pushFileText);
	int status = 0;
	bool loaded;
	{
		const Common::String name(lua_tostring(state, 1));
		Common::String archive;
		Diagnostic error;
		ByteBuffer data;
		loaded = name.size() > 4 && name.hasSuffixIgnoreCase(".txt") && name[0] != '.' &&
		         Internal::isFlatResourceName(name) &&
		         owner(state)._resources->read(Common::Path(name), data, archive, error, 1024 * 1024) &&
		         (data.empty() || !memchr(data.data(), 0, data.size()));
		if (loaded) {
			lua_pushlightuserdata(state, &data);
			status = lua_pcall(state, 1, 1, 0);
		}
	}
	if (!loaded)
		return luaL_error(state, "Missing or invalid text resource");
	return status ? lua_error(state) : 1;
}

int ScriptScheduler::textGetLineHeight(State *state) {
	if (lua_gettop(state) != 1 || !lua_istable(state, 1))
		return luaL_error(state, "TextGetLineHeight expects an agent handle");
	auto &scheduler = owner(state);
	auto *object = scheduler.rootedAgentObject(state, false);
	const uint height = object ? scheduler.textMetric(*object, false) : 0;
	if (!height)
		return luaL_error(state, "Missing active text agent or font");
	lua_pushnumber(state, height);
	return 1;
}

int ScriptScheduler::textGetNumLines(State *state) {
	auto &scheduler = owner(state);
	auto *object = lua_gettop(state) == 1 && lua_istable(state, 1) ? scheduler.rootedAgentObject(state, false) : nullptr;
	const uint lines = object ? scheduler.textMetric(*object, true) : 0;
	if (!lines)
		return luaL_error(state, "TextGetNumLines expects an active text agent with valid metrics");
	lua_pushnumber(state, lines);
	return 1;
}

int ScriptScheduler::agentGetParent(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentGetParent expects one agent name or handle");
	AgentObject *child = nullptr;
	if (lua_type(state, 1) == LUA_TSTRING)
		child = scheduler.namedAgent(state);
	else if (lua_istable(state, 1))
		child = scheduler.rootedAgentObject(state, false);
	if (!child)
		return luaL_error(state, "Unknown active agent name or handle");

	int parent = -1;
	char message[192] = {};
	{
		Diagnostic error;
		SceneInlineTransform transform;
		const auto &record = scheduler._scenes[child->scene].definition.agents[child->agent];
		if (!SceneInlineReader::parse(record, transform, error))
			Common::sprintf_s(message, "%s: %s", error.code.c_str(), error.detail.c_str());
		else if (!scheduler.parentIndex(child->scene, child->agent, transform, parent))
			Common::strlcpy(message, "Unknown parent in active scene", sizeof(message));
	}
	if (*message)
		return luaL_error(state, "%s", message);
	if (parent < 0) {
		lua_pushnil(state);
		return 1;
	}
	pushAgentPair(state, *scheduler.agentObject(child->scene, parent));
	lua_rawgeti(state, -1, 1);
	return 1;
}

int ScriptScheduler::agentAttach(State *state) {
	const int count = lua_gettop(state);
	if ((count != 2 && count != 3) || (count == 3 && lua_type(state, 3) != LUA_TBOOLEAN))
		return luaL_error(state, "AgentAttach expects a child, parent and optional world-space flag");
	const bool keepWorld = count == 2 || lua_toboolean(state, 3);
	auto &scheduler = owner(state);
	auto *child = scheduler.positionAgent(state, kLocalSpace);
	lua_pushvalue(state, 2);
	lua_replace(state, 1);
	auto *parent = scheduler.positionAgent(state, kLocalSpace);
	if (!scheduler.attach(*child, *parent, keepWorld))
		return luaL_error(state, "Cannot attach agents across scenes or invalid parent chains");
	return 0;
}

int ScriptScheduler::agentAttachToNode(State *state) {
	if (lua_gettop(state) != 4 || lua_type(state, 3) != LUA_TSTRING || !lua_strlen(state, 3) ||
	    lua_strlen(state, 3) > 255 || memchr(lua_tostring(state, 3), 0, lua_strlen(state, 3)) ||
	    lua_type(state, 4) != LUA_TBOOLEAN || lua_toboolean(state, 4))
		return luaL_error(state, "Expected child, parent, joint name and local attachment");
	auto &scheduler = owner(state);
	auto *child = scheduler.positionAgent(state, kLocalSpace);
	const uint64 joint = Preferences::hash(lua_tostring(state, 3), lua_strlen(state, 3));
	lua_pushvalue(state, 2);
	lua_replace(state, 1);
	auto *parent = scheduler.positionAgent(state, kLocalSpace);
	if (!scheduler.attach(*child, *parent, false))
		return luaL_error(state, "Invalid joint attachment");
	child->attachedJoint = joint;
	return 0;
}

int ScriptScheduler::shaderSetLightGroup(State *state) {
	auto &scheduler = owner(state);
	auto *object = lua_gettop(state) == 2 ? scheduler.argumentAgent(state) : nullptr;
	if (!object || lua_type(state, 2) != LUA_TSTRING || lua_strlen(state, 2) > 255 ||
	    memchr(lua_tostring(state, 2), 0, lua_strlen(state, 2)) || !scheduler.loadProperties(*object))
		return luaL_error(state, "Expected an agent and a light group");
	auto &groups = object->properties.entries[0x430f07ce012c7fdaULL];
	groups.type = PropertyValue::kStringSet;
	groups.strings.clear();
	if (lua_strlen(state, 2))
		groups.strings.push_back(lua_tostring(state, 2));
	return 0;
}

bool ScriptScheduler::initPosition(AgentObject &object, Diagnostic &error) {
	if (object.hasPosition)
		return true;
	SceneInlineTransform transform;
	const auto &agent = _scenes[object.scene].definition.agents[object.agent];
	if (!SceneInlineReader::parse(agent, transform, error)) {
		error.resource = agent.name;
		return false;
	}
	object.authoredPosition = transform.position;
	object.localPosition = transform.position;
	object.localRotation = transform.quaternion;
	object.parented = transform.symbol != 0 || !transform.parentName.empty();
	object.hasPosition = true;
	return true;
}

ScriptScheduler::AgentObject *ScriptScheduler::positionAgent(State *state, PositionSpace space) {
	AgentObject *object = nullptr;
	if (space == kLocalSpace && lua_istable(state, 1)) {
		object = rootedAgentObject(state, false);
	} else {
		if (lua_type(state, 1) != LUA_TSTRING || !lua_strlen(state, 1) || lua_strlen(state, 1) > 4096)
			luaL_error(state, "Expected an agent name of 1 to 4096 bytes");
		object = namedAgent(state);
	}
	if (!object)
		luaL_error(state, "Unknown active agent");

	if (!object->hasPosition) {
		char message[192] = {};
		{
			Diagnostic error;
			if (!initPosition(*object, error))
				Common::sprintf_s(message, "%s: %s", error.code.c_str(), error.detail.c_str());
		}
		if (*message)
			luaL_error(state, "%s", message);
	}

	// A local position is also a world position only for an unparented agent.
	if (space == kWorldSpace && object->parented)
		luaL_error(state, "Unsupported nonzero inline Symbol");
	return object;
}

int ScriptScheduler::pushPosition(State *state, double x, double y, double z) {
	lua_newtable(state);
	lua_pushliteral(state, "x");
	lua_pushnumber(state, x);
	lua_rawset(state, -3);
	lua_pushliteral(state, "y");
	lua_pushnumber(state, y);
	lua_rawset(state, -3);
	lua_pushliteral(state, "z");
	lua_pushnumber(state, z);
	lua_rawset(state, -3);
	return 1;
}

void ScriptScheduler::setMousePosition(int x, int y) {
	_hiddenHit.clear();
	_cursorHit = nullptr;
	_cursorWarp = false;
	// Mouse positions address pixels. Sampling the centre keeps the two pixels
	// either side of a viewport midpoint distinct when scripts normalise deltas.
	_cursorX = CLIP((float(x) + .5f) / kScreenWidth, 0.0f, 1.0f);
	_cursorY = CLIP((float(y) - kActiveTop + .5f) / kActiveHeight, 0.0f, 1.0f);
}

bool ScriptScheduler::takeCursorWarp(int &x, int &y) {
	if (!_cursorWarp)
		return false;
	x = MIN(int(_cursorX * kScreenWidth), int(kScreenWidth) - 1);
	y = kActiveTop + MIN(int(_cursorY * kActiveHeight), int(kActiveHeight) - 1);
	setMousePosition(x, y);
	return true;
}

int ScriptScheduler::cursorCenter(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "CursorSetAtScreenCenter expects no arguments");
	pushPosition(state, .5f, .5f, 0.f);
	return cursorSetPos(state);
}

int ScriptScheduler::cursorSetPos(State *state) {
	if (lua_gettop(state) != 1 || !lua_istable(state, 1))
		return luaL_error(state, "CursorSetPos expects a screen position");
	const auto p = readPosition(state, "cursor", 1);
	auto &scheduler = owner(state);
	scheduler._cursorX = CLIP(p.x, 0.f, 1.f);
	scheduler._cursorY = CLIP(p.y, 0.f, 1.f);
	scheduler._hiddenHit.clear();
	scheduler._cursorHit = nullptr;
	scheduler._cursorWarp = true;
	return 0;
}

int ScriptScheduler::cursorGetPos(State *state) {
	if (lua_gettop(state) != 0)
		return luaL_error(state, "CursorGetPos expects no arguments");
	auto &scheduler = owner(state);
	return pushPosition(state, scheduler._cursorX, scheduler._cursorY, 0);
}

SceneInlineVector ScriptScheduler::readPosition(State *state, const char *kind, int index) {
	auto component = [&](const char *name) {
		lua_pushstring(state, name);
		lua_rawget(state, index);
		const float value = lua_tonumber(state, -1);
		uint32 bits;
		memcpy(&bits, &value, sizeof(bits));
		if (lua_type(state, -1) != LUA_TNUMBER || (bits & 0x7f800000) == 0x7f800000)
			luaL_error(state, "Expected finite numeric %s component %s", kind, name);
		lua_pop(state, 1);
		return value;
	};
	SceneInlineVector result;
	result.x = component("x");
	result.y = component("y");
	result.z = component("z");
	return result;
}

int ScriptScheduler::pushCreatedAgent(State *state) {
	auto *object = static_cast<AgentObject *>(lua_touserdata(state, 1));
	pushAgentPair(state, *object);
	lua_rawgeti(state, -1, 1);
	return 1;
}

int ScriptScheduler::agentCreate(State *state) {
	auto &scheduler = owner(state);
	if (lua_istable(state, 2)) {
		const auto *file = scheduler.propertyFileHandle(state, 2);
		const auto *value = propertyHandle(state, 2);
		if (file)
			lua_pushlstring(state, file->name.c_str(), file->name.size());
		else if (value && value->type == PropertyValue::kPropertySetHandle &&
		         (scheduler.propertyOwner(value) || scheduler.fileProperty(value)))
			lua_pushlstring(state, value->string.c_str(), value->string.size());
		else
			return luaL_error(state, "Expected live agent properties");
		lua_replace(state, 2);
	}
	const int arguments = lua_gettop(state);
	if ((arguments != 5 && arguments != 6) || lua_type(state, 1) != LUA_TSTRING ||
	    lua_type(state, 2) != LUA_TSTRING || lua_strlen(state, 1) > 255 || lua_strlen(state, 2) > 255 ||
	    (!lua_isnil(state, 3) && !lua_istable(state, 3)) || !lua_isnil(state, 4) ||
	    (arguments == 6 && lua_type(state, 6) != LUA_TBOOLEAN))
		return luaL_error(state, "AgentCreate expects name, properties, position or nil, nil, scene and optional hidden flag");
	const int scene = scheduler.activeSceneIndex(state, 5);
	if (scene < 0 || !scheduler._resources)
		return luaL_error(state, "AgentCreate requires a loaded active scene");
	auto &agents = scheduler._scenes[scene].definition.agents;
	uint oldScene, oldAgent;
	if (agents.size() >= 4096 || scheduler.activeAgent(lua_tostring(state, 1), lua_strlen(state, 1), oldScene, oldAgent))
		return luaL_error(state, "Duplicate agent name or scene agent limit exceeded");
	const auto position = lua_isnil(state, 3) ? SceneInlineVector() : readPosition(state, "position", 3);
	lua_pushvalue(state, lua_upvalueindex(1));
	lua_pushcclosure(state, pushCreatedAgent, 1);
	char message[192] = {};
	int status = 0;
	{
		SceneAgent record;
		record.name = Common::String(lua_tostring(state, 1), lua_strlen(state, 1));
		record.created = true;
		Common::String filename(lua_tostring(state, 2), lua_strlen(state, 2));
		if (!filename.hasSuffixIgnoreCase(".prop"))
			filename += ".prop";
		PropertySet props;
		Diagnostic error;
		if (!Internal::isAsciiResourceName(record.name) || !Internal::isAsciiResourceName(filename)) {
			Common::strlcpy(message, "Invalid agent or property name", sizeof(message));
		} else if (!PropertySetReader::load(*scheduler._resources, filename, props, error)) {
			Common::sprintf_s(message, "%s: %s: %s", error.code.c_str(), error.resource.c_str(), error.detail.c_str());
		} else {
			record.propertyResources.push_back(filename);
			scheduler._agentObjects.emplace_back();
			auto &object = scheduler._agentObjects.back();
			object.scene = scene;
			object.agent = agents.size();
			object.loaded = true;
			object.hasPosition = true;
			object.hidden = arguments == 6 && lua_toboolean(state, 6);
			object.authoredPosition = object.localPosition = position;
			object.localRotation.w = 1;
			object.propertyDefaults = props;
			object.properties = Common::move(props);
			lua_pushlightuserdata(state, &object);
			status = lua_pcall(state, 1, 1, 0);
			if (status)
				scheduler._agentObjects.pop_back();
			else {
				agents.push_back(Common::move(record));
				scheduler.agentSlot(scene, object.agent).object = &object;
			}
		}
	}
	if (status)
		return lua_error(state);
	if (*message)
		return luaL_error(state, "AgentCreate: %s", message);
	return 1;
}

int ScriptScheduler::agentDetach(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentDetach expects one agent");
	auto &scheduler = owner(state);
	auto *object = scheduler.positionAgent(state, kLocalSpace);
	if (!object->parented)
		return 0;
	if (!scheduler.detach(*object))
		return luaL_error(state, "Could not detach agent from its parent");
	return 0;
}

int ScriptScheduler::agentRotation(State *state, bool world, bool write) {
	if (lua_gettop(state) != (write ? 2 : 1) || (write && !lua_istable(state, 2)))
		return luaL_error(state, "Expected an agent and, for writes, a rotation vector");
	SceneInlineVector euler;
	if (write)
		euler = readPosition(state, "rotation");
	auto &scheduler = owner(state);
	auto *object = scheduler.positionAgent(state, kLocalSpace);
	if (!scheduler.rotation(*object, world, write, euler))
		return luaL_error(state, "Could not transform agent rotation");
	return write ? 0 : pushPosition(state, euler.x, euler.y, euler.z);
}

int ScriptScheduler::agentGetRot(State *state) {
	return agentRotation(state, false, false);
}

int ScriptScheduler::agentGetWorldRot(State *state) {
	return agentRotation(state, true, false);
}

int ScriptScheduler::agentSetRot(State *state) {
	return agentRotation(state, false, true);
}

int ScriptScheduler::agentSetWorldRot(State *state) {
	return agentRotation(state, true, true);
}

int ScriptScheduler::agentRestore(State *state) {
	if (lua_gettop(state) != 1 && (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TNUMBER || lua_tonumber(state, 2) != 1))
		return luaL_error(state, "AgentRestore expects an agent and optional position flag 1");
	auto *object = owner(state).positionAgent(state, kLocalSpace);
	object->localPosition = object->authoredPosition;
	return 0;
}

int ScriptScheduler::agentGetPos(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentGetPos expects one agent name or handle");
	const auto &p = owner(state).positionAgent(state, kLocalSpace)->localPosition;
	return pushPosition(state, p.x, p.y, p.z);
}

int ScriptScheduler::agentSetPos(State *state) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 2))
		return luaL_error(state, "AgentSetPos expects an agent and a position table");
	const SceneInlineVector position = readPosition(state, "position");
	owner(state).positionAgent(state, kLocalSpace)->localPosition = position;
	return 0;
}

int ScriptScheduler::agentGetAnglesTo(State *state) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 2))
		return luaL_error(state, "AgentGetAnglesTo expects an agent and a world position");
	const auto target = readPosition(state, "position");
	auto &scheduler = owner(state);
	const auto *object = scheduler.positionAgent(state, kLocalSpace);
	AgentPose pose;
	bool resolved;
	{
		Diagnostic error;
		resolved = scheduler.worldPose(object->scene, object->agent, pose, error);
	}
	if (!resolved)
		return luaL_error(state, "Cannot resolve look direction");
	Math::Vector3d delta(target.x, target.y, target.z);
	delta -= pose.position;
	pose.rotation.inverse().transform(delta);
	const double x = delta.x(), y = delta.y(), z = delta.z();
	const double horizontal = sqrt(x * x + z * z);
	lua_pushnumber(state, horizontal ? atan2(x, z) * 180 / M_PI : 0);
	lua_pushnumber(state, atan2(-y, horizontal) * 180 / M_PI);
	return 2;
}

int ScriptScheduler::agentGetSelectionCenter(State *state) {
	const int count = lua_gettop(state);
	if (count != 1 && (count != 2 || lua_type(state, 2) != LUA_TBOOLEAN))
		return luaL_error(state, "AgentGetSelectionCenter expects an agent and an optional world-space flag");
	auto &scheduler = owner(state);
	auto *object = scheduler.positionAgent(state, kLocalSpace);
	if (!scheduler.loadProperties(*object))
		return luaL_error(state, "Cannot load selection extents");
	const auto &props = object->properties.entries;
	const auto lo = props.find(Preferences::hash("Extents Min", 11));
	const auto hi = props.find(Preferences::hash("Extents Max", 11));
	if (lo == props.end() || hi == props.end() || lo->_value.type != PropertyValue::kVector3 ||
	    hi->_value.type != PropertyValue::kVector3)
		return luaL_error(state, "Expected selection extents");
	Math::Vector3d center;
	for (uint i = 0; i < 3; ++i)
		center(i, 0) = .5 * (double(lo->_value.components[i]) + hi->_value.components[i]);
	if (count == 2 && lua_toboolean(state, 2)) {
		AgentPose pose;
		bool resolved;
		{
			Diagnostic error;
			resolved = scheduler.worldPose(object->scene, object->agent, pose, error);
		}
		if (!resolved)
			return luaL_error(state, "Cannot resolve selection center");
		pose.rotation.transform(center);
		center += pose.position;
	}
	return pushPosition(state, center.x(), center.y(), center.z());
}

bool ScriptScheduler::scriptPose(AgentObject &object, AgentPose &pose, Diagnostic &error) {
	auto &scene = _scenes[object.scene];
	// Scripts can sample a joint before the first frame is displayed.
	// Use the same pose evaluator during replay and live playback.
	WorldMotion *motion = nullptr;
	if (object.attachedJoint && _resources) {
		if (!scene.jointSampler) {
			scene.jointSampler.reset(new WorldMotion());
			if (!scene.jointSampler->load(*_resources, *this, object.scene, error)) {
				scene.jointSampler.reset();
				return false;
			}
		}
		motion = scene.jointSampler.get();
		if (!motion->sample(*this, error))
			return false;
	}
	return worldPose(object.scene, object.agent, pose, error, motion);
}

int ScriptScheduler::agentSetWorldPos(State *state) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 2))
		return luaL_error(state, "AgentSetWorldPos expects an agent and a position");
	auto position = readPosition(state, "world position");
	auto &scheduler = owner(state);
	auto *object = scheduler.positionAgent(state, kLocalSpace);
	if (object->parented) {
		AgentPose pose;
		bool valid;
		{
			Diagnostic error;
			valid = scheduler.scriptPose(*object, pose, error);
		}
		if (!valid)
			return luaL_error(state, "Cannot resolve parent transform");
		// Express the displacement in the parent's frame. Removing the
		// child's local rotation leaves the joint and all ancestors intact.
		const auto &q = object->localRotation;
		Math::Quaternion inverse = Math::Quaternion(q.x, q.y, q.z, q.w) * pose.rotation.inverse();
		Math::Vector3d delta(position.x, position.y, position.z);
		delta -= pose.position;
		inverse.normalize().transform(delta);
		position.x = object->localPosition.x + delta.x();
		position.y = object->localPosition.y + delta.y();
		position.z = object->localPosition.z + delta.z();
		if (!(fabs(position.x) <= FLT_MAX && fabs(position.y) <= FLT_MAX && fabs(position.z) <= FLT_MAX))
			return luaL_error(state, "Invalid local position");
	}
	object->localPosition = position;
	return 0;
}

int ScriptScheduler::agentGetWorldPos(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentGetWorldPos expects one agent name or handle");
	auto &scheduler = owner(state);
	auto *object = scheduler.positionAgent(state, kLocalSpace);
	if (!object->parented) {
		const auto &p = object->localPosition;
		return pushPosition(state, p.x, p.y, p.z);
	}
	char message[192] = {};
	AgentPose pose;
	{
		Diagnostic error;
		if (!scheduler.scriptPose(*object, pose, error))
			Common::sprintf_s(message, "%s (%s): %s", error.code.c_str(), error.resource.c_str(), error.detail.c_str());
	}
	if (*message)
		return luaL_error(state, "%s", message);
	return pushPosition(state, pose.position.x(), pose.position.y(), pose.position.z());
}

bool ScriptScheduler::uiCamera(const AgentObject &object, SceneInlineVector &origin, double &halfHeight) {
	const auto &scene = _scenes[object.scene];
	if (!scene.name.hasPrefix("ui_") || object.localPosition.z != 0)
		return false;
	const Common::String cameraName = "cam_" + scene.name;
	const Common::String suffixName = scene.name + "_cam";
	for (uint i = 0; i < scene.definition.agents.size(); ++i) {
		const auto &record = scene.definition.agents[i];
		if (record.name != cameraName && record.name != suffixName)
			continue;
		SceneInlineTransform camera;
		Diagnostic error;
		if (record.propertyResources.size() != 1 || record.propertyResources[0] != "cam_ui.prop" ||
				!SceneInlineReader::parse(record, camera, error) || camera.symbol)
			return false;
		const auto &q = camera.quaternion;
		if (fabs(q.x) > 1e-6 || fabs(fabs(q.y) - 1) > 1e-6 || fabs(q.z) > 1e-6 || fabs(q.w) > 1e-6)
			return false;
		auto *cameraObject = agentObject(object.scene, i);
		if (!loadProperties(*cameraObject))
			return false;
		const auto &entries = cameraObject->properties.entries;
		const auto fov = entries.find(Preferences::hash("Field of View", 13));
		if (fov == entries.end() || fov->_value.type != PropertyValue::kFloat)
			return false;
		double degrees = fov->_value.components[0];
		origin = cameraObject->hasPosition ? cameraObject->localPosition : camera.position;
		if (!(degrees > 0 && degrees < 180 && origin.z > 0))
			return false;
		// Empirical fit for the original 16:9 UI camera on the z=0 plane.
		halfHeight = origin.z * tan(degrees * 0.75 * M_PI / 360.0);
		return true;
	}
	return false;
}

int ScriptScheduler::agentGetScreenPos(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentGetScreenPos expects one agent name");
	auto &scheduler = owner(state);
	auto *object = scheduler.positionAgent(state, kWorldSpace);
	SceneInlineVector origin;
	double halfHeight;
	if (!scheduler.uiCamera(*object, origin, halfHeight))
		return luaL_error(state, "Unsupported UI camera, scene or world plane");
	const auto &p = object->localPosition;
	const double x = 0.5 + (double(p.x) - origin.x) / (2 * halfHeight * 16 / 9);
	const double y = 0.5 - (double(p.y) - origin.y) / (2 * halfHeight);
	if (!(fabs(x) <= FLT_MAX && fabs(y) <= FLT_MAX))
		return luaL_error(state, "UI screen position out of range");
	return pushPosition(state, x, y, origin.z);
}

int ScriptScheduler::agentSetWorldPosFromScreenPos(State *state) {
	const int arguments = lua_gettop(state);
	const bool handle = lua_istable(state, 1);
	if (!lua_istable(state, 2) || (handle && arguments != 2 && arguments != 3) ||
			(!handle && (arguments != 3 || lua_type(state, 3) != LUA_TNUMBER || lua_tonumber(state, 3) != 0)))
		return luaL_error(state, "Expected a UI handle and position, optionally with finite world z, or an agent name, position and zero world z");
	const SceneInlineVector screen = readPosition(state, "screen");
	auto &scheduler = owner(state);
	if (handle) {
		auto *object = scheduler.positionAgent(state, kLocalSpace);
		const bool fixedWorldZ = arguments == 3;
		if (fixedWorldZ && lua_type(state, 3) != LUA_TNUMBER)
			return luaL_error(state, "Expected finite world z");
		const double worldZ = fixedWorldZ ? lua_tonumber(state, 3) : 0;
		if (fixedWorldZ && !(worldZ >= -FLT_MAX && worldZ <= FLT_MAX))
			return luaL_error(state, "Expected finite world z");
		if (!scheduler.placeAtNearPlane(*object, screen, fixedWorldZ, worldZ))
			return luaL_error(state, "Invalid UI near-plane projection");
		return 0;
	}
	auto *object = scheduler.positionAgent(state, kWorldSpace);
	SceneInlineVector origin;
	double halfHeight;
	if (!scheduler.uiCamera(*object, origin, halfHeight) || screen.z != origin.z)
		return luaL_error(state, "Unsupported UI camera, scene or depth");
	const double worldX = origin.x + (2.0 * screen.x - 1) * halfHeight * 16 / 9;
	const double worldY = origin.y + (1 - 2.0 * screen.y) * halfHeight;
	if (!(worldX >= -FLT_MAX && worldX <= FLT_MAX && worldY >= -FLT_MAX && worldY <= FLT_MAX))
		return luaL_error(state, "UI world position out of range");
	object->localPosition.x = worldX;
	object->localPosition.y = worldY;
	return 0;
}

ScriptScheduler::AgentObject *ScriptScheduler::scenePropertyObject(State *state) {
	const void *identity = lua_topointer(state, 1);
	for (auto &object : _agentObjects) {
		if (object.sceneProxy == identity && identity && object.scene < _scenes.size() &&
		    _scenes[object.scene].active && object.agent < _scenes[object.scene].definition.agents.size())
			return &object;
	}
	return nullptr;
}

int ScriptScheduler::pushSceneProperties(State *state, AgentObject &object) {
	if (!owner(state).loadProperties(object))
		return luaL_error(state, "Could not load scene properties");
	pushAgentPair(state, object);
	if (object.sceneProxy) {
		lua_rawgeti(state, -1, 3);
	} else {
		const int pair = lua_gettop(state);
		pushPropertyProxy(state, object);
		lua_pushvalue(state, -1);
		lua_rawseti(state, pair, 3);
		object.sceneProxy = lua_topointer(state, -1);
	}
	return 1;
}

int ScriptScheduler::agentGetSceneProperties(State *state) {
	auto *object = lua_gettop(state) == 1 ? owner(state).argumentAgent(state) : nullptr;
	if (!object)
		return luaL_error(state, "AgentGetSceneProperties expects an active agent");
	return pushSceneProperties(state, *object);
}

int ScriptScheduler::sceneGetAgentSceneProps(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 2 ? scheduler.activeSceneIndex(state) : -1;
	if (scene < 0)
		return luaL_error(state, "SceneGetAgentSceneProps expects an active scene and an agent");
	// Search the requested scene even when another scene has an agent
	// with the same name.
	if (lua_type(state, 2) == LUA_TSTRING) {
		const auto &agents = scheduler._scenes[scene].definition.agents;
		for (uint i = 0; i < agents.size(); ++i) {
			const auto &name = agents[i].name;
			if (name.size() == lua_strlen(state, 2) && !memcmp(name.c_str(), lua_tostring(state, 2), name.size()))
				return pushSceneProperties(state, *scheduler.agentObject(scene, i));
		}
	} else if (lua_istable(state, 2)) {
		lua_replace(state, 1);
		auto *object = scheduler.argumentAgent(state);
		if (object && object->scene == uint(scene))
			return pushSceneProperties(state, *object);
	}
	return luaL_error(state, "Expected an agent belonging to the scene");
}

int ScriptScheduler::agentGetProperties(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1)
		return luaL_error(state, "AgentGetProperties expects one agent");
	AgentObject *object = nullptr;
	if (lua_type(state, 1) == LUA_TSTRING) {
		object = scheduler.namedAgent(state);
	} else if (lua_istable(state, 1)) {
		const void *identity = lua_topointer(state, 1);
		for (auto &entry : scheduler._agentObjects) {
			if (entry.handle == identity && entry.scene < scheduler._scenes.size() &&
					scheduler._scenes[entry.scene].active) {
				object = &entry;
				break;
			}
		}
	}
	if (!object)
		return luaL_error(state, "Unknown active agent name or handle");
	pushAgentPair(state, *object);
	lua_rawgeti(state, -1, 2);
	return 1;
}

ScriptScheduler::AgentObject *ScriptScheduler::rootedAgentObject(State *state, bool properties) {
	const void *identity = lua_topointer(state, 1);
	for (auto &entry : _agentObjects) {
		if ((properties ? entry.proxy : entry.handle) != identity || entry.scene >= _scenes.size() ||
				!_scenes[entry.scene].active ||
				entry.agent >= _scenes[entry.scene].definition.agents.size())
			continue;
		lua_pushlightuserdata(state, &entry);
		lua_rawget(state, LUA_REGISTRYINDEX);
		if (!lua_istable(state, -1))
			return nullptr;
		lua_rawgeti(state, -1, properties ? 2 : 1);
		if (!lua_rawequal(state, 1, -1))
			return nullptr;
		return &entry;
	}
	return nullptr;
}

Common::String ScriptScheduler::textureOverride(const Common::String &name, const Common::String &source) const {
	uint scene, agent;
	if (activeAgent(name.c_str(), name.size(), scene, agent)) {
		const auto *object = existingAgent(scene, agent);
		if (object)
			for (const auto &pair : object->textures)
				if (source.equalsIgnoreCase(pair.source))
					return pair.replacement;
	}
	return source;
}

int ScriptScheduler::shaderOverrideTexture(State *state) {
	auto &scheduler = owner(state);
	AgentObject *object = lua_gettop(state) == 3 ? scheduler.argumentAgent(state) : nullptr;
	if (!object)
		return luaL_error(state, "ShaderOverrideTexture expects an active agent and two textures");
	const char *names[2];
	size_t lengths[2];
	for (int i = 0; i < 2; ++i) {
		if (lua_type(state, i + 2) == LUA_TSTRING) {
			names[i] = lua_tostring(state, i + 2);
			lengths[i] = lua_strlen(state, i + 2);
		} else {
			const auto *value = propertyHandle(state, i + 2);
			if (!value || value->type != PropertyValue::kTextureHandle)
				return luaL_error(state, "Invalid shader texture handle");
			names[i] = value->string.c_str();
			lengths[i] = value->string.size();
		}
		if (!lengths[i] || lengths[i] > 255 || names[i][0] == '.' ||
				!Internal::isFlatResourceName(Common::String(names[i], lengths[i])))
			return luaL_error(state, "Invalid shader texture name");
	}
	{
		Common::String source(names[0], lengths[0]), replacement(names[1], lengths[1]);
		if (!source.hasSuffixIgnoreCase(".d3dtx"))
			source += ".d3dtx";
		if (!replacement.hasSuffixIgnoreCase(".d3dtx"))
			replacement += ".d3dtx";
		for (auto &pair : object->textures) {
			if (source.equalsIgnoreCase(pair.source)) {
				pair.replacement = replacement;
				++scheduler._animationRevision;
				return 0;
			}
		}
		if (object->textures.size() < 64) {
			object->textures.push_back({source, replacement});
			++scheduler._animationRevision;
			return 0;
		}
	}
	return luaL_error(state, "Agent texture override limit exceeded");
}

bool ScriptScheduler::isAgentHidden(const Common::String &name) const {
	uint scene, agent;
	return activeAgent(name.c_str(), name.size(), scene, agent) && isAgentHidden(scene, agent);
}

bool ScriptScheduler::isAgentHidden(uint scene, uint agent) const {
	const auto *object = existingAgent(scene, agent);
	if (object)
		return object->hidden;
	return scene < _scenes.size() && agent < _scenes[scene].definition.agents.size() &&
	       initiallyHidden(_scenes[scene], agent);
}

const PropertySet *ScriptScheduler::agentProperties(uint scene, uint agent) const {
	const auto *object = existingAgent(scene, agent);
	return object && object->loaded ? &object->properties : nullptr;
}

ScriptScheduler::AgentObject *ScriptScheduler::argumentAgent(State *state) {
	if (lua_type(state, 1) == LUA_TSTRING)
		return namedAgent(state);
	if (lua_istable(state, 1))
		return rootedAgentObject(state, false);
	return nullptr;
}

float ScriptScheduler::pathSpeedScale(const Common::String &name) const {
	uint scene, agent;
	if (activeAgent(name.c_str(), name.size(), scene, agent)) {
		const auto *object = existingAgent(scene, agent);
		if (object)
			return object->speedScale;
	}
	return 1.0f;
}

int ScriptScheduler::pathAgentSetSpeedScale(State *state) {
	if (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TNUMBER)
		return luaL_error(state, "PathAgentSetSpeedScale expects an agent and a speed scale");
	const float speed = lua_tonumber(state, 2);
	uint32 bits;
	memcpy(&bits, &speed, sizeof(bits));
	auto *object = owner(state).argumentAgent(state);
	if (!object || (bits & 0x7f800000) == 0x7f800000 || speed < 0)
		return luaL_error(state, "Invalid path agent or speed scale");
	object->speedScale = speed;
	return 0;
}

bool ScriptScheduler::agentSelectable(const Common::String &name, bool authored) const {
	uint scene, agent;
	if (activeAgent(name.c_str(), name.size(), scene, agent)) {
		return agentSelectable(scene, agent, authored);
	}
	return authored;
}

bool ScriptScheduler::agentSelectable(uint scene, uint agent, bool authored) const {
	if (scene >= _scenes.size() || !_scenes[scene].active || agent >= _scenes[scene].definition.agents.size())
		return authored;
	const auto *object = existingAgent(scene, agent);
	if (object && object->loaded) {
		const auto value = object->properties.entries.find(kGameSelectable);
		if (value != object->properties.entries.end() && value->_value.type == PropertyValue::kBool)
			return value->_value.integer != 0;
	}
	return object && object->selectable >= 0 ? object->selectable != 0 : authored;
}

int ScriptScheduler::agentSetSelectable(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TBOOLEAN)
		return luaL_error(state, "AgentSetSelectable expects an agent and a boolean");
	AgentObject *object = scheduler.argumentAgent(state);
	if (!object) {
		if (lua_type(state, 1) == LUA_TSTRING) {
			const size_t length = lua_strlen(state, 1);
			if (length && length <= 255 &&
			    Internal::isAsciiResourceName(Common::String(lua_tostring(state, 1), length)))
				return 0;
		}
		return luaL_error(state, "Invalid active AgentSetSelectable agent");
	}
	const int8 value = lua_toboolean(state, 2) ? 1 : 0;
	if (object->selectable != value) {
		object->selectable = value;
		++scheduler._animationRevision;
	}
	if (object->loaded) {
		PropertyValue &selectable = object->properties.entries[kGameSelectable];
		selectable.type = PropertyValue::kBool;
		selectable.integer = value;
		object->overrides[kGameSelectable] = true;
	}
	return 0;
}

int ScriptScheduler::agentHide(State *state) {
	const int arguments = lua_gettop(state);
	if (arguments < 1 || arguments > 3 || (arguments >= 2 && lua_type(state, 2) != LUA_TBOOLEAN) ||
	    (arguments == 3 && lua_type(state, 3) != LUA_TBOOLEAN))
		return luaL_error(state, "AgentHide expects an agent and up to two optional booleans");
	auto &scheduler = owner(state);
	auto *object = scheduler.argumentAgent(state);
	if (!object)
		return luaL_error(state, "Invalid active AgentHide name or handle");
	if (arguments == 3 && lua_toboolean(state, 3)) {
		const bool hidden = lua_toboolean(state, 2);
		char message[256] = {};
		// Finish all C++ array/string lifetimes before Lua can longjmp on an error.
		const bool applied = [&]() -> bool {
			const auto &agents = scheduler._scenes[object->scene].definition.agents;
			const uint32 kMaxIndexBytes = 8 * 1024 * 1024;
			if (agents.size() > 4096) {
				Common::strlcpy(message, "AgentHide descendant index exceeds agent limit", sizeof(message));
				return false;
			}
			uint32 indexBytes = 0;
			Common::Array<uint> children;
			Common::Array<int> parentIndices;
			for (uint i = 0; i < agents.size(); ++i)
				parentIndices.push_back(-1);
			for (uint i = 0; i < agents.size(); ++i) {
				const auto &record = agents[i];
				if (record.inlineBytes.size() > kMaxIndexBytes - indexBytes) {
					Common::strlcpy(message, "AgentHide descendant index exceeds byte limit", sizeof(message));
					return false;
				}
				indexBytes += record.inlineBytes.size();
				for (const auto &layer : record.inheritedInline) {
					if (layer.size() > kMaxIndexBytes - indexBytes) {
						Common::strlcpy(message, "AgentHide descendant index exceeds byte limit", sizeof(message));
						return false;
					}
					indexBytes += layer.size();
				}
				SceneInlineTransform transform;
				Diagnostic error;
				if (!SceneInlineReader::parse(record, transform, error)) {
					Common::strlcpy(message, Common::String::format("AgentHide descendant index: %s: %s",
						error.code.c_str(), record.name.c_str()).c_str(), sizeof(message));
					return false;
				}
				int parent = -1;
				// A composite UI scene can include a child of an agent in a
				// different scene. Such an edge cannot lead to a local child.
				if (!scheduler.parentIndex(object->scene, i, transform, parent) &&
				    (transform.parentName.empty() || parent >= 0)) {
					Common::strlcpy(message, Common::String::format("AgentHide descendant index has unresolved parent: %s",
						record.name.c_str()).c_str(), sizeof(message));
					return false;
				}
				parentIndices[i] = parent;
			}
			// Parent links form a functional graph. Check the entire graph,
			// including components unrelated to the agent being hidden.
			Common::Array<byte> visit;
			for (uint i = 0; i < agents.size(); ++i)
				visit.push_back(0);
			for (uint i = 0; i < agents.size(); ++i) {
				int current = i;
				while (current >= 0 && visit[current] == 0) {
					visit[current] = 1;
					current = parentIndices[current];
				}
				if (current >= 0 && visit[current] == 1) {
					Common::strlcpy(message, Common::String::format("AgentHide descendant index has cyclic parent: %s",
						agents[current].name.c_str()).c_str(), sizeof(message));
					return false;
				}
				current = i;
				while (current >= 0 && visit[current] == 1) {
					visit[current] = 2;
					current = parentIndices[current];
				}
			}
			// Traverse the validated tree once. In the menu the button shadows
			// are grandchildren, sometimes stored before their parent buttons.
			Common::Array<Common::Array<uint> > byParent;
			byParent.resize(parentIndices.size());
			for (uint i = 0; i < parentIndices.size(); ++i) {
				if (parentIndices[i] >= 0)
					byParent[parentIndices[i]].push_back(i);
			}
			children = byParent[object->agent];
			for (uint i = 0; i < children.size(); ++i)
				children.push_back(byParent[children[i]]);
			Common::Array<AgentObject *> affected;
			for (uint child : children)
				affected.push_back(scheduler.agentObject(object->scene, child));
			object->hidden = hidden;
			for (auto *child : affected)
				child->hidden = hidden;
			return true;
		}();
		if (!applied)
			return luaL_error(state, "%s", message);
		return 0;
	}
	object->hidden = arguments == 1 || lua_toboolean(state, 2);
	return 0;
}

int ScriptScheduler::gameLogicSetAgent(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 1 || !lua_istable(state, 1))
		return luaL_error(state, "GameLogicSetAgent expects one agent handle");
	auto *entry = scheduler.rootedAgentObject(state, false);
	if (!entry)
		return luaL_error(state, "Invalid active GameLogicSetAgent handle");
	if (scheduler._selectedGameLogicAgent && scheduler._selectedGameLogicAgent != entry)
		return luaL_error(state, "GameLogicSetAgent replacement is unsupported");
	if (!scheduler._selectedGameLogicAgent) {
		scheduler._selectedGameLogicAgent = entry;
		for (Task *task = scheduler._active; task; task = task->parent)
			if (task->active)
				task->selectedGameLogicAgent = true;
	}
	return 0;
}

bool ScriptScheduler::loadProperties(AgentObject &object) {
	Diagnostic error;
	if (resolveProperties(object, error))
		return true;
	if (!error.code.empty())
		fail(_active->resource, error.code.c_str(), error.resource.c_str());
	return false;
}

bool ScriptScheduler::authoredProperties(const SceneAgent &agent, PropertySet &staged, Diagnostic &error) {
	for (const auto &filename : agent.propertyResources) {
		auto *file = loadPropertyFile(filename, error);
		if (!file)
			return false;

		// Two modules may bring in the same base set. As with file
		// inheritance, the earlier source has priority in that diamond.
		bool sharedBase = false;
		for (const auto &source : file->values.sources)
			for (const auto &seen : staged.sources)
				sharedBase |= seen.equalsIgnoreCase(source);
		staged.sources.push_back(file->values.sources);
		for (const auto &entry : file->values.entries) {
			if (staged.entries.contains(entry._key)) {
				if (sharedBase)
					continue;
				error.code = "property_duplicate";
				error.resource = filename;
				error.detail = "Conflicting agent property sources";
				return false;
			}
			staged.entries[entry._key] = entry._value;
		}
	}
	PropertySet overrides;
	if (!SceneInlineReader::overrides(agent, overrides, error)) {
		error.resource = agent.name;
		return false;
	}
	// Scene values form the top authored layer. A later PropertyRemove
	// discards the script's local change and reveals this value again.
	for (const auto &entry : overrides.entries)
		staged.entries[entry._key] = entry._value;
	return true;
}

bool ScriptScheduler::resolveProperties(AgentObject &object, Diagnostic &error) {
	if (object.loaded)
		return true;
	const auto &agent = _scenes[object.scene].definition.agents[object.agent];
	PropertySet staged;
	if (!authoredProperties(agent, staged, error))
		return false;
	object.propertyDefaults = staged;
	if (_scenes[object.scene].name == _logicScene && _logicState.contains(agent.name)) {
		const auto &saved = _logicState[agent.name];
		for (const auto &entry : saved.entries) {
			auto current = staged.entries.find(entry._key);
			if (current != staged.entries.end() && current->_value.type == entry._value.type) {
				current->_value = entry._value;
				object.overrides[entry._key] = true;
			}
		}
	}
	const auto world = _worldActions.find(_scenes[object.scene].definition.filename);
	if (!agent.created && world != _worldActions.end()) {
		const auto saved = world->_value.find(agent.name);
		if (saved != world->_value.end()) {
			for (const auto &entry : saved->_value.entries) {
				if (entry._key == kActionVisible) {
					object.hidden = !entry._value.integer;
				} else {
					auto current = staged.entries.find(entry._key);
					if (current != staged.entries.end() && current->_value.type == entry._value.type)
						current->_value = entry._value;
				}
			}
		}
	}
	object.properties = Common::move(staged);
	object.loaded = true;
	if (object.selectable >= 0) {
		PropertyValue &selectable = object.properties.entries[kGameSelectable];
		selectable.type = PropertyValue::kBool;
		selectable.integer = object.selectable;
		object.overrides[kGameSelectable] = true;
	}
	return true;
}

PropertyValue *ScriptScheduler::lookupAgentProperty(State *state, AgentObject &object, uint64 key) {
	auto it = object.properties.entries.find(key);
	if (it == object.properties.entries.end())
		return nullptr;
	// Property sets and timeline channels contain only symbols. A script
	// lookup supplies the spelling needed by a later group notification.
	const auto type = it->_value.type;
	if ((type == PropertyValue::kBool || type == PropertyValue::kSoundHandle) &&
	    !object.propertyNames.contains(key) && validCallbackString(state, 2))
		object.propertyNames[key] = lua_tostring(state, 2);
	return &it->_value;
}

PropertyValue *ScriptScheduler::agentProperty(State *state, uint64 &key) {
	auto &scheduler = owner(state);
	auto &object = *static_cast<AgentObject *>(lua_touserdata(state, lua_upvalueindex(2)));
	const bool scene = lua_topointer(state, 1) == object.sceneProxy;
	if (!lua_istable(state, 1) || (!scene && lua_topointer(state, 1) != object.proxy) || lua_type(state, 2) != LUA_TSTRING)
		luaL_error(state, "Invalid agent property receiver or key");
	if (object.scene >= scheduler._scenes.size() || !scheduler._scenes[object.scene].active ||
			object.agent >= scheduler._scenes[object.scene].definition.agents.size())
		luaL_error(state, "Stale agent property receiver");
	if (!scheduler.loadProperties(object))
		luaL_error(state, "Could not load agent properties");
	key = Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2));
	if (scene) {
		auto found = object.propertyDefaults.entries.find(key);
		return found == object.propertyDefaults.entries.end() ? nullptr : &found->_value;
	}
	return lookupAgentProperty(state, object, key);
}

const PropertyValue *ScriptScheduler::propertyHandle(State *state, int index) {
	lua_pushvalue(state, index);
	lua_pushlightuserdata(state, &propertyHandleMapKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	lua_insert(state, -2);
	lua_rawget(state, -2);
	const auto *value = static_cast<const PropertyValue *>(lua_touserdata(state, -1));
	lua_pop(state, 2);
	return value;
}

static void pushScriptObject(lua_State *state) {
	lua_newtable(state);
	lua_pushliteral(state, "__ScriptObject");
	lua_newuserdata(state, 0);
	lua_rawset(state, -3);
}

bool ScriptScheduler::activeChoreHandle(const PropertyValue *value) const {
	return value && value->type == PropertyValue::kChoreHandle && !value->string.empty() && propertyOwner(value);
}

const ScriptScheduler::AgentObject *ScriptScheduler::propertyOwner(const PropertyValue *value) const {
	for (const auto &element : _containerResources)
		if (&element.value == value)
			value = element.source;
	for (const auto &object : _agentObjects) {
		if (!object.loaded || object.scene >= _scenes.size() || !_scenes[object.scene].active)
			continue;
		for (const auto &entry : object.properties.entries)
			if (&entry._value == value)
				return &object;
		if (object.sceneProxy) {
			for (const auto &entry : object.propertyDefaults.entries)
				if (&entry._value == value)
					return &object;
		}
	}
	return nullptr;
}

ScriptScheduler::ControllerObject *ScriptScheduler::rootedController(State *state) {
	if (!lua_istable(state, 1))
		return nullptr;
	const void *identity = lua_topointer(state, 1);
	for (auto &controller : _controllers) {
		if (controller.handle != identity || controller.clockScene() >= _scenes.size() ||
		    !_scenes[controller.clockScene()].active)
			continue;
		lua_pushlightuserdata(state, &controller);
		lua_rawget(state, LUA_REGISTRYINDEX);
		const bool canonical = lua_rawequal(state, 1, -1);
		lua_pop(state, 1);
		if (canonical)
			return &controller;
	}
	return nullptr;
}

// Called through lua_pcall, so Lua allocation failures do not skip a live
// ChoreDefinition or Diagnostic destructor in chorePlay.
int ScriptScheduler::pushControllerTable(State *state) {
	auto *controller = static_cast<ControllerObject *>(lua_touserdata(state, 1));
	pushScriptObject(state);
	lua_pushlightuserdata(state, controller);
	lua_pushvalue(state, -2);
	lua_rawset(state, LUA_REGISTRYINDEX);
	return 1;
}

bool ScriptScheduler::signedChorePriority(State *state, int index, int &priority) {
	if (lua_type(state, index) != LUA_TNUMBER)
		return false;
	const double value = lua_tonumber(state, index);
	uint64 bits;
	memcpy(&bits, &value, sizeof(bits));
	if ((bits & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL ||
	    value < -100000 || value > 100000 || value != int(value))
		return false;
	priority = int(value);
	return true;
}

int ScriptScheduler::waitForController(State *state) {
	auto &scheduler = owner(state);
	if (scheduler._controllers.empty())
		return luaL_error(state, "ChorePlayAndWait did not create a controller");
	scheduler._controllers.back().privateWait = true;
	lua_replace(state, 1);
	lua_settop(state, 1);
	return controllerWait(state);
}

int ScriptScheduler::chorePlay(State *state) {
	if (lua_gettop(state) == 2 && lua_istable(state, 1) && propertyHandle(state, 1)) {
		// Ambient look controls use a negative priority beneath scripted
		// gestures. The property remains bound to its owning scene.
		int priority = 0;
		if (!signedChorePriority(state, 2, priority))
			return luaL_error(state, "Expected a signed integer chore priority");
		return playTimeline(state, priority);
	}
	if (lua_gettop(state) == 1 && lua_type(state, 1) == LUA_TSTRING)
		return playTimeline(state);
	if (lua_gettop(state) == 1 && lua_istable(state, 1))
		return propertyHandle(state, 1) ? playTimeline(state) : playLoadedChore(state, false);
	const bool named = lua_type(state, 1) == LUA_TSTRING;
	if (lua_gettop(state) != 4 || (!named && !lua_istable(state, 1)) || lua_type(state, 2) != LUA_TNUMBER ||
			lua_tonumber(state, 2) != 100 || lua_type(state, 3) != LUA_TSTRING ||
			lua_strlen(state, 3) != 7 || memcmp(lua_tostring(state, 3), "default", 7) ||
			lua_type(state, 4) != LUA_TSTRING)
		return luaL_error(state, "ChorePlay expects chore name or handle, priority 100, default agent and target name");
	auto &scheduler = owner(state);
	const PropertyValue *source = named ? nullptr : propertyHandle(state, 1);
	uint targetScene, targetAgent;
	if (!scheduler.activeAgent(lua_tostring(state, 4), lua_strlen(state, 4), targetScene, targetAgent))
		return luaL_error(state, "ChorePlay target agent is not active");
	if (!source || scheduler._scenes[targetScene].world ||
	    scheduler._scenes[targetScene].name.hasPrefix("ui_"))
		return playTimeline(state, 100, scheduler.agentObject(targetScene, targetAgent));
	if (!scheduler.activeChoreHandle(source))
		return luaL_error(state, "ChorePlay requires an active Chore property handle");
	if (!scheduler._resources || scheduler._controllers.size() >= kMaxControllers)
		return luaL_error(state, "ChorePlay resource or controller limit unavailable");
	// Allocate the protected entry before publishing a ControllerObject.
	lua_pushcfunction(state, pushControllerTable);
	char message[256] = {};
	ControllerObject *controller = nullptr;
	{
		ChoreDefinition chore;
		Diagnostic error;
		float length = 0;
		VectorTrack scale;
		const bool button = source->string.equalsIgnoreCase("ui_menu_text_select.chore") ||
		                    source->string.equalsIgnoreCase("ui_menu_text_deselect.chore");
		if (!scheduler.readChore(source->string, chore, error) ||
				!ChoreReader::playbackLength(chore, length, error) ||
				(button && !scale.parseButton(chore, error))) {
			Common::strlcpy(message, Common::String::format("ChorePlay: %s: %s",
				error.code.c_str(), error.detail.c_str()).c_str(), sizeof(message));
		} else if (chore.bytes.size() > scheduler._controllerByteLimit ||
				scheduler._controllerRetainedBytes > scheduler._controllerByteLimit - chore.bytes.size()) {
			Common::strlcpy(message, "ChorePlay retained chore byte limit exceeded", sizeof(message));
		} else {
			scheduler._controllers.emplace_back();
			controller = &scheduler._controllers.back();
			controller->chore = Common::move(chore);
			controller->scale = Common::move(scale);
			controller->targetScene = targetScene;
			controller->targetAgent = targetAgent;
			controller->length = length;
		}
	}
	if (!controller) {
		lua_pop(state, 1);
		return luaL_error(state, "%s", message);
	}
	lua_pushlightuserdata(state, controller);
	const int status = lua_pcall(state, 1, 1, 0);
	if (status) {
		scheduler._controllers.pop_back();
		return lua_error(state);
	}
	controller->handle = lua_topointer(state, -1);
	scheduler._controllerRetainedBytes += controller->chore.bytes.size();
	return 1;
}

bool ScriptScheduler::textScale(uint scene, uint agent, SceneInlineVector &scale) const {
	MenuValue value;
	if (timelineSample(scene, agent, 0x9808c3612c17497cULL, value) && value.type == MenuValue::kVector) {
		scale.x = value.components[0];
		scale.y = value.components[1];
		scale.z = value.components[2];
		return true;
	}
	const ControllerObject *latest = nullptr;
	for (const auto &controller : _controllers) {
		if (controller.targetScene == scene && controller.targetAgent == agent && !controller.stopped && !controller.dialogId && controller.animationName.empty())
			latest = &controller;
	}
	return latest && latest->scale.sample(latest->time, scale);
}

int ScriptScheduler::controllerIsPlaying(State *state) {
	if (auto *track = lua_gettop(state) == 1 ? owner(state).soundController(state) : nullptr) {
		lua_pushboolean(state, !track->stopped && !track->paused);
		return 1;
	}
	auto *controller = lua_gettop(state) == 1 ? owner(state).rootedController(state) : nullptr;
	if (!controller)
		return luaL_error(state, "ControllerIsPlaying expects an active controller handle");
	lua_pushboolean(state, !controller->stopped && !controller->paused && controller->time < controller->length);
	return 1;
}

int ScriptScheduler::controllerWait(State *state) {
	auto &scheduler = owner(state);
	if (scheduler._active && lua_gettop(state) == 1) {
		if (auto *track = scheduler.soundController(state)) {
			if (track->stopped)
				return 0;
			scheduler._active->waitingSound = track;
			return lua_yield(state, 0);
		}
	}
	auto *controller = lua_gettop(state) == 1 ? scheduler.rootedController(state) : nullptr;
	if (!controller || !scheduler._active)
		return luaL_error(state, "ControllerWait expects an active controller handle");
	if (controller->stopped || controller->time >= controller->length)
		return 0;
	// Scene time scales, seeking, loops and interruption all affect completion.
	scheduler._active->waitingController = controller;
	return lua_yield(state, 0);
}

int ScriptScheduler::controllerKill(State *state) {
	// Scene cleanup also visits optional controllers that were never started.
	if (lua_gettop(state) == 1 && lua_isnil(state, 1))
		return 0;
	return controllerStop(state);
}

int ScriptScheduler::controllerStop(State *state) {
	if (auto *track = lua_gettop(state) == 1 ? owner(state).soundController(state) : nullptr) {
		track->fade(0, 0, SoundPlayback::kStop);
		return 0;
	}
	auto *controller = lua_gettop(state) == 1 ? owner(state).rootedController(state) : nullptr;
	if (!controller)
		return luaL_error(state, "ControllerStop expects an active controller handle");
	controller->stopped = true;
	if (auto *dialog = owner(state).dialogById(controller->dialogId))
		dialog->cancelled = true;
	return 0;
}

int ScriptScheduler::controllerSetScene(State *state) {
	auto &scheduler = owner(state);
	auto *controller = lua_gettop(state) == 2 ? scheduler.rootedController(state) : nullptr;
	const int scene = scheduler.activeSceneIndex(state, 2);
	if (!controller || controller->dialogId || scene < 0)
		return luaL_error(state, "ControllerSetScene expects a playback controller and an active scene");
	controller->ownerScene = scene;
	return 0;
}

int ScriptScheduler::controllerGetLength(State *state) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "ControllerGetLength expects one controller");
	if (auto *track = owner(state).soundController(state)) {
		lua_pushnumber(state, track->data.duration);
		return 1;
	}
	auto *controller = owner(state).rootedController(state);
	if (!controller)
		return luaL_error(state, "Invalid ControllerGetLength handle");
	lua_pushnumber(state, controller->length);
	return 1;
}

int ScriptScheduler::controllerSetTime(State *state) {
	if (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TNUMBER)
		return luaL_error(state, "ControllerSetTime expects controller and numeric time");
	if (auto *track = owner(state).soundController(state)) {
		if (!track->seek(lua_tonumber(state, 2)))
			return luaL_error(state, "Invalid sound controller time");
		return 0;
	}
	auto *controller = owner(state).rootedController(state);
	if (!controller)
		return luaL_error(state, "Invalid ControllerSetTime handle");
	const double time = lua_tonumber(state, 2);
	if (!(time >= 0 && time <= FLT_MAX))
		return luaL_error(state, "Invalid chore controller time");
	// Reversing an in-progress transition seeks by the remaining time
	// of the old chore. The reverse chore can be shorter.
	controller->time = MIN(controller->length, static_cast<float>(time));
	if (auto *dialog = owner(state).dialogById(controller->dialogId)) {
		dialog->elapsed = controller->time;
		owner(state).sampleTimeline(dialog->timeline, dialog->elapsed);
	}
	if (controller->timeline.clip.duration() > 0)
		owner(state).sampleTimeline(controller->timeline, controller->time);
	return 0;
}

// Stack on entry: visible table, private value.
static void associateScriptObject(lua_State *state, char *key, uint &spareSlots) {
	lua_pushlightuserdata(state, key);
	lua_rawget(state, LUA_REGISTRYINDEX);
	const int map = lua_gettop(state);
	uint live = 0;
	const bool rebuild = !spareSlots;
	if (rebuild) {
		// Lua 5.0 writes a temporary entry before allocating on rehash. Grow a
		// detached map so an allocation error cannot disturb the published map.
		lua_newtable(state);
		lua_getmetatable(state, map);
		lua_setmetatable(state, -2);
		lua_pushnil(state);
		while (lua_next(state, map)) {
			lua_pushvalue(state, -2);
			lua_pushvalue(state, -2);
			lua_rawset(state, map + 1);
			lua_pop(state, 1);
			++live;
		}
	}
	lua_pushvalue(state, map - 2);
	lua_pushvalue(state, map - 1);
	lua_rawset(state, -3);
	if (rebuild) {
		const auto *table = static_cast<const Table *>(lua_topointer(state, -1));
		// Leave one free node: consuming the final node triggers the next rehash.
		spareSlots = sizenode(table) - (live + 1) - 1;
		lua_pushlightuserdata(state, key);
		lua_insert(state, -2);
		lua_rawset(state, LUA_REGISTRYINDEX); // Replaces an existing key.
	} else {
		--spareSlots;
	}
	lua_pop(state, 2); // Map and private value. Leave the visible table.
}

void ScriptScheduler::pushPropertyHandle(State *state, PropertyValue &value) {
	if (value.type != PropertyValue::kStringArray && value.type != PropertyValue::kChoreArray &&
			value.type != PropertyValue::kSoundArray && value.string.empty() &&
			(value.type != PropertyValue::kAnimOrChore || value.secondary.empty())) {
		lua_pushnil(state);
		return;
	}
	pushScriptObject(state);
	if (value.type == PropertyValue::kPropertySetHandle)
		setPropertyFileMetatable(state);
	// Loaded property maps never grow. The scheduler closes Lua before clearing them.
	lua_pushlightuserdata(state, &value);
	associateScriptObject(state, &propertyHandleMapKey, _propertyHandleSpareSlots);
}

void ScriptScheduler::pushMeshHandle(State *state, const PropertyValue &value) {
	if (value.type != PropertyValue::kD3DMeshHandle)
		luaL_error(state, "Unsupported D3DMesh handle type");
	const size_t length = value.string.size();
	if (!length) {
		lua_pushnil(state);
		return;
	}
	if (length <= 8 || length > 255 || !value.string.hasSuffixIgnoreCase(".d3dmesh") || value.string[0] == '.')
		luaL_error(state, "Invalid D3DMesh resource name");
	char folded[256];
	for (size_t i = 0; i < length; ++i) {
		const byte c = value.string[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			luaL_error(state, "Invalid D3DMesh resource name");
		folded[i] = c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
	}
	// Read the existing, VM-rooted map before allocating a new handle.
	lua_pushlightuserdata(state, &meshHandleMapKey);
	lua_rawget(state, LUA_REGISTRYINDEX); // map
	lua_pushlstring(state, folded, length);
	lua_rawget(state, -2);
	if (lua_istable(state, -1)) {
		lua_remove(state, -2);
		return;
	}
	lua_pop(state, 1);
	// Preserve the original spelling on the userdata. Native lookups
	// resolve the canonical name through the private registry.
	lua_newtable(state); // map, handle
	lua_pushliteral(state, "__ScriptObject");
	char *resource = static_cast<char *>(lua_newuserdata(state, length + 1));
	memcpy(resource, value.string.c_str(), length);
	resource[length] = 0;
	lua_rawset(state, -3);
	// Lua 5.0 can alter a table before a failed rehash. Copy into an
	// unpublished map, then replace the existing registry value atomically.
	lua_newtable(state); // map, handle, detached
	const int map = lua_gettop(state) - 2;
	lua_pushnil(state);
	while (lua_next(state, map)) {
		lua_pushvalue(state, -2);
		lua_pushvalue(state, -2);
		lua_rawset(state, map + 2);
		lua_pop(state, 1);
	}
	lua_pushlstring(state, folded, length);
	lua_pushvalue(state, map + 1);
	lua_rawset(state, map + 2);
	lua_pushlightuserdata(state, &meshHandleMapKey);
	lua_pushvalue(state, map + 2);
	lua_rawset(state, LUA_REGISTRYINDEX);
	lua_pushvalue(state, map + 1);
}

struct ChoreLoadResult {
	ChoreDefinition chore;
	Diagnostic error;
};

// Protected by loadResource while the native reader result is on its C++ stack.
static int pushChoreRecord(lua_State *state) {
	const auto &result = *static_cast<const ChoreLoadResult *>(lua_touserdata(state, 1));
	if (!result.error.code.empty())
		return luaL_error(state, "Load: %s: %s", result.error.code.c_str(), result.error.detail.c_str());
	lua_newtable(state);
	lua_pushlstring(state, result.chore.filename.c_str(), result.chore.filename.size());
	lua_rawseti(state, -2, 1);
	lua_pushlstring(state, reinterpret_cast<const char *>(result.chore.bytes.data()), result.chore.bytes.size());
	lua_rawseti(state, -2, 2);
	return 1;
}

ScriptScheduler::PropertyFile *ScriptScheduler::loadPropertyFile(const Common::String &name, Diagnostic &error) {
	for (auto &file : _propertyFiles) {
		if (file.name.equalsIgnoreCase(name))
			return &file;
	}
	if (_propertyFiles.size() >= 1024) {
		error.code = "property_budget";
		error.resource = name;
		error.detail = "Loaded property file limit reached";
		return nullptr;
	}
	PropertySet props;
	if (!PropertySetReader::load(*_resources, name, props, error))
		return nullptr;
	_propertyFiles.emplace_back();
	_propertyFiles.back().name = name;
	_propertyFiles.back().values = Common::move(props);
	return &_propertyFiles.back();
}

ScriptScheduler::PropertyFile *ScriptScheduler::propertyFileHandle(State *state, int index) {
	if (lua_istable(state, index)) {
		for (auto &file : _propertyFiles)
			if (file.handle == lua_topointer(state, index))
				return &file;
	}
	return nullptr;
}

PropertyValue *ScriptScheduler::fileProperty(const PropertyValue *value) {
	for (auto &file : _propertyFiles)
		if (file.handle)
			for (auto &entry : file.values.entries)
				if (&entry._value == value)
					return &entry._value;
	return nullptr;
}

bool ScriptScheduler::fromPropertyFile(const PropertyValue *value) {
	for (const auto &element : _containerResources)
		if (&element.value == value)
			return fileProperty(element.source) != nullptr;
	return fileProperty(value) != nullptr;
}

void ScriptScheduler::setPropertyFileMetatable(State *state) {
	lua_newtable(state);
	lua_pushliteral(state, "__index");
	lua_pushvalue(state, lua_upvalueindex(1));
	lua_pushcclosure(state, filePropertyIndex, 1);
	lua_rawset(state, -3);
	lua_pushliteral(state, "__metatable");
	lua_pushboolean(state, false);
	lua_rawset(state, -3);
	lua_setmetatable(state, -2);
}

void ScriptScheduler::pushPropertyFile(State *state, PropertyFile *file) {
	if (file->handle) {
		lua_pushlightuserdata(state, file);
		lua_rawget(state, LUA_REGISTRYINDEX);
		return;
	}
	pushScriptObject(state);
	setPropertyFileMetatable(state);
	lua_pushlightuserdata(state, file);
	lua_pushvalue(state, -2);
	lua_rawset(state, LUA_REGISTRYINDEX);
	file->handle = lua_topointer(state, -1);
}

int ScriptScheduler::filePropertyIndex(State *state) {
	auto &scheduler = owner(state);
	if (lua_type(state, 2) != LUA_TSTRING || lua_strlen(state, 2) > 255)
		return luaL_error(state, "Invalid property key");
	auto *file = scheduler.propertyFileHandle(state, 1);
	if (!file) {
		// Nested Handle<PropertySet> values are lazy. Reading a key loads
		// the same immutable property file as an explicit Load call.
		const auto *source = propertyHandle(state, 1);
		if (!source || source->type != PropertyValue::kPropertySetHandle ||
		    (!scheduler.propertyOwner(source) && !scheduler.fileProperty(source)))
			return luaL_error(state, "Invalid property resource");
		{
			Diagnostic error;
			file = scheduler.loadPropertyFile(source->string, error);
		}
		if (!file)
			return luaL_error(state, "Could not load nested property file");
		if (!file->handle) {
			pushPropertyFile(state, file);
			lua_pop(state, 1);
		}
	}
	const auto match = file->values.entries.find(Preferences::hash(lua_tostring(state, 2), lua_strlen(state, 2)));
	return pushPropertyValue(state, match == file->values.entries.end() ? nullptr : &match->_value);
}

int ScriptScheduler::propertyHasGlobal(State *state) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 1))
		return luaL_error(state, "PropertyHasGlobal expects agent properties and a property file");
	auto &scheduler = owner(state);
	auto *agent = scheduler.rootedAgentObject(state, true);
	const auto *resource = agent ? nullptr : scheduler.propertyFileHandle(state, 1);
	if (!agent && !resource)
		return luaL_error(state, "Invalid PropertyHasGlobal owner");

	char filename[256] = {};
	const char *source = nullptr;
	if (lua_type(state, 2) == LUA_TSTRING && lua_strlen(state, 2) <= 255) {
		Common::String name(lua_tostring(state, 2), lua_strlen(state, 2));
		if (!name.empty() && !name.contains('.'))
			name += ".prop";
		if (name.size() < sizeof(filename) && Internal::isAsciiResourceName(name) && name.hasSuffixIgnoreCase(".prop")) {
			Common::strcpy_s(filename, name.c_str());
			source = filename;
		}
	} else if (lua_istable(state, 2)) {
		for (const auto &file : scheduler._propertyFiles)
			if (file.handle == lua_topointer(state, 2))
				source = file.name.c_str();
	}
	if (!source)
		return luaL_error(state, "Expected a property filename or loaded handle");
	if (agent && !scheduler.loadProperties(*agent))
		return luaL_error(state, "Cannot resolve agent property graph");
	const auto &properties = agent ? agent->properties : resource->values;
	for (const auto &name : properties.sources) {
		if (name.equalsIgnoreCase(source)) {
			lua_pushboolean(state, true);
			return 1;
		}
	}
	lua_pushboolean(state, false);
	return 1;
}

int ScriptScheduler::garbageCollect(State *state) {
	if (lua_gettop(state))
		return luaL_error(state, "GarbageCollect expects no arguments");
	lua_setgcthreshold(state, 0);
	return 0;
}

// The episode requests one upcoming chore during a scene change. A single
// slot bounds retained memory even if this hint is issued repeatedly.
int ScriptScheduler::preLoad(State *state) {
	if (lua_gettop(state) != 1 || !validCallbackString(state, 1))
		return luaL_error(state, "PreLoad expects a chore filename");
	auto &scheduler = owner(state);
	char message[192] = {};
	{
		Diagnostic error;
		ChoreDefinition chore;
		Common::String name;
		if (normalizeChoreName(Common::String(lua_tostring(state, 1), lua_strlen(state, 1)), name, error) &&
				ChoreReader::load(*scheduler._resources, name, chore, error))
			scheduler._preloadedChore = Common::move(chore);
		else
			Common::sprintf_s(message, "%s: %s", error.code.c_str(), error.detail.c_str());
	}
	return *message ? luaL_error(state, "PreLoad: %s", message) : 0;
}

bool ScriptScheduler::readChore(const Common::String &name, ChoreDefinition &chore, Diagnostic &error) {
	Common::String normalized;
	if (!normalizeChoreName(name, normalized, error))
		return false;
	if (!_preloadedChore.bytes.empty() && _preloadedChore.filename.equalsIgnoreCase(normalized)) {
		chore = Common::move(_preloadedChore);
		_preloadedChore = ChoreDefinition();
		error.clear();
		return true;
	}
	return ChoreReader::load(*_resources, normalized, chore, error);
}

int ScriptScheduler::loadResource(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING || lua_strlen(state, 1) > 255)
		return luaL_error(state, "Load expects one flat resource filename of at most 255 bytes");

	bool isProperty = false, isDialog = false;
	PropertyFile *file = nullptr;
	DialogFile *dialog = nullptr;
	char message[192] = {};
	{
		const Common::String name(lua_tostring(state, 1), lua_strlen(state, 1));
		isDialog = Internal::isAsciiResourceName(name) && name.hasSuffixIgnoreCase(".dlg");
		if (isDialog) {
			Diagnostic error;
			dialog = scheduler.dialogFile(name, error);
			if (!dialog)
				Common::strlcpy(message, error.detail.c_str(), sizeof(message));
		}
		isProperty = Internal::isAsciiResourceName(name) && name.hasSuffixIgnoreCase(".prop");
		if (isProperty) {
			Diagnostic error;
			file = scheduler.loadPropertyFile(name, error);
			if (!file)
				Common::strlcpy(message, error.detail.c_str(), sizeof(message));
		}
	}
	if (isDialog) {
		if (!dialog)
			return luaL_error(state, "Load: %s", message);
		scheduler.pushPropertyHandle(state, dialog->handle);
		return 1;
	}
	if (isProperty) {
		if (!file)
			return luaL_error(state, "Load: %s", message);
		pushPropertyFile(state, file);
		return 1;
	}

	pushScriptObject(state);
	lua_pushcfunction(state, pushChoreRecord);
	int status;
	{
		ChoreLoadResult result;
		scheduler.readChore(Common::String(lua_tostring(state, 1), lua_strlen(state, 1)),
			result.chore, result.error);
		lua_pushlightuserdata(state, &result);
		status = lua_pcall(state, 1, 1, 0);
	}
	if (status)
		return lua_error(state);
	associateScriptObject(state, &choreHandleMapKey, scheduler._choreHandleSpareSlots);
	return 1;
}

int ScriptScheduler::agentPropertyIndex(State *state) {
	uint64 key;
	auto *value = agentProperty(state, key);
	return pushPropertyValue(state, value);
}

int ScriptScheduler::pushPropertyValue(State *state, PropertyValue *value) {
	if (!value) {
		lua_pushnil(state);
		return 1;
	}
	switch (value->type) {
	case PropertyValue::kBool: lua_pushboolean(state, value->integer); break;
	case PropertyValue::kInt: lua_pushnumber(state, value->integer); break;
	case PropertyValue::kFloat: lua_pushnumber(state, value->components[0]); break;
	case PropertyValue::kRange:
		lua_newtable(state);
		lua_pushliteral(state, "min");
		lua_pushnumber(state, value->components[0]);
		lua_rawset(state, -3);
		lua_pushliteral(state, "max");
		lua_pushnumber(state, value->components[1]);
		lua_rawset(state, -3);
		break;
	case PropertyValue::kVector3:
		return pushPosition(state, value->components[0], value->components[1], value->components[2]);
	case PropertyValue::kColor: {
		static const char *const channels[] = {"r", "g", "b", "a"};
		lua_newtable(state);
		for (uint i = 0; i < ARRAYSIZE(channels); ++i) {
			lua_pushstring(state, channels[i]);
			lua_pushnumber(state, value->components[i]);
			lua_rawset(state, -3);
		}
		break;
	}
	case PropertyValue::kString: lua_pushlstring(state, value->string.c_str(), value->string.size()); break;
	case PropertyValue::kChoreArray:
	case PropertyValue::kSoundArray:
	case PropertyValue::kStringArray:
	case PropertyValue::kTextureHandle:
	case PropertyValue::kSoundHandle:
	case PropertyValue::kChoreHandle:
	case PropertyValue::kInputMapperHandle:
	case PropertyValue::kWalkBoxesHandle:
	case PropertyValue::kAnimOrChore:
	case PropertyValue::kDialogResourceHandle:
	case PropertyValue::kPropertySetHandle:
		owner(state).pushPropertyHandle(state, *value);
		break;
	case PropertyValue::kD3DMeshHandle:
		pushMeshHandle(state, *value);
		break;

	default: return luaL_error(state, "Unsupported agent property conversion");
	}
	return 1;
}

int ScriptScheduler::agentPropertyWrite(State *state) {
	uint64 key;
	auto *value = agentProperty(state, key);
	if (lua_isnil(state, 3) && value && value->type == PropertyValue::kColor) {
		auto *receiver = static_cast<AgentObject *>(lua_touserdata(state, lua_upvalueindex(2)));
		if (lua_topointer(state, 1) == receiver->sceneProxy)
			return luaL_error(state, "Cannot remove a scene color property through assignment");
		owner(state).removeAgentOverride(*receiver, key);
		return notifyProperty(state, receiver, key);
	}
	if (value && value->type == PropertyValue::kBool) {
		if (lua_type(state, 3) != LUA_TBOOLEAN)
			return luaL_error(state, "Invalid boolean agent property");
		if (key == kGameSelectable) {
			auto *object = static_cast<AgentObject *>(lua_touserdata(state, lua_upvalueindex(2)));
			if (lua_topointer(state, 1) != object->sceneProxy)
				object->selectable = lua_toboolean(state, 3) ? 1 : 0;
		}
		if (value->integer == lua_toboolean(state, 3))
			return 0;
		value->integer = lua_toboolean(state, 3);
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kFloat) {
		const double n = lua_tonumber(state, 3);
		uint64 bits;
		memcpy(&bits, &n, sizeof(bits));
		if (lua_type(state, 3) != LUA_TNUMBER || (bits & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL || !(n >= -FLT_MAX && n <= FLT_MAX))
			return luaL_error(state, "Invalid float agent property");
		if (key == Preferences::hash("Scene Time Scale", 16)) {
			if (n < 0 || n > 1000)
				return luaL_error(state, "Invalid scene time scale");
			const auto *object = static_cast<AgentObject *>(lua_touserdata(state, lua_upvalueindex(2)));
			owner(state)._scenes[object->scene].timeScale = n;
		}
		if (value->components[0] == static_cast<float>(n))
			return 0;
		// Direct control writes the accepted distance after clipping to
		// the walk mesh. Counters can reset independently of the gait.
		if (key == 0x4e2881cc3cc01662ULL && n > value->components[0]) { // Distance Traveled
			auto *object = static_cast<AgentObject *>(lua_touserdata(state, lua_upvalueindex(2)));
			if (object->properties.entries.contains(0x5204a0ae17d2876dULL)) // Walk Animation - Forward
				object->distance += n - value->components[0];
		}
		value->components[0] = static_cast<float>(n);
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kDialogResourceHandle) {
		const auto *source = lua_istable(state, 3) ? propertyHandle(state, 3) : nullptr;
		if (!owner(state).validDialogHandle(source))
			return luaL_error(state, "Expected a live dialog handle");
		if (value->string == source->string)
			return 0;
		value->string = source->string;
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kTextureHandle) {
		const auto *source = lua_istable(state, 3) ? propertyHandle(state, 3) : nullptr;
		if (!source || !owner(state).propertyOwner(source) || source->type != PropertyValue::kTextureHandle)
			return luaL_error(state, "Expected a live texture handle");
		if (value->string == source->string)
			return 0;
		value->string = source->string;
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kAnimOrChore) {
		if (lua_istable(state, 3) && !propertyHandle(state, 3)) {
			bool loaded, changed = false;
			{
				ChoreDefinition chore;
				loaded = loadedChore(state, chore, 3);
				if (loaded && (!value->string.empty() || value->secondary != chore.filename)) {
					value->string.clear();
					value->secondary = chore.filename;
					changed = true;
				}
			}
			if (!loaded)
				return luaL_error(state, "Expected a loaded chore");
			return changed ? notifyAgentProperty(state, key) : 0;
		}
		if (lua_type(state, 3) == LUA_TSTRING && lua_strlen(state, 3) == 0) {
			if (value->string.empty() && value->secondary.empty())
				return 0;
			value->string.clear();
			value->secondary.clear();
			return notifyAgentProperty(state, key);
		}
		if (lua_type(state, 3) == LUA_TSTRING && (key == 0x1a23907d9f49150bULL ||
		    key == Preferences::hash("Walk Animation - Eyes", 21))) {
			bool valid = false;
			if (lua_strlen(state, 3) <= 255) {
				const Common::String file(lua_tostring(state, 3), lua_strlen(state, 3));
				const bool chore = file.hasSuffixIgnoreCase(".chore");
				if ((chore || file.hasSuffixIgnoreCase(".anm")) &&
				    Internal::isAsciiResourceName(file.substr(0, file.size() - (chore ? 6 : 4)))) {
					if (chore ? (value->string.empty() && value->secondary == file) :
					            (value->secondary.empty() && value->string == file))
						return 0;
					value->string = chore ? Common::String() : file;
					value->secondary = chore ? file : Common::String();
					valid = true;
				}
			}
			if (!valid)
				return luaL_error(state, "Expected an animation or chore filename");
			return notifyAgentProperty(state, key);
		}
		const auto *source = lua_istable(state, 3) ? propertyHandle(state, 3) : nullptr;
		if (!source || !owner(state).propertyOwner(source) || source->type != PropertyValue::kAnimOrChore)
			return luaL_error(state, "Expected a live animation or chore handle");
		if (value->string == source->string && value->secondary == source->secondary)
			return 0;
		value->string = source->string;
		value->secondary = source->secondary;
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kSoundHandle) {
		const PropertyValue *sound = lua_istable(state, 3) ? propertyHandle(state, 3) : nullptr;
		if ((!sound || sound->type != PropertyValue::kSoundHandle) &&
				(lua_type(state, 3) != LUA_TSTRING || !lua_strlen(state, 3) || lua_strlen(state, 3) > 250 ||
				 !Internal::isAsciiResourceName(Common::String(lua_tostring(state, 3), lua_strlen(state, 3)))))
			return luaL_error(state, "Invalid sound agent property");
		{
			Common::String name = sound ? sound->string : lua_tostring(state, 3);
			if (!name.contains('.'))
				name += ".wav";
			if (name == value->string)
				return 0;
			value->string = name;
		}
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kString) {
		// Scripts also start string lists by assigning a single numeric
		// entry. Use the same formatting as subsequent Lua concatenation.
		if (lua_type(state, 3) == LUA_TNUMBER)
			lua_tostring(state, 3);
		const size_t maxLength = key == Preferences::hash("Text String", 11) ? 64 * 1024 : 4096;
		if (lua_type(state, 3) != LUA_TSTRING || lua_strlen(state, 3) > maxLength)
			return luaL_error(state, "Invalid string agent property");
		if (value->string == Common::String(lua_tostring(state, 3), lua_strlen(state, 3)))
			return 0;
		value->string = Common::String(lua_tostring(state, 3), lua_strlen(state, 3));
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kVector3) {
		if (!lua_istable(state, 3))
			return luaL_error(state, "Invalid vector agent property");
		const SceneInlineVector vector = readPosition(state, "vector", 3);
		const float components[] = {vector.x, vector.y, vector.z};
		if (!memcmp(value->components, components, sizeof(components)))
			return 0;
		memcpy(value->components, components, sizeof(components));
		return notifyAgentProperty(state, key);
	}
	if (value && value->type == PropertyValue::kColor) {
		static const char *const channels[] = {"r", "g", "b", "a"};
		if (lua_type(state, 3) != LUA_TTABLE || lua_getmetatable(state, 3))
			return luaL_error(state, "Invalid color agent property");
		float components[4];
		for (uint i = 0; i < ARRAYSIZE(channels); ++i) {
			lua_pushstring(state, channels[i]);
			lua_rawget(state, 3);
			if (lua_type(state, -1) != LUA_TNUMBER)
				return luaL_error(state, "Invalid color agent property");
			const double n = lua_tonumber(state, -1);
			if (!(n >= -FLT_MAX && n <= FLT_MAX))
				return luaL_error(state, "Invalid color agent property");
			components[i] = static_cast<float>(n);
			lua_pop(state, 1);
		}
		uint count = 0;
		lua_pushnil(state);
		while (lua_next(state, 3)) {
			++count;
			lua_pop(state, 1);
			if (count > 4)
				return luaL_error(state, "Invalid color agent property");
		}
		if (count != 4)
			return luaL_error(state, "Invalid color agent property");
		if (!memcmp(value->components, components, sizeof(components)))
			return 0;
		memcpy(value->components, components, sizeof(components));
		return notifyAgentProperty(state, key);
	}
	if (!value || value->type != PropertyValue::kInt || lua_type(state, 3) != LUA_TNUMBER)
		return luaL_error(state, "Unsupported agent property assignment");
	const double n = lua_tonumber(state, 3);
	uint64 bits;
	memcpy(&bits, &n, sizeof(bits));
	if ((bits & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL || !(n >= -2147483648.0 && n < 2147483648.0) || double(int32(n)) != n)
		return luaL_error(state, "Invalid integer agent property");
	if (value->integer == int32(n))
		return 0;
	value->integer = int32(n);
	return notifyAgentProperty(state, key);
}

int ScriptScheduler::beginImport(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_tonumber(state, 1) != 1 || lua_type(state, 2) != LUA_TSTRING || lua_strlen(state, 2) > 4096)
		return luaL_error(state, "Expected one flat script filename");
	const uint before = scheduler.importedCount();
	int count = scheduler.prepareImport(state, Common::String(lua_tostring(state, 2), lua_strlen(state, 2)));
	if (count < 0)
		return luaL_error(state, "Script import failed");
	// A protected require runs its chunk inside prepareImport.
	if (!count && scheduler.importedCount() != before)
		return scheduler.notifyLoaded(state);
	return count;
}

void ScriptScheduler::completeImport() {
	const Common::String &key = _active->imports.back();
	_loaded[key] = true;
	_loading.erase(key);
	_active->imports.pop_back();
}

int ScriptScheduler::finishImport(State *state) {
	auto &scheduler = owner(state);
	scheduler.completeImport();
	return scheduler.notifyLoaded(state);
}

bool ScriptScheduler::loadImport(State *state, const Common::String &name) {
	ByteBuffer bytes;
	Common::String archive;
	Diagnostic error;
	if (!_resources->readScript(name, bytes, archive, error)) {
		fail(_active->resource, error.code.c_str(), error.resource.c_str());
		return false;
	}
	if (!Internal::loadTomiChunk(state, bytes, name, error)) {
		_failure = {ScriptStatus::InvalidChunk, error};
		G(state)->remaining = 0;
		return false;
	}
	return true;
}

int ScriptScheduler::prepareImport(State *state, const Common::String &name) {
	Common::String key(name);
	key.toLowercase();
	if (!key.hasSuffix(".lua") || !Internal::isFlatResourceName(key.substr(0, key.size() - 4))) {
		fail(_active->resource, "invalid_name", "Expected one flat .lua filename");
		return -1;
	}
	if (_loaded.contains(key))
		return 0;
	if (_loading.contains(key)) {
		fail(_active->resource, _loading[key] == _active->id ? "scheduler.importCycle" : "scheduler.importBusy", name.c_str());
		return -1;
	}
	if (_active->imports.size() >= 32 || _importAttempts >= 4096) {
		fail(_active->resource, "scheduler.importLimit", name.c_str());
		return -1;
	}
	++_importAttempts;
	if (!loadImport(state, name))
		return -1;
	_loading[key] = _active->id;
	_active->imports.push_back(key);
	if (!state->nCcalls)
		return 1;

	// A guest protected call already prohibits suspension. Capture failures here
	// before its handler can discard the import error and continue the caller.
	int status = lua_pcall(state, 0, 0, 0);
	if (status && _failure.status == ScriptStatus::Complete) {
		_failure = ScriptVM::executionResult(state, status, name);
		G(state)->remaining = 0;
	}
	if (_failure.status != ScriptStatus::Complete)
		return -1;
	completeImport();
	return 0;
}

ScriptScheduler &ScriptScheduler::owner(State *state) {
	auto *scheduler = static_cast<ScriptScheduler *>(lua_touserdata(state, lua_upvalueindex(1)));
	if (!scheduler->_active || scheduler->_active->thread != state)
		luaL_error(state, "scheduler function outside a managed task");
	return *scheduler;
}

void ScriptScheduler::fail(const Common::String &resource, const char *code, const char *detail) {
	if (_failure.status == ScriptStatus::Complete) {
		_failure.status = ScriptStatus::RuntimeError;
		_failure.error.code = code;
		_failure.error.detail = detail;
		_failure.error.resource = resource;
		if (_active) {
			const GuestLocation &where = _active->thread->instruction;
			if (where.resource)
				_failure.error.resource = Common::String(getstr(where.resource), where.resource->tsv.len);
			_failure.error.prototype = where.prototype;
			_failure.error.pc = where.pc;
			G(_active->thread)->remaining = 0; // Unwind even if the caller catches the native error.
		}
	}
}

void ScriptScheduler::root(State *state, void *context) {
	Task *task = static_cast<Task *>(context);
	lua_pushlightuserdata(state, task);
	State *thread = lua_newthread(state);
	// Lua 5.0 does not propagate debug hooks to new coroutines.
	if (lua_gethook(state))
		lua_sethook(thread, lua_gethook(state), lua_gethookmask(state), lua_gethookcount(state));
	lua_rawset(state, LUA_REGISTRYINDEX);
	task->thread = thread;
}

static void createHandle(lua_State *state, void *context) {
	pushHandleMap(state);
	lua_newtable(state);
	lua_pushvalue(state, -1);
	lua_pushlightuserdata(state, context);
	lua_rawset(state, -4);
	lua_remove(state, -2);
}

ScriptScheduler::Task *ScriptScheduler::create(State *state, const Common::String &resource, bool handleNeeded) {
	if (_tasks.size() == kMaxTasks || _lastId == 0xffffffff) {
		fail(resource, "scheduler.taskLimit", "Task ID or task count limit reached");
		return nullptr;
	}
	_tasks.emplace_back();
	Task &task = _tasks.back();
	task.id = ++_lastId;
	task.resource = resource;
	auto top = savestack(state, state->top);
	if (luaD_pcall(state, root, &task, top, 0)) {
		fail(resource, "scheduler.allocate", "Could not create task coroutine");
		lua_pop(state, 1);
		return nullptr;
	}
	if (handleNeeded && luaD_pcall(state, createHandle, &task, top, 0)) {
		fail(resource, "scheduler.allocate", "Could not create task handle");
		lua_pop(state, 1);
		return nullptr;
	}
	return &task;
}

void ScriptScheduler::stop(Task &task) {
	if (_menu.task == &task)
		_menu.task = nullptr;
	if (_submenu.task == &task)
		_submenu.task = nullptr;
	for (const auto &key : task.imports)
		_loading.erase(key);
	task.imports.clear();
	if (task.thread) {
		// Replacing an existing registry entry uses no allocation.
		lua_pushlightuserdata(_vm._state, &task);
		lua_pushnil(_vm._state);
		lua_rawset(_vm._state, LUA_REGISTRYINDEX);
		task.thread = nullptr;
	}
}

void ScriptScheduler::rollbackGameLogicSelection() {
	_selectedGameLogicAgent = nullptr;
	for (Task &task : _tasks)
		task.selectedGameLogicAgent = false;
}

ScriptStatus ScriptScheduler::run(Task &task, int nargs) {
	Task *parent = _active;
	task.parent = parent;
	_active = &task;
	task.active = true;
	int status = lua_resume(task.thread, nargs);
	task.active = false;
	task.parent = nullptr;
	_active = parent;
	ScriptResult result = ScriptVM::executionResult(task.thread, status, task.resource);
	if (task.cancelPending && result.status == ScriptStatus::Yielded) {
		if (task.selectedGameLogicAgent)
			rollbackGameLogicSelection();
		stop(task);
		return ScriptStatus::Complete;
	}
	if (result.status == ScriptStatus::Complete)
		task.selectedGameLogicAgent = false;
	if (result.status != ScriptStatus::Complete && result.status != ScriptStatus::Yielded && task.selectedGameLogicAgent)
		rollbackGameLogicSelection();
	if (result.status != ScriptStatus::Yielded) {
		if (result.status != ScriptStatus::Complete && _failure.status == ScriptStatus::Complete) {
			_failure = result;
			if (parent)
				G(parent->thread)->remaining = 0;
		}
		stop(task);
	}
	return result.status;
}

int ScriptScheduler::doString(State *state) {
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TSTRING ||
	    !lua_strlen(state, 1) || lua_strlen(state, 1) > 4096 ||
	    lua_tostring(state, 1)[0] == '\033' || memchr(lua_tostring(state, 1), 0, lua_strlen(state, 1)))
		return luaL_error(state, "DoString expects one text command");

	// A command can wait on a chore after the sending button handler returns.
	// Execute it as an ordinary child in the same bounded Lua environment.
	int status;
	{
		const Common::String source(lua_tostring(state, 1), lua_strlen(state, 1));
		status = ScriptVM::loadAuthored(state, source, "=command", "command");
	}
	if (status)
		return lua_error(state);
	lua_remove(state, 1);
	threadStart(state);
	return 0;
}

int ScriptScheduler::threadStart(State *state) {
	ScriptScheduler &scheduler = owner(state);
	luaL_checktype(state, 1, LUA_TFUNCTION);
	int count = lua_gettop(state);
	if (lua_iscfunction(state, 1)) {
		lua_pushlightuserdata(state, &nativeEntryKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		lua_insert(state, 1);
		++count;
	}
	unsigned previous = G(state)->parentCcalls;
	unsigned depth = previous + state->nCcalls + 1;
	if (depth >= LUA_MAXCCALLS) {
		scheduler.fail(scheduler._active->resource, "scheduler.depth", "Coroutine native call depth exceeded");
		return luaL_error(state, "scheduler.depth");
	}
	Task *child = scheduler.create(state, scheduler._active->resource, true);
	if (!child)
		return luaL_error(state, "scheduler task creation failed");
	const TString *origin = clvalue(state->base)->l.p->loaderResource;
	if (origin)
		child->resource = Common::String(getstr(origin), origin->tsv.len);
	lua_insert(state, 1); // Keep the handle below the function and all positional arguments.
	if (luaD_reserveResumeSpace(child->thread, count)) {
		scheduler.fail(child->resource, "scheduler.arguments", "Could not reserve child argument stack");
		return luaL_error(state, "scheduler.arguments");
	}
	lua_xmove(state, child->thread, count);
	G(state)->parentCcalls = depth;
	scheduler.run(*child, count - 1);
	G(state)->parentCcalls = previous;
	if (scheduler._failure.status != ScriptStatus::Complete)
		return luaL_error(state, "Child task failed");
	return 1;
}

ScriptScheduler::Task *ScriptScheduler::handle(State *state) {
	luaL_checktype(state, 1, LUA_TTABLE);
	if (lua_gettop(state) != 1)
		luaL_error(state, "Expected one task handle");
	pushHandleMap(state);
	lua_pushvalue(state, 1);
	lua_rawget(state, -2);
	if (lua_type(state, -1) != LUA_TLIGHTUSERDATA)
		luaL_error(state, "Invalid task handle");
	return static_cast<Task *>(lua_touserdata(state, -1));
}

int ScriptScheduler::threadIsRunning(State *state) {
	owner(state);
	const Task *task = handle(state);
	lua_pushboolean(state, task->thread && !task->cancelPending);
	return 1;
}

int ScriptScheduler::threadKill(State *state) {
	ScriptScheduler &scheduler = owner(state);
	// The interface can cancel its fade before the first one is started.
	if (lua_gettop(state) == 1 && lua_isnil(state, 1))
		return 0;
	Task *target = handle(state);
	if (target->active) {
		// A thread can stop itself (or its caller) and finish its cleanup.
		// Keep the live Lua stack rooted until lua_resume returns.
		target->cancelPending = true;
		return 0;
	}
	if (target->selectedGameLogicAgent)
		scheduler.rollbackGameLogicSelection();
	scheduler.stop(*target);
	return 0;
}

int ScriptScheduler::yield(State *state) {
	owner(state);
	if (lua_gettop(state))
		return luaL_error(state, "Yield expects no arguments");
	return lua_yield(state, 0);
}

int ScriptScheduler::sleep(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state) != 1 || lua_type(state, 1) != LUA_TNUMBER)
		return luaL_error(state, "Sleep expects one number");
	float seconds = lua_tonumber(state, 1);
	float deadline = scheduler._time + seconds;
	if (!(seconds >= 0 && deadline <= FLT_MAX))
		return luaL_error(state, "Invalid sleep duration");
	int status = lua_yield(state, 0);
	scheduler._active->deadline = deadline;
	return status;
}

int ScriptScheduler::totalTime(State *state) {
	ScriptScheduler &scheduler = owner(state);
	if (lua_gettop(state))
		return luaL_error(state, "GetTotalTime expects no arguments");
	lua_pushnumber(state, scheduler._time);
	return 1;
}

ScriptResult ScriptScheduler::finish(ScriptStatus status) {
	ScriptResult result{status, {}};
	if (_failure.status != ScriptStatus::Complete) {
		for (const Task &task : _tasks) {
			if (task.selectedGameLogicAgent) {
				rollbackGameLogicSelection();
				break;
			}
		}
		for (Task &task : _tasks)
			stop(task);
		result = _failure;
		_failure = {ScriptStatus::Complete, {}};
	}
	// Only unhandled host callbacks are disposable. A ThreadStart handle
	// remains queryable after its coroutine has stopped.
	for (auto it = _tasks.begin(); it != _tasks.end();) {
		if (it->transient && !it->thread)
			it = _tasks.erase(it);
		else
			++it;
	}
	return result;
}

ScriptResult ScriptScheduler::start(const Common::String *source, const ByteBuffer *bytes,
		const Common::String &resource, uint32 budget, uint32 &taskId) {
	taskId = 0;
	if (!_vm._state) {
		fail(resource, "scheduler.state", "Scheduler requires initialization");
		return finish(ScriptStatus::RuntimeError);
	}
	Task *task = create(_vm._state, resource, false);
	if (!task)
		return finish(ScriptStatus::RuntimeError);
	taskId = task->id;
	if (source) {
		int status = ScriptVM::loadAuthored(task->thread, *source, resource.c_str(), resource);
		if (status) {
			fail(resource, "vm.load", lua_tostring(task->thread, -1));
			if (status != LUA_ERRMEM)
				_failure.status = ScriptStatus::InvalidChunk;
		}
	} else if (!Internal::loadTomiChunk(task->thread, *bytes, resource, _failure.error)) {
		_failure.status = ScriptStatus::InvalidChunk;
	}
	if (_failure.status != ScriptStatus::Complete)
		return finish(_failure.status);
	_vm.beginExecution(budget);
	ScriptStatus result = run(*task, 0);
	_vm.endExecution();
	return finish(result);
}

ScriptResult ScriptScheduler::startAuthored(const Common::String &source, const Common::String &resource,
		uint32 budget, uint32 &taskId) {
	return start(&source, nullptr, resource, budget, taskId);
}

ScriptResult ScriptScheduler::startChunk(const ByteBuffer &bytes, const Common::String &resource,
		uint32 budget, uint32 &taskId) {
	return start(nullptr, &bytes, resource, budget, taskId);
}

static void lookupGlobalFunction(lua_State *state, void *context) {
	const Common::String *name = *static_cast<const Common::String **>(context);
	lua_pushlstring(state, name->c_str(), name->size());
	lua_rawget(state, LUA_GLOBALSINDEX);
}

ScriptResult ScriptScheduler::startGlobal(const Common::String &name, uint32 budget, uint32 &taskId) {
	return startCallback(name, nullptr, budget, taskId);
}

ScriptResult ScriptScheduler::startCallback(const Common::String &name, const InputEvent *event, uint32 budget, uint32 &taskId,
                                            const WorldEvent *world) {
	taskId = 0;
	if (!_vm._state) {
		fail(name, "scheduler.state", "Scheduler requires initialization");
		return finish(ScriptStatus::RuntimeError);
	}
	if (name.empty() || name.size() > 4096 || memchr(name.c_str(), 0, name.size())) {
		fail(name, "scheduler.global", "Invalid global function name");
		return finish(ScriptStatus::RuntimeError);
	}
	State *state = _vm._state;
	const int top = lua_gettop(state);
	const Common::String *lookupName = &name;
	if (luaD_pcall(state, lookupGlobalFunction, &lookupName, savestack(state, state->top), 0)) {
		fail(name, "scheduler.global", "Could not resolve global function");
		lua_settop(state, top);
		return finish(ScriptStatus::RuntimeError);
	}
	if (lua_type(state, -1) != LUA_TFUNCTION) {
		lua_settop(state, top);
		fail(name, "scheduler.global", "Global is missing or is not a function");
		return finish(ScriptStatus::RuntimeError);
	}
	int count = 1;
	if (lua_iscfunction(state, -1)) {
		lua_pushlightuserdata(state, &nativeEntryKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		lua_insert(state, -2);
		++count;
	}
	Task *task = create(state, name, false);
	if (!task) {
		lua_settop(state, top);
		return finish(ScriptStatus::RuntimeError);
	}
	if (!lua_iscfunction(state, -1)) {
		const TString *origin = clvalue(state->top - 1)->l.p->loaderResource;
		if (origin)
			task->resource = Common::String(getstr(origin), origin->tsv.len);
	}
	taskId = task->id;
	task->transient = event || world;
	if (event) {
		lua_pushlightuserdata(state, &eventFactoryKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		lua_pushlightuserdata(state, const_cast<InputEvent *>(event));
		if (lua_pcall(state, 1, 1, 0)) {
			lua_settop(state, top);
			fail(name, "scheduler.input", "Could not construct input event");
			return finish(ScriptStatus::RuntimeError);
		}
		++count;
	} else if (world) {
		const int base = lua_gettop(state);
		lua_pushlightuserdata(state, &worldFactoryKey);
		lua_rawget(state, LUA_REGISTRYINDEX);
		lua_pushlightuserdata(state, const_cast<WorldEvent *>(world));
		if (lua_pcall(state, 1, LUA_MULTRET, 0)) {
			lua_settop(state, top);
			fail(name, "scheduler.world", "Could not construct scene callback arguments");
			return finish(ScriptStatus::RuntimeError);
		}
		count += lua_gettop(state) - base;
	}
	if (luaD_reserveResumeSpace(task->thread, count)) {
		lua_settop(state, top);
		fail(name, "scheduler.arguments", "Could not reserve callback stack");
		return finish(ScriptStatus::RuntimeError);
	}
	lua_xmove(state, task->thread, count);
	_vm.beginExecution(budget);
	ScriptStatus result = run(*task, count - 1);
	_vm.endExecution();
	return finish(result);
}

void ScriptScheduler::releaseWaitedChores() {
	// Repeating effects play a new chore on each iteration. Drop their
	// private handles before resuming the threads, including abandoned waits.
	for (auto it = _controllers.begin(); it != _controllers.end();) {
		if (!it->privateWait || (!it->stopped && it->time < it->length)) {
			++it;
			continue;
		}
		for (auto &task : _tasks)
			if (task.waitingController == &*it)
				task.waitingController = nullptr;
		lua_pushlightuserdata(_vm._state, &*it);
		lua_pushnil(_vm._state);
		lua_rawset(_vm._state, LUA_REGISTRYINDEX);
		_controllerRetainedBytes -= it->chore.bytes.size();
		it = _controllers.erase(it);
	}
}

ScriptResult ScriptScheduler::dispatch(float time, uint32 budget) {
	if (!_vm._state || !(time >= _time && time <= FLT_MAX)) {
		ScriptResult result{ScriptStatus::RuntimeError, {}};
		result.error.code = "scheduler.dispatch";
		result.error.detail = "Dispatch requires an initialized scheduler and finite nondecreasing game time";
		return result;
	}
	if (_renderDelay)
		--_renderDelay;
	const float delta = time - _time;
	for (auto &scene : _scenes)
		if (scene.active)
			scene.elapsed += delta * scene.timeScale;
	updatePaths(delta);
	_frameTimes[_frameIndex] = delta;
	_frameIndex = (_frameIndex + 1) % ARRAYSIZE(_frameTimes);
	if (_frameCount < ARRAYSIZE(_frameTimes))
		++_frameCount;
	for (auto &dialog : _dialogs) {
		if (dialog.started && dialog.scene < _scenes.size()) {
			const float scale = _scenes[dialog.scene].timeScale;
			const float duration = dialog.timeline.clip.duration();
			dialog.elapsed += delta * scale;
			if (dialog.waiting() && duration > 0 && dialog.elapsed >= duration) {
				dialog.elapsed = fmod(dialog.elapsed, duration);
				dialog.timeline.lastSample = -1;
			} else {
				dialog.elapsed = MIN(duration, dialog.elapsed);
			}
			if (dialog.controller)
				dialog.controller->time = dialog.elapsed;
		}
	}
	for (auto &track : _sounds) {
		track.advance(delta);
		if (track.stopped) {
			track.data.ogg.clear();
			track.data.speex.clear();
		}
	}
	for (auto &controller : _controllers) {
		if (controller.stopped || controller.dialogId)
			continue;
		const uint scene = controller.clockScene();
		const float scale = scene < _scenes.size() ? _scenes[scene].timeScale : 1.0f;
		const float step = controller.paused ? 0 : delta * scale;
		if (controller.fadeDuration > 0) {
			controller.fadeStart += delta - step;
			const float progress = CLIP((time - controller.fadeStart) / controller.fadeDuration, 0.0f, 1.0f);
			controller.contribution = controller.fadeFrom + (controller.fadeTo - controller.fadeFrom) * progress;
			if (progress >= 1)
				controller.fadeDuration = 0;
			++_animationRevision;
		}
		const float prior = controller.time;
		if (controller.looping && controller.length > 0) {
			controller.time = fmod((double)controller.time + step, controller.length);
			++_animationRevision;
		} else if (controller.time < controller.length) {
			controller.time = MIN(controller.length, controller.time + step);
			++_animationRevision;
		}
		if (controller.time != prior && controller.timeline.clip.duration() > 0)
			sampleTimeline(controller.timeline, controller.time);
	}
	releaseWaitedChores();
	_time = time;
	updateMenu();
	_vm.beginExecution(budget);
	const uint32 last = _lastId;
	for (Task &task : _tasks) {
		// A newly started child has already run to its first yield.
		if (task.id > last || _failure.status != ScriptStatus::Complete)
			break;
		if (task.thread && G(_vm._state)->pollCancelled) {
			_failure = ScriptVM::executionResult(task.thread, 0, task.resource);
			break;
		}
		if (task.thread && task.deadline <= time) {
			if (task.waitingDialog && dialogById(task.waitingDialog))
				continue;
			if (task.waitingPath && task.waitingPath->pathRevision == task.pathRevision &&
			    !task.waitingPath->path.empty())
				continue;
			task.waitingPath = nullptr;
			if (task.waitingSound && !task.waitingSound->stopped)
				continue;
			task.waitingSound = nullptr;
			const auto *controller = task.waitingController;
			if (controller && !controller->stopped && controller->time < controller->length)
				continue;
			task.waitingController = nullptr;
			task.waitingDialog = 0;
			task.waitingChore.clear();
			lua_settop(task.thread, 0);
			run(task, 0);
		}
	}
	_vm.endExecution();
	for (const Task &task : _tasks) {
		if (task.thread)
			return finish(ScriptStatus::Yielded);
	}
	return finish(ScriptStatus::Complete);
}

const ScriptScheduler::Task *ScriptScheduler::runningTask(uint32 id) const {
	for (const auto &task : _tasks)
		if (task.id == id)
			return task.thread ? &task : nullptr;
	return nullptr;
}

bool ScriptScheduler::isRunning(uint32 id) const {
	return runningTask(id) != nullptr;
}

bool ScriptScheduler::choreTime(const Common::String &name, float &elapsed) const {
	for (const Task &task : _tasks) {
		if (task.thread && !task.waitingChore.empty() && task.waitingChore == name) {
			elapsed = _time - task.choreStart;
			return true;
		}
	}
	return false;
}

bool ScriptScheduler::taskDeadline(uint32 id, float &deadline) const {
	const auto *task = runningTask(id);
	if (!task)
		return false;
	deadline = task->deadline;
	return true;
}

bool ScriptScheduler::cancel(uint32 id, Diagnostic &error) {
	error.clear();
	if (_tasks.empty() || id < _tasks.front().id || id > _lastId) {
		error.code = "scheduler.taskId";
		error.detail = "Unknown task ID";
		return false;
	}
	for (auto &task : _tasks) {
		if (task.id != id)
			continue;
		if (task.selectedGameLogicAgent)
			rollbackGameLogicSelection();
		stop(task);
		break;
	}
	return true;
}

} // End of namespace Telltale
