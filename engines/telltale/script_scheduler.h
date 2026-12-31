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

#ifndef TELLTALE_SCRIPT_SCHEDULER_H
#define TELLTALE_SCRIPT_SCHEDULER_H

#include "common/list.h"
#include "common/ptr.h"
#include "telltale/input_map.h"
#include "telltale/idle_clock.h"
#include "telltale/property_sets.h"
#include "telltale/script_vm.h"
#include "telltale/script_saves.h"
#include "telltale/preferences.h"
#include "telltale/scenes.h"
#include "telltale/scene_inline.h"
#include "telltale/animation.h"
#include "telltale/cinematic_sound.h"
#include "telltale/dialog_graph.h"
#include "telltale/menu_timeline.h"
#include "telltale/legal_fade.h"
#include "telltale/sound.h"
#include "telltale/ui_text.h"
#include "telltale/vector_track.h"
#include "telltale/walk_boxes.h"
#include "telltale/walk_cycle.h"

namespace Telltale {

struct AgentPose;
struct GameObservation;
class PoseSource;
class WorldMotion;

class ScriptScheduler {
	struct AgentObject;
	struct AgentSlot {
		AgentObject *object = nullptr;
		SceneInlineVector position;
		SceneInlineQuaternion rotation;
		int parent = -1;
		bool parsed = false;
	};

public:
	struct LoadingDisplay {
		virtual ~LoadingDisplay() {}
		virtual bool drawLoading(const ResourceStore &store, const Common::String &texture, Diagnostic &error) = 0;
	};
	void setLoadingDisplay(LoadingDisplay *display) { _loadingDisplay = display; }

	struct AudioLevels {
		float music = 1, ambient = 1, effects = 1, voice = 1;
	};
	AudioLevels audioLevels() const;
	AudioLevels mixerLevels() const;
	struct SoundTrack : SoundPlayback {
		Common::String name;
		bool ambient = false;
		bool music = false;
		bool drift = false;
		bool disableTimeSync = false;
		const void *handle = nullptr;
	};
	const Common::List<SoundTrack> &soundTracks() const { return _sounds; }
	struct ActiveCue : CinematicCue {
		uint actorScene = 0xffffffff, actor = 0xffffffff;
		uint32 playback = 0;
		float speed = 1, age = 0;
	};
	struct Motion {
		uint agent = 0, target = 0;
		float time = 0, contribution = 1;
		int32 priority = 0;
		const Cinematic *timeline = nullptr;
		const AnimationClip *animation = nullptr;
		const ByteBuffer *bytes = nullptr;
		bool terminalPoseOnly = false;
	};
	// These borrowed views remain valid only until the next script call.
	void motions(uint scene, Common::Array<Motion> &out) const;
	IdleClock idleClock(uint scene, uint agent, uint64 key) const;
	uint32 subtitleId() const { return _subtitle.id; }
	uint subtitlePage(uint totalPages) const;
	const Common::Array<ActiveCue> &activeCues() const { return _activeCues; }
	struct Trigger {
		uint agent, target;
		SceneInlineVector low, high;
		Common::String enter, exit;
		bool inside = false, multipleTargets = false;
		bool intersects(const AgentPose &frame, const AgentPose &actor, const PropertySet *props) const;
	};
	struct CameraTrack {
		enum Mode { kAim = 2, kPath = 4, kFollow = 8 } mode = kPath;
		uint agent = 0, target = 0, guide = 0;
		float time = -1, dampen = 0, distance = 0;
		SceneInlineVector offset;
		Cinematic path;

		bool aim(const AgentPose &origin, const AgentPose &actor, AgentPose &camera) const;
	};
	struct SceneRegistration {
		Common::String name;
		Common::String callback; // Empty when omitted.
		SceneDefinition definition;
		mutable Common::Array<AgentSlot> agentSlots;
		bool active = false;
		bool hidden = false;
		bool world = false, prepared = false, removed = false;
		bool animatedOverlay = false;
		float timeScale = 1, elapsed = 0;
		Common::Array<Trigger> triggers;
		Common::Array<uint> cameras, cameraStack;
		WalkBoxes walkBoxes;
		Common::SharedPtr<WorldMotion> jointSampler;
		Common::Array<CameraTrack> tracks;
		Common::Array<Common::String> cameraCallbacks;
		int notifiedCamera = -1;
		bool settled = false;
	};
	struct SceneOpenRequest {
		Common::String scene;
		Common::String callback;
	};
	const Common::Array<SceneRegistration> &scenes() const { return _scenes; }
	const Common::Array<SceneOpenRequest> &sceneOpenRequests() const { return _sceneOpenRequests; }
	const Common::Array<Common::String> &sceneRemoveRequests() const { return _sceneRemoveRequests; }
	bool updateWorld(uint32 budget, Diagnostic &error);
	const Cinematic *playingDialog(float &elapsed, uint32 &id) const;
	bool observe(GameObservation &out, Diagnostic &error);
	const Common::String &lastCompletedDialog() const { return _lastCompletedDialog; }
	bool renderingDelayed() const { return _renderDelay > 0; }
	bool realizeSceneOpen(uint requestIndex, Diagnostic &error);
	bool applySceneRemovals(Diagnostic &error);
	bool activateScene(const Common::String &name, Diagnostic &error);
	~ScriptScheduler() { reset(); }
	bool initialize(Diagnostic &error, const ResourceStore *resources = nullptr);
	bool restart(Diagnostic &error);
	const Common::String &loadingCallback() const { return _loadingCallback; }
	uint importedCount() const { return _loaded.size(); }
	const Common::String &newGameRequest() const { return _newGame; }
	const Common::String &saveRequest() const { return _saveRequest; }
	void clearSaveRequest() { _saveRequest.clear(); _scriptSaves.replace.clear(); }
	const ScriptSaves &scriptSaves() const { return _scriptSaves; }
	PlayerProfile profile() const;
	bool applyProfile(const PlayerProfile &profile, uint32 budget, Diagnostic &error);
	uint profileRevision() const { return _profileRevision; }
	void clearLoadRequest() { _scriptSaves.load.clear(); }
	void setDate(const Common::String &date) { _scriptSaves.date = date; }
	void setSaveFiles(const ScriptSaves::Names &names) { _scriptSaves.files = names; _scriptSaves.cursor = -1; }
	bool quitRequested() const { return _quitRequested; }
	const Common::Array<Common::String> &scriptRequests() const { return _scriptRequests; }
	void reset();
	ScriptResult startAuthored(const Common::String &source, const Common::String &resource, uint32 budget, uint32 &taskId);
	ScriptResult startChunk(const ByteBuffer &bytes, const Common::String &resource, uint32 budget, uint32 &taskId);
	ScriptResult startGlobal(const Common::String &name, uint32 budget, uint32 &taskId);
	ScriptResult dispatch(float gameTimeSeconds, uint32 budget);
	ScriptResult input(const InputEvent &event, uint32 budget);
	ScriptResult rollover(const Common::String &name, uint32 budget, const Common::String &under = Common::String());
	const Common::String &rolloverAgent() const { return _rolloverAgent; }
	void setMousePosition(int x, int y);
	bool takeCursorWarp(int &x, int &y);
	bool mouseButtonDown(bool right) const { return _pressed[right ? 2 : 1]; }
	const PropertySet *cursorProperties() const;
	bool cursorHidden() const { return _cursorHidden; }
	bool cursorActive() const { return _cursorName && !strcmp(_cursorName, "cursor_on"); }
	bool isRunning(uint32 taskId) const;
	bool taskDeadline(uint32 taskId, float &deadline) const;
	bool timelineSample(uint scene, uint agent, uint64 key, MenuValue &out) const;
	bool menuSample(const Common::String &target, uint64 property, MenuValue &out) const;
	bool textScale(uint scene, uint agent, SceneInlineVector &scale) const;
	uint32 animationRevision() const { return _animationRevision; }
	float overlayBrightness() const { return _overlay.duration() ? _overlay.brightness(_time - _overlayStart) : 1; }
	float menuTime() const { return _menu.elapsed; }
	bool choreTime(const Common::String &name, float &elapsed) const;
	bool cancel(uint32 taskId, Diagnostic &error);
	bool readNumber(const char *name, float &value) const { return _vm.readNumber(name, value); }
	bool readString(const char *name, Common::String &value) const { return _vm.readString(name, value); }
	Common::String selectedGameLogicAgent() const;
	Common::String textureOverride(const Common::String &agent, const Common::String &source) const;
	bool isAgentHidden(const Common::String &name) const;
	bool isAgentHidden(uint scene, uint agent) const;
	const PropertySet *agentProperties(uint scene, uint agent) const;
	float pathSpeedScale(const Common::String &name) const;
	bool agentSelectable(const Common::String &name, bool authored) const;
	bool agentSelectable(uint scene, uint agent, bool authored) const;
	float selectionBrightness(uint scene, uint agent) const;
	bool worldPose(uint scene, uint agent, AgentPose &result, Diagnostic &error, const PoseSource *motion = nullptr) const;
	// HUD text may be authored below an external screen anchor which is not
	// present in the local scene; keep in-scene transforms and stop at that root.
	bool hudTextPose(uint scene, uint agent, AgentPose &result, Diagnostic &error) const;
	// Poll callbacks must not re-enter the scheduler.
	void setCancelPoll(bool (*callback)(void *), void *context) { _vm.setCancelPoll(callback, context); }

private:
	friend struct ScriptSchedulerTestAccess;
	friend struct HudViewTestAccess;
	friend struct IdleAudioTestAccess;
	friend struct PropertyHandleTestAccess;
	friend struct ControllerTestAccess;
	friend struct CursorStateTestAccess;
	friend struct DialogCallbackTestAccess;
	friend struct WalkScriptTestAccess;
	friend struct ProjectOptionTestAccess;
	using State = Lua50::lua_State;
	bool initializeEnvironment(Diagnostic &error, const ResourceStore *resources);
	void resetEnvironment();
	struct ControllerObject;
	struct Task {
		uint32 id = 0;
		Common::String resource;
		State *thread = nullptr;
		Task *parent = nullptr;
		float deadline = 0;
		Common::String waitingChore;
		uint32 waitingDialog = 0;
		const ControllerObject *waitingController = nullptr;
		const SoundTrack *waitingSound = nullptr;
		const AgentObject *waitingPath = nullptr;
		uint32 pathRevision = 0;
		float choreStart = 0;
		bool active = false;
		bool cancelPending = false;
		bool transient = false;
		bool selectedGameLogicAgent = false;
		Common::Array<Common::String> imports;
	};
	enum { kMaxTasks = 4096 };
	ScriptVM _vm;
	const ResourceStore *_resources = nullptr;
	LoadingDisplay *_loadingDisplay = nullptr; // Borrowed from the presentation layer.
	bool _notifyingLoad = false;
	Common::String _loadingCallback;
	Common::String _eventCallbacks[8]; // Dialog begin/end/choice, subtitle create/destroy/sequence begin/end, exchange repeated.
	static int setEventCallback(State *state);
	bool _projectOptionFlags[5] = {}; // Dialog, text, walk, light radius, 16:9 aspect requests.
	uint _renderQualityLevel = 0; // No project quality selected yet.
	Common::HashMap<Common::String, PropertySet, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _globalPropertySets;
	PropertyValue *numericResourceProperty(const char *resource, uint64 key);
	static int propertySet(State *state);
	static int propertyGet(State *state);
	static int projectOption(State *state);
	static int isEnginePC(State *state);
	static int isEditorMode(State *state);
	static int renderGetQualityLevels(State *state);
	static int renderGetDisplayResolutions(State *state);
	static int renderSetCurQualityLevel(State *state);
	static int renderSetScreenSize(State *state);
	static int registrySetValue(State *state);
	Common::Array<SceneRegistration> _scenes;
	Common::Array<SceneOpenRequest> _sceneOpenRequests;
	Common::Array<Common::String> _sceneRemoveRequests;
	AgentObject *_cursorAgent = nullptr;
	const char *_cursorName = nullptr; // Points to a supported cursor name.
	bool _cursorHidden = false, _cursorWarp = false;
	float _cursorX = 0.5f, _cursorY = 0.5f;
	bool _pressed[256] = {};
	static int keyPressed(State *state);
	static int pushPosition(State *state, double x, double y, double z);
	static SceneInlineVector readPosition(State *state, const char *kind, int index = 2);
	static int cursorGetPos(State *state);
	static int cursorGetAgent(State *state);
	static int cursorSetPos(State *state);
	static int cursorCenter(State *state);
	static int cursorSet(State *state);
	static int cursorHide(State *state);
	static int cursorHidden(State *state);
	struct KeyCallback {
		const void *owner; // Stable AgentObject address or &_preferences.
		uint64 key;
		Common::String name, property;
	};
	enum { kMaxKeyCallbacks = 256 };
	Common::Array<KeyCallback> _keyCallbacks;
	struct MultiKeyCallback {
		AgentObject *owner = nullptr;
		Common::String file, name;
		bool parents = false;
		Common::HashMap<uint64, bool> keys;
	};
	Common::Array<MultiKeyCallback> _multiKeyCallbacks;
	static int propertyAddMultiKeyCallback(State *state);
	static int propertyRemoveMultiKeyCallback(State *state);
	static int propertyMultiKeyCallback(State *state, bool add);
	static int notifyAgentProperty(State *state, uint64 key);
	static int notifyProperty(State *state, const void *receiver, uint64 key);
	static int propertyAddKeyCallback(State *state);
	static int propertyClearKeyCallbacks(State *state);
	static int propertyDontSaveInSaveGames(State *state);
	static int propertyMakeLocal(State *state);
	static int propertyRemove(State *state);
	const void *propertyCallbackOwner(State *state);
	Preferences _preferences;
	Preferences::Entries _savedPreferences;
	Common::HashMap<uint64, PropertyValue> _preferenceArrays, _savedArrays;
	struct ContainerResource {
		const PropertyValue *source;
		PropertyValue value;
	};
	Common::List<ContainerResource> _containerResources;
	static void installContainers(State *state);
	static int containerAccess(State *state);
	PropertyValue *activeContainer(State *state, bool &writable);
	PropertyValue *containerResource(const PropertyValue &array, uint index);
	bool loadPreferences();
	static int getPreferences(State *state);
	static int preferenceIndex(State *state);
	Common::List<PropertyValue> _soundResources;
	Common::List<SoundTrack> _sounds;
	SoundTrack *soundController(State *state);
	PropertyValue *soundResource(const Common::String &name);
	static int soundPlay(State *state);
	static int soundControl(State *state);
	static int controllerFind(State *state);
	static int fileStripExtension(State *state);
	static int fileSetExtension(State *state);
	static int resourceGetName(State *state);
	static int agentPropertyAccess(State *state);
	static int pushSoundController(State *state);
	static void installSound(State *state);
	static int preferenceWrite(State *state);
	static Preference *findPreference(State *state);
	static int sceneAdd(State *state);
	static int sceneOpen(State *state);
	static int sceneRemove(State *state);
	int activeSceneIndex(State *state, int index = 1) const;
	static int sceneFind(State *state);
	static int sceneHide(State *state);
	static int sceneIsHidden(State *state);
	static int sceneIsActive(State *state);
	static int sceneGetSceneAgent(State *state);
	static int agentHide(State *state);
	static int shaderOverrideTexture(State *state);
	static int agentSetSelectable(State *state);
	static int renderSetSelectable(State *state);
	static int selectDimAmount(State *state);
	static int propertyExists(State *state);
	static int frameTime(State *state);
	static int averageFrameTime(State *state);
	float _selectDim = 0;
	float _frameTimes[16] = {};
	uint _frameIndex = 0, _frameCount = 0;
	static int pathAgentSetSpeedScale(State *state);
	static int pathAgentStop(State *state);
	static int pathAgentFacePos(State *state);
	static int pathAgentGetUsePosition(State *state);
	static int pathAgentTo(State *state);
	static int pathAgentToAndWait(State *state);
	static int startPath(State *state, bool wait);
	void updatePaths(float delta);
	static void faceDirection(AgentObject &actor, double x, double z);
	PropertyValue *walkBoxesHandle(uint scene);
	WalkBoxes &loadWalkBoxes(State *state, uint scene, const PropertyValue &handle);
	static int sceneSetWalkBoxes(State *state);
	static int pathAgentGetWalkBoxes(State *state);
	static int walkBoxesPosOnWalkBoxes(State *state);
	static int walkBoxesGetClickPos(State *state);
	static int walkBoxesDisableTri(State *state);
	static int walkBoxesDisableAreaAroundAgent(State *state);
	static int walkBoxesEnableAll(State *state);
	void invalidatePaths(uint scene);
	WalkBoxes &sceneWalkBoxes(State *state, int scene);
	bool cameraProjection(uint scene, uint agent, AgentPose &pose, double &scale) const;
	static int agentGetRightVec(State *state);
	static int agentGetForwardVec(State *state);
	static int agentRotateToWorld(State *state);
	static int agentRotateToLocal(State *state);
	static int agentDirection(State *state, bool forward);
	static int rotateVector(State *state, bool world);
	static int rotateAroundAxis(State *state);
	static int cameraProject(State *state);
	static int pathAgentIsPathing(State *state);
	static int agentExists(State *state);
	bool activeAgent(const char *name, size_t length, uint &scene, uint &agent) const;
	struct AgentObject {
		uint scene = 0, agent = 0;
		const void *handle = nullptr;
		const void *proxy = nullptr;
		const void *sceneProxy = nullptr;
		Common::HashMap<uint64, bool> overrides;
		PropertySet properties;
		PropertySet propertyDefaults;
		Common::HashMap<uint64, Common::String> propertyNames;
		Common::Array<PropertyValue::TextureOverride> textures;
		Common::HashMap<uint64, bool> localizedKeys;
		SceneInlineVector authoredPosition;
		SceneInlineVector localPosition;
		SceneInlineQuaternion localRotation;
		int attachedParent = -1;
		uint64 attachedJoint = 0;
		uint32 blockingDialog = 0;
		bool hasPosition = false;
		bool parented = false;
		bool detached = false;
		bool loaded = false;
		bool hidden = false;
		IdleClock idleClock, faceIdleClock;
		float idleCycle = 0;
		uint32 idleSound = 0, idlePlayback = 0;
		uint32 poseEpoch = 0;
		const WalkCycle *cycle = nullptr;
		WalkClock walk;
		float distance = 0, lastWalk = -1;
		uint stepIndex = 0;
		float speedScale = 1;
		Common::Array<SceneInlineVector> path;
		uint nextPoint = 0;
		uint32 pathRevision = 0;
		float pathSpeed = 0;
		bool highlight = false;
		int8 selectable = -1; // -1 inherits Game Selectable from the property set.
	};
	struct WalkAsset {
		const AgentObject *owner = nullptr;
		WalkCycle cycle;
	};
	Common::List<WalkAsset> _walks;
	Common::Array<ActiveCue> _footsteps;
	Common::HashMap<Common::String, float> _stepLengths;
	uint32 _nextFootstep = 0;
	bool updateWalking(Diagnostic &error);
	bool startStride(AgentObject &actor, Diagnostic &error);
	bool footstep(AgentObject &actor, float age, Diagnostic &error);

	struct WorldEvent {
		enum Kind { kTrigger, kCamera, kDialog, kProperty } kind;
		Common::String property;
		bool flag = false, numeric = false;
		float number = 0;
		PropertyValue *sound = nullptr;
		const Common::String *command = nullptr;
		uint scene = 0, trigger = 0;
		int target = -1;
		Common::String camera;
		uint32 id = 0;
	};
	static char worldFactoryKey;
	static int pushWorldEvent(State *state);
	static void installWorld(State *state);
	static int sceneAgents(State *state);
	static int sceneGetActiveSceneNames(State *state);
	static int sceneBottom(State *state);
	static int sceneCamera(State *state);
	static int agentGetCamera(State *state);
	void prepareCameraScene(State *state, uint scene);
	static int pushSceneCamera(State *state, uint scene);
	static int sceneCameraCallback(State *state);
	static int cameraControl(State *state);
	static int renderDelay(State *state);
	bool prepareWorld(uint scene, Diagnostic &error);
	bool updateCameraTrack(uint scene, uint camera, Diagnostic &error);
	bool updateCameraPath(uint scene, CameraTrack &track, float elapsed, Diagnostic &error);
	bool updateCameraAim(uint scene, CameraTrack &track, float elapsed, Diagnostic &error);
	bool callWorld(const Common::String &name, const WorldEvent &event, uint32 budget, Diagnostic &error);
	bool changeCamera(uint scene, uint camera, bool pop, bool replace = false);
	bool authoredProperties(const SceneAgent &agent, PropertySet &values, Diagnostic &error);
	bool resolveProperties(AgentObject &object, Diagnostic &error);
	void removeAgentOverride(AgentObject &object, uint64 key);
	uint _renderDelay = 0;
	Common::List<AgentObject> _agentObjects; // Stable registry keys and closure addresses.
	struct MenuPlayback {
		MenuTimeline timeline;
		uint32 playback = 0;
		Common::Array<AgentObject *> targets;
		const Task *task = nullptr;
		float elapsed = 0;
	};
	MenuPlayback _menu, _submenu;
	OverlayFade _overlay;
	float _overlayStart = 0;
	MenuTimeline _transition;
	uint32 _nextMenuPlayback = 0, _transitionPlayback = 0;
	float _transitionStart = 0, _transitionElapsed = 0;
	uint32 _animationRevision = 0;
	bool startMenu(uint scene, const ChoreDefinition &chore, MenuPlayback &playback, Diagnostic &error);
	static bool loadedChore(State *state, ChoreDefinition &chore, int index = 1);
	static int playLoadedChore(State *state, bool wait);
	void sampleMenu(MenuPlayback &playback);
	void updateMenu();
	bool initPosition(AgentObject &object, Diagnostic &error);
	struct Timeline {
		struct Binding {
			Binding() : target(0), object(nullptr), poseEpoch(0) {}
			Binding(uint target, AgentObject *object, uint32 poseEpoch = 0)
				: target(target), object(object), poseEpoch(poseEpoch) {}
			uint target;
			AgentObject *object;
			uint32 poseEpoch;
		};
		Cinematic clip;
		CinematicSound sounds;
		float lastSample = -1;
		bool hasSound = false;
		Common::Array<Binding> bindings;
	};
	struct IdleAudio {
		CinematicSound sounds;
		float duration = 0;
		uint32 index = 0;
	};
	const IdleAudio *idleAudio(const Common::String &file, Diagnostic &error);
	Common::HashMap<Common::String, IdleAudio, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _idleSounds;
	uint32 _idleAudioBytes = 0, _nextIdlePlayback = 0;
	Common::Array<ActiveCue> _activeCues;
	bool updateCues(Diagnostic &error);
	struct Subtitle {
		uint32 id = 0, playback = 0, cue = 0;
		Common::String target, text;
		AgentObject *display = nullptr;
		uint advances = 0;
		float phase = 0;
	};
	Subtitle _subtitle;
	uint32 _lastSubtitleId = 0;
	bool updateSubtitles(uint32 budget, Diagnostic &error);
	static int subtitleControl(State *state);
	bool bindTimeline(Timeline &timeline, const ChoreDefinition &chore, Diagnostic &error, AgentObject *replacement = nullptr);
	struct TimelineProperty {
		AgentObject *owner;
		uint64 key;
		MenuValue value;
	};
	Common::Array<TimelineProperty> _timelineProperties;
	void queueTimelineProperty(AgentObject &owner, uint64 key, const MenuValue &value);
	bool notifyTimeline(uint32 budget, Diagnostic &error);
	void sampleTimeline(Timeline &timeline, float seconds);
	static int playTimeline(State *state, int priority = 100, AgentObject *replacement = nullptr);

	struct DialogFile {
		Common::String name;
		PropertyValue handle;
		DialogGraph graph;
	};
	struct DialogHistory {
		Common::HashMap<Common::String, uint32, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> previous;
		Common::HashMap<uint32, uint32> exchanges;
	};
	struct DialogPlayback {
		struct Visibility {
			AgentObject *object;
			bool hidden;
		};
		struct Attachment {
			AgentObject *child;
			int parent;
			int attachedParent;
			uint64 attachedJoint;
			bool detached;
		};
		Common::Array<Attachment> attachments;
		Common::Array<Visibility> visibility;
		bool visibilityCaptured = false;
		Common::String name;
		DialogPlan plan;
		DialogFile *conversation = nullptr;
		ConversationState state;
		uint response = 0;
		bool playing = false;
		Timeline timeline;
		ControllerObject *controller = nullptr;
		uint32 id = 0;
		uint scene = 0;
		float elapsed = 0;
		int camera = -1;
		bool started = false, cancelled = false;
		bool waiting() const { return conversation && state.phase == ConversationState::kWaiting; }
	};
	LanguageCatalog _dialogLanguage;
	// The Lua handles and graph belong to one script environment, while
	// consumed exchanges and one-shot topics belong to the game session.
	Common::HashMap<Common::String, DialogHistory, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _dialogHistory;
	Common::List<DialogFile> _dialogFiles;
	Common::List<DialogPlayback> _dialogs;
	uint32 _lastDialogId = 0;
	Common::String _lastCompletedDialog;
	static void installDialog(State *state);
	static int dialogGetText(State *state);
	static int dialogRequest(State *state);
	static int conversationRequest(State *state);
	static int dialogChoice(State *state);
	static int dialogControl(State *state);
	DialogPlayback *dialogById(uint32 id);
	bool validDialogHandle(const PropertyValue *value) const;
	DialogFile *dialogFile(const Common::String &name, Diagnostic &error);
	uint32 previousDialogExchange(const Common::String &filename, const Common::String &item) const;
	bool openDialog(DialogFile &file, const Common::String &item, uint scene, Diagnostic &error);
	bool openConversation(const Common::String &filename, const Common::String &name, const Common::String &branch,
	                      uint scene, Diagnostic &error);
	bool advanceConversation(DialogPlayback &dialog, uint32 budget, Diagnostic &error);
	bool selectDialogCamera(DialogPlayback &dialog, int camera);
	bool selectDialogCamera(DialogPlayback &dialog, const Common::String &name, Diagnostic &error);
	bool sampleDialog(DialogPlayback &dialog, Diagnostic &error);
	bool updateDialogs(uint32 budget, Diagnostic &error);
	bool dialogScript(const Common::String &script, const Common::String &name, uint32 budget, Diagnostic &error);
	bool attachDialog(DialogPlayback &dialog, AgentObject &child, const AgentObject *parent, Diagnostic &error);
	bool stageDialogAttachment(DialogPlayback &dialog, AgentObject &child, const Common::String &parent,
	                           bool attachRoot, Diagnostic &error);
	bool commitDialogActions(const DialogPlayback &dialog, Diagnostic &error);
	bool finishExchange(DialogPlayback &dialog, uint32 budget, Diagnostic &error);
	void captureDialogVisibility(DialogPlayback &dialog);
	void restoreDialogVisibility(DialogPlayback &dialog);
	bool applyDialogBlocking(uint scene, const Cinematic &clip, Diagnostic &error);
	bool updateExchange(DialogPlayback &dialog, uint32 budget, Diagnostic &error);
	struct ControllerObject {
		uint32 dialogId = 0, playback = 0;
		bool privateWait = false, paused = false;
		ChoreDefinition chore;
		Timeline timeline;
		Common::String animationName;
		ByteBuffer animationData;
		AnimationClip animation;
		VectorTrack scale;
		bool looping = false;
		float contribution = 1;
		float fadeStart = 0, fadeDuration = 0, fadeFrom = 1, fadeTo = 1;
		uint targetScene = 0, targetAgent = 0;
		// A script may attach playback to another scene without retargeting the actor.
		int ownerScene = -1;
		uint clockScene() const { return ownerScene < 0 ? targetScene : uint(ownerScene); }
		int32 priority = 100;
		float length = 0, time = 0;
		bool stopped = false;
		const void *handle = nullptr;
		void fade(float now, float seconds, float from, float to) {
			fadeFrom = from;
			fadeStart = now;
			fadeDuration = seconds;
			fadeTo = to;
			contribution = seconds == 0 ? to : from;
		}
	};
	struct TerminalPose {
		uint scene = 0, agent = 0, target = 0;
		uint32 poseEpoch = 0;
		Cinematic clip;
	};
	Common::List<ControllerObject> _controllers; // Published handles keep a stable registry key.
	Common::HashMap<uint64, TerminalPose> _terminalPoses;
	uint32 _nextChorePlayback = 0;
	void releaseWaitedChores();
	enum { kMaxControllers = 4096 };
	size_t _controllerByteLimit = 64u * 1024u * 1024u;
	size_t _controllerRetainedBytes = 0;
	bool activeChoreHandle(const PropertyValue *value) const;
	ControllerObject *rootedController(State *state);
	static int pushControllerTable(State *state);
	static int choreGetAgents(State *state);
	static int chorePlay(State *state);
	static int chorePlayAndWait(State *state);
	static bool signedChorePriority(State *state, int index, int &priority);
	static bool mirroredTimelineTarget(const CinematicTarget &target, const CinematicTarget &bound,
	                                   const Common::Array<CinematicResource> &resources);
	static int waitForController(State *state);
	static int playAnimation(State *state);
	static int controllerGetTime(State *state);
	static int controllerGetContribution(State *state);
	static int controllerFadeTo(State *state);
	static int controllerIsPlaying(State *state);
	static int controllerStop(State *state);
	static int controllerKill(State *state);
	static int controllerWait(State *state);
	static int controllerGetLength(State *state);
	static int controllerSetScene(State *state);
	static int meshGetDiffuseTexture(State *state);
	static int controllerSetTime(State *state);
	AgentObject *_selectedGameLogicAgent = nullptr;
	Common::String _logicScene;
	Common::HashMap<Common::String, PropertySet> _logicState;
	// Explicit dialog actions and final visibility carry over. Transient poses
	// and camera properties belong to the current scene instance.
	typedef Common::HashMap<Common::String, PropertySet> AgentActions;
	Common::HashMap<Common::String, AgentActions> _worldActions;
	uint _worldActionCount = 0;
	static const uint64 kActionVisible = 0x9c3c5c9dcb9e790eULL;
	AgentObject *namedAgent(State *state);
	AgentObject *argumentAgent(State *state);
	AgentObject *agentObject(uint scene, uint agent);
	AgentObject *rootedAgentObject(State *state, bool properties);
	bool loadProperties(AgentObject &object);
	static void pushPropertyProxy(State *state, AgentObject &object);
	static void pushAgentPair(State *state, AgentObject &object);
	static int pushSceneProperties(State *state, AgentObject &object);
	static int agentGetSceneProperties(State *state);
	static int sceneGetAgentSceneProps(State *state);
	AgentObject *scenePropertyObject(State *state);
	static int agentFind(State *state);
	static int agentCreate(State *state);
	static int pushCreatedAgent(State *state);
	static int agentGetName(State *state);
	static int agentIsHidden(State *state);
	static int agentIsUnderCursor(State *state);
	static int agentGetScene(State *state);
	static int pushScene(State *state, int scene);
	struct Mapper {
		int scene = -1; // Named maps can be enabled by any scene.
		InputMap map;
		bool enabled;
	};
	Common::List<Mapper> _mappers;
	Common::String _rolloverAgent, _hiddenHit;
	AgentObject *_cursorHit = nullptr;
	void rememberCursorHit(const Common::String &name);
	static char eventFactoryKey;
	static int buildInputEvent(State *state);
	static int inputMapperIsActive(State *state);
	static int inputMapperActivate(State *state);
	static int inputMapperDeactivate(State *state);
	static int inputMapperChange(State *state, bool enable);
	static int rolloverResetStatus(State *state);
	bool setInputMap(const Common::String &name, int scene, bool enabled, Diagnostic &error);
	const AgentObject *propertyOwner(const PropertyValue *value) const;
	ScriptResult startCallback(const Common::String &name, const InputEvent *event, uint32 budget, uint32 &taskId,
	                           const WorldEvent *world = nullptr);
	static int getTextFileContents(State *state);
	static int textGetLineHeight(State *state);
	static int textGetNumLines(State *state);
	uint textMetric(AgentObject &object, bool countLines);
	Common::HashMap<Common::String, uint, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _lineHeights;
	static int agentGetParent(State *state);
	static int agentAttach(State *state);
	static int agentAttachToNode(State *state);
	static int shaderSetLightGroup(State *state);
	static int agentDetach(State *state);
	static int agentRotation(State *state, bool world, bool write);
	static int agentGetRot(State *state);
	static int agentGetWorldRot(State *state);
	static int agentSetRot(State *state);
	static int agentSetWorldRot(State *state);
	bool detach(AgentObject &object);
	bool rotation(AgentObject &object, bool world, bool write, SceneInlineVector &euler);
	AgentSlot &agentSlot(uint scene, uint agent) const;
	const AgentObject *existingAgent(uint scene, uint agent) const;
	bool parentIndex(uint scene, uint agent, const SceneInlineTransform &transform, int &result) const;
	bool resolvePose(uint scene, uint agent, int forbidden, AgentPose &result, Diagnostic &error,
	                 const PoseSource *motion = nullptr, bool allowMissingOuterParent = false) const;
	bool attach(AgentObject &child, const AgentObject &parent, bool keepWorld);
	static int agentRestore(State *state);
	static int agentGetPos(State *state);
	static int agentSetPos(State *state);
	static int agentGetWorldPos(State *state);
	static int agentSetWorldPos(State *state);
	bool scriptPose(AgentObject &object, AgentPose &pose, Diagnostic &error);
	static int agentGetAnglesTo(State *state);
	static int agentGetSelectionCenter(State *state);
	static int agentGetScreenPos(State *state);
	static int agentSetWorldPosFromScreenPos(State *state);
	enum PositionSpace { kLocalSpace, kWorldSpace };
	AgentObject *positionAgent(State *state, PositionSpace space);
	bool placeAtNearPlane(AgentObject &object, const SceneInlineVector &screen,
			bool fixedWorldZ = false, double worldZ = 0);
	bool uiCamera(const AgentObject &object, SceneInlineVector &origin, double &halfHeight);
	static int agentGetProperties(State *state);
	static int gameLogicSetAgent(State *state);
	static PropertyValue *lookupAgentProperty(State *state, AgentObject &object, uint64 key);
	static PropertyValue *agentProperty(State *state, uint64 &key);
	struct PropertyFile {
		Common::String name;
		PropertySet values;
		const void *handle = nullptr;
	};
	Common::List<PropertyFile> _propertyFiles;
	PropertyFile *loadPropertyFile(const Common::String &name, Diagnostic &error);
	PropertyFile *propertyFileHandle(State *state, int index);
	PropertyValue *fileProperty(const PropertyValue *value);
	bool fromPropertyFile(const PropertyValue *value);
	static void setPropertyFileMetatable(State *state);
	static void pushPropertyFile(State *state, PropertyFile *file);
	static int filePropertyIndex(State *state);
	static int propertyHasGlobal(State *state);
	static int loadResource(State *state);
	static int preLoad(State *state);
	static int garbageCollect(State *state);
	bool readChore(const Common::String &name, ChoreDefinition &chore, Diagnostic &error);
	ChoreDefinition _preloadedChore;
	static char choreHandleMapKey;
	uint _choreHandleSpareSlots = 0;
	static char propertyHandleMapKey;
	static char meshHandleMapKey;
	uint _propertyHandleSpareSlots = 0;
	void pushPropertyHandle(State *state, PropertyValue &value);
	static void pushMeshHandle(State *state, const PropertyValue &value);
	static const PropertyValue *propertyHandle(State *state, int index);
	static int pushPropertyValue(State *state, PropertyValue *value);
	static int agentPropertyIndex(State *state);
	static int agentPropertyWrite(State *state);
	bool registerScene(const Common::String &name, const Common::String &callback);
	Common::HashMap<Common::String, uint32> _loading;
	Common::HashMap<Common::String, bool> _loaded;
	Common::Array<Common::String> _scriptRequests;
	uint32 _importAttempts = 0;
	Common::String _newGame, _saveRequest;
	ScriptSaves _scriptSaves;
	uint _profileRevision = 0;
	static int saveGame(State *state);
	static int savePreferences(State *state);
	static int fileGetUserDirectory(State *state);
	static int fileFindFirst(State *state);
	static int fileFindNext(State *state);
	static int fileExists(State *state);
	static int fileDelete(State *state);
	static int loadGame(State *state);
	static int scriptPrint(State *state);
	static int symbolToString(State *state);
	static int scriptDate(State *state);
	bool _quitRequested = false;
	static int newGame(State *state);
	static int engineQuit(State *state);
	static int loadScriptRequest(State *state);
	static int beginImport(State *state);
	static int finishImport(State *state);
	void completeImport();
	static int setLoadingCallback(State *state);
	static int renderFullscreenTexture(State *state);
	int notifyLoaded(State *state);
	int prepareImport(State *state, const Common::String &name);
	bool loadImport(State *state, const Common::String &name);
	// Lua handles and registry keys point at stable nodes. Completed input
	// and world callbacks can be unlinked without moving suspended threads.
	Common::List<Task> _tasks;
	uint32 _lastId = 0;
	float _time = 0;
	Task *_active = nullptr;
	ScriptResult _failure{ScriptStatus::Complete, {}};

	const Task *runningTask(uint32 id) const;
	Task *create(State *state, const Common::String &resource, bool handle);
	static void root(State *state, void *context);
	void stop(Task &task);
	void rollbackGameLogicSelection();
	void fail(const Common::String &resource, const char *code, const char *detail);
	ScriptResult finish(ScriptStatus status);
	ScriptStatus run(Task &task, int nargs);
	ScriptResult start(const Common::String *source, const ByteBuffer *bytes, const Common::String &resource, uint32 budget, uint32 &taskId);
	static int install(State *state);
	static ScriptScheduler &owner(State *state);
	static Task *handle(State *state);
	static int threadStart(State *state);
	static int doString(State *state);
	static int threadKill(State *state);
	static int threadIsRunning(State *state);
	static int yield(State *state);
	static int sleep(State *state);
	static int totalTime(State *state);
};

} // End of namespace Telltale
#endif
