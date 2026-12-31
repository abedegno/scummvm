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

#include "common/algorithm.h"
#include "common/debug.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/ptr.h"
#include "common/savefile.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/translation.h"
#include "engines/util.h"
#include "graphics/blit.h"
#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/managed_surface.h"
#include "graphics/renderer.h"

#include "telltale/game.h"
#include "telltale/opening_run.h"
#include "telltale/hud_view.h"
#include "telltale/inventory_view.h"
#include "telltale/timeline_mixer.h"
#include "telltale/legal_card.h"
#include "telltale/legal_fade.h"
#include "telltale/menu_view.h"
#include "telltale/telltale.h"
#include "telltale/world_gl.h"
#include "telltale/world_view.h"

namespace Telltale {
namespace {

Common::Error runtimeError(const Diagnostic &error) {
	const Common::String message = Common::String::format("%s: %s (%s)", error.resource.c_str(),
	                                                    error.detail.c_str(), error.code.c_str());
	warning("Telltale runtime: %s", message.c_str());
	return Common::Error(Common::kUnknownError, message);
}

// The script registry keeps controller identities stable for one environment.
// The decoder owns its own stream and is stopped before an identity is reused.
struct SceneVoice {
	SceneVoice(Audio::Mixer *mixer, const ScriptScheduler::SoundTrack *source)
		: track(source), seekRevision(source->seekRevision), player(mixer) {}
	const ScriptScheduler::SoundTrack *track;
	uint32 seekRevision;
	AmbientPlayer player;
};

bool mixScene(Audio::Mixer *mixer, Common::List<SceneVoice> &voices, const ScriptScheduler &scheduler, Diagnostic &error) {
	for (auto it = voices.begin(); it != voices.end();) {
		if (it->track->stopped || it->seekRevision != it->track->seekRevision)
			it = voices.erase(it);
		else
			++it;
	}
	const auto levels = scheduler.mixerLevels();
	for (const auto &track : scheduler.soundTracks()) {
		if (track.stopped)
			continue;
		const float volume = track.volume * (track.music ? levels.music : track.ambient ? levels.ambient : levels.effects);
		auto it = voices.begin();
		while (it != voices.end() && it->track != &track)
			++it;
		if (it != voices.end()) {
			it->player.apply(volume, track.paused);
			continue;
		}
		if (track.paused)
			continue;
		voices.emplace_back(mixer, &track);
		const Audio::Mixer::SoundType type = track.music ? Audio::Mixer::kMusicSoundType : Audio::Mixer::kSFXSoundType;
		if (!voices.back().player.play(track.data, volume, 0, track.looping, error, type, track.position)) {
			if (error.code != "sound_mixer" && error.code != "sound_vorbis_unavailable")
				return false;
			warning("Telltale audio: %s", error.detail.c_str());
			error.clear();
		}
	}
	return true;
}

bool stopRequested(void *) {
	return Engine::shouldQuit();
}

bool saveCheckpoint(Common::SaveFileManager &files, const Common::String &filename, const ReplayLog &log) {
	Common::ScopedPtr<Common::OutSaveFile> output(files.openForSaving(filename));
	if (!output || !log.write(*output))
		return false;
	output->finalize();
	return !output->err();
}

bool loadCheckpoint(Common::SaveFileManager &files, const Common::String &filename, ReplayLog &log) {
	Common::ScopedPtr<Common::InSaveFile> input(files.openForLoading(filename));
	return input && log.read(*input);
}

// The guest save browser and the launcher's numbered slots have separate
// namespaces. Never pass a script path or search mask to the host.
class MenuSaveFiles {
public:
	MenuSaveFiles(Common::SaveFileManager &files, const Common::String &target) :
		_files(files), _prefix(target + ".tomi-") {}

	Common::String filename(const Common::String &name) const {
		return _prefix + (name == ScriptSaves::kAuto ? Common::String("auto") : name) + ".rpl";
	}

	bool mount(GameSession &game, Diagnostic &error) const {
		ScriptSaves::Names names;
		if (game.checkpoint().count() || _files.exists(filename(ScriptSaves::kAuto)))
			names.push_back(ScriptSaves::kAuto);
		auto entries = _files.listSavefiles(_prefix + "101_*.save.rpl");
		Common::sort(entries.begin(), entries.end());
		for (const auto &entry : entries) {
			if (names.size() >= ScriptSaves::kMaxFiles)
				break;
			if (!entry.hasPrefix(_prefix) || !entry.hasSuffix(".save.rpl") || entry.size() <= _prefix.size() + 4)
				continue;
			const auto name = entry.substr(_prefix.size(), entry.size() - _prefix.size() - 4);
			if (name != ScriptSaves::kAuto && ScriptSaves::validName(name))
				names.push_back(name);
		}
		game.setSaveFiles(names);
		const auto path = _prefix + "prefs";
		if (!_files.exists(path))
			return true;
		Common::ScopedPtr<Common::InSaveFile> input(_files.openForLoading(path));
		PlayerProfile profile;
		ByteBuffer bytes;
		if (input && input->size() > 0 && input->size() <= PlayerProfile::kMaxBytes) {
			bytes.resize(input->size());
			if (input->read(bytes.data(), bytes.size()) == bytes.size() && !input->err() &&
			    profile.decode(bytes.data(), bytes.size())) {
				debug(1, "Telltale loaded preferences with %u save descriptions", profile.saves.size());
				return game.setProfile(profile, error);
			}
		}
		warning("Telltale: ignoring unreadable player preferences");
		return true;
	}

	bool saveProfile(const PlayerProfile &profile) const {
		ByteBuffer bytes;
		if (!profile.encode(bytes))
			return false;
		Common::ScopedPtr<Common::OutSaveFile> output(_files.openForSaving(_prefix + "prefs"));
		if (!output || output->write(bytes.data(), bytes.size()) != bytes.size())
			return false;
		output->finalize();
		return !output->err();
	}

	bool apply(const GameSession &game) const {
		const auto &name = game.manualSave();
		const auto &previous = game.replacedSave();
		if (!previous.empty()) {
			if (!ScriptSaves::validName(previous) || previous == ScriptSaves::kAuto)
				return false;
			const auto oldPath = filename(previous);
			ReplayLog old;
			if (!loadCheckpoint(_files, oldPath, old))
				return false;
			if (name.empty()) {
				if (!_files.removeSavefile(oldPath))
					return false;
				debug(1, "Telltale deleted manual save %s", previous.c_str());
				return true;
			}
		}
		if (!ScriptSaves::validName(name) || name == ScriptSaves::kAuto)
			return false;
		const auto path = filename(name);
		const auto &log = game.menuEntry();
		if (_files.exists(path) || !saveCheckpoint(_files, path, log))
			return false;
		// The menu stages deletion before it calls SaveGame. Retain the
		// previous save until the newly written replay passes a full read.
		ReplayLog verified;
		if (!loadCheckpoint(_files, path, verified) || verified.count() != log.count() ||
		    verified.duration() != log.duration())
			return false;
		if (!previous.empty() && !_files.removeSavefile(filename(previous)))
			return false;
		debug(1, "Telltale manual save %s at %.3f", name.c_str(), log.duration());
		return true;
	}

private:
	Common::SaveFileManager &_files;
	Common::String _prefix;
};

Common::String localDate(OSystem &system, const OpeningRun *audit) {
	if (audit) {
		// Input audits must produce byte-identical saves on separate runs.
		const uint elapsed = uint(audit->gameTime()) % 86400;
		return Common::String::format("01/01/2000 %02u:%02u:%02u", elapsed / 3600, elapsed / 60 % 60, elapsed % 60);
	}
	TimeDate now = {};
	system.getTimeAndDate(now);
	return Common::String::format("%02d/%02d/%04d %02d:%02d:%02d", now.tm_mon + 1, now.tm_mday,
	                              now.tm_year + 1900, now.tm_hour, now.tm_min, now.tm_sec);
}

uint32 inputCode(Common::KeyCode code) {
	if (code >= Common::KEYCODE_a && code <= Common::KEYCODE_z)
		return 'A' + (code - Common::KEYCODE_a);
	switch (code) {
	case Common::KEYCODE_TAB: return 9;
	case Common::KEYCODE_LSHIFT:
	case Common::KEYCODE_RSHIFT: return 16;
	case Common::KEYCODE_SPACE: return 32;
	case Common::KEYCODE_RETURN:
	case Common::KEYCODE_KP_ENTER: return 13;
	case Common::KEYCODE_ESCAPE: return 27;
	case Common::KEYCODE_LEFT: return 37;
	case Common::KEYCODE_UP: return 38;
	case Common::KEYCODE_RIGHT: return 39;
	case Common::KEYCODE_DOWN: return 40;
	default: return 0;
	}
}

void fadeCard(const Graphics::Surface &source, Graphics::Surface &output, byte level) {
	// The black overlay covers the entire frame. Always sample the original
	// composite so repeated frames and backward seeks give the same result.
	byte table[256];
	for (int i = 0; i < 256; ++i)
		table[i] = (i * level + 127) / 255;
	for (int y = 0; y < source.h; ++y) {
		const byte *src = (const byte *)source.getBasePtr(0, y);
		byte *dst = (byte *)output.getBasePtr(0, y);
		for (int x = 0; x < source.w; ++x, src += 4, dst += 4) {
			dst[0] = table[src[0]];
			dst[1] = table[src[1]];
			dst[2] = table[src[2]];
			dst[3] = 255;
		}
	}
}

struct GameDisplay : public ScriptScheduler::LoadingDisplay {
	GameDisplay(OSystem &backend, Graphics::Surface &frame) : _system(backend), output(frame) {}

	bool present() {
#ifdef USE_OPENGL_SHADERS
		if (gl)
			return gl->present(output, _system.getWidth(), _system.getHeight());
#endif
		Graphics::Surface *screen = _system.lockScreen();
		if (!screen)
			return false;
		const bool ok = screen->w == output.w && screen->h == output.h && screen->format.bytesPerPixel >= 2 &&
			Graphics::crossBlit((byte *)screen->getPixels(), (const byte *)output.getPixels(), screen->pitch, output.pitch,
			                    output.w, output.h, screen->format, output.format);
		_system.unlockScreen();
		return ok;
	}

	bool drawLoading(const ResourceStore &store, const Common::String &name, Diagnostic &error) override {
		// Import completions can arrive much faster than a visible frame.
		// Throttle presentation only. Lua executes the same callbacks in replay.
		if (hasLoadingFrame && _system.getMillis() - lastLoadingFrame < 100)
			return true;
		if (!MenuView::drawLoading(store, name, output, error))
			return false;
		if (!present()) {
			error.detail = "Could not display loading picture";
			return false;
		}
		_system.updateScreen();
		lastLoadingFrame = _system.getMillis();
		hasLoadingFrame = true;
		debug(2, "Telltale loading texture %s", name.c_str());
		return true;
	}

	bool restore(GameSession &game, const ResourceStore &store, const ReplayLog &log, float through, Diagnostic &error) {
		loading = &game;
		duration = through;
		percent = -1;
		const bool ok = game.replay(store, log, through, error, stopRequested, this, poll);
		loading = nullptr;
		if (ok)
			game.setLoadingDisplay(this);
		return ok;
	}

#ifdef USE_OPENGL_SHADERS
	WorldGL *gl = nullptr;
#endif
	bool showProgress = true;

private:
	// Update between completed VM calls only. Quit remains responsive even
	// during a long replay, without merging live input into its history.
	static bool poll(void *context) {
		auto &display = *static_cast<GameDisplay *>(context);
		auto *events = display._system.getEventManager();
		Common::Event event;
		for (uint i = 0; i < 64 && !Engine::shouldQuit() && events->pollEvent(event); ++i) {
		}
		if (Engine::shouldQuit())
			return true;
		if (display.showProgress && display.duration > 0)
			display.progress();
		return false;
	}

	void progress() {
		const int value = CLIP(int(100 * loading->history().duration() / duration), 0, 100);
		if (value == percent)
			return;
		percent = value;
		const auto &format = output.format;
		output.fillRect(output.getRect(), format.RGBToColor(8, 15, 24));
		const int x = output.w / 2, y = output.h / 2;
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kBigGUIFont);
		font->drawString(&output, _("Loading game..."), 0, y - 12 - font->getFontHeight(), output.w,
		                 format.RGBToColor(238, 233, 213), Graphics::kTextAlignCenter);
		output.fillRect(Common::Rect(x - 150, y, x + 150, y + 5), format.RGBToColor(59, 70, 86));
		if (value)
			output.fillRect(Common::Rect(x - 150, y, x - 150 + value * 3, y + 5), format.RGBToColor(244, 190, 96));
		if (present())
			_system.updateScreen();
	}

	OSystem &_system;
	Graphics::Surface &output;
	uint32 lastLoadingFrame = 0;
	bool hasLoadingFrame = false;
	GameSession *loading = nullptr;
	float duration = 0;
	int percent = -1;
};

} // End of anonymous namespace

// The global main menu runs inside pollEvent. Only publish a fresh
// session once the load has succeeded and control has left that callback.
struct TelltaleEngine::SaveContext {
	const GameSession &game;
	const ResourceStore &store;
	GameDisplay &display;
	bool inWorld;
	Common::ScopedPtr<GameSession> loaded;
};

bool TelltaleEngine::hasFeature(EngineFeature feature) const {
	return feature == kSupportsReturnToLauncher || feature == kSupportsSavingDuringRuntime ||
	       feature == kSupportsLoadingDuringRuntime;
}

bool TelltaleEngine::canSaveGameStateCurrently(Common::U32String *) {
	return _saves && _saves->inWorld && _saves->game.recording() && !_saves->loaded;
}

bool TelltaleEngine::canLoadGameStateCurrently(Common::U32String *) {
	return _saves && !_saves->loaded;
}

Common::Error TelltaleEngine::saveGameStream(Common::WriteStream *stream, bool) {
	return canSaveGameStateCurrently() && stream && _saves->game.history().write(*stream) ?
	       Common::kNoError : Common::kWritingFailed;
}

Common::Error TelltaleEngine::loadGameStream(Common::SeekableReadStream *stream) {
	ReplayLog saved;
	if (!canLoadGameStateCurrently() || !stream || !saved.readSlot(*stream))
		return Common::kReadingFailed;
	Diagnostic error;
	PauseToken pause = pauseEngine();
	Common::ScopedPtr<GameSession> restored(new GameSession());
	if (!_saves->display.restore(*restored, _saves->store, saved, saved.duration(), error))
		return Common::Error(Common::kReadingFailed, error.detail);
	_saves->loaded.reset(restored.release());
	return Common::kNoError;
}

Common::Error TelltaleEngine::playGame(const Common::FSNode &root) {
	ResourceStore store;
	Common::ScopedPtr<GameSession> session(new GameSession());
	MenuSaveFiles menuFiles(*getSaveFileManager(), _targetName);
	const Common::String checkpointName = menuFiles.filename(ScriptSaves::kAuto);
	Diagnostic error;
	WorldRenderer *accelerator = nullptr;
#ifdef USE_OPENGL_SHADERS
	Common::ScopedPtr<WorldGL> gl;
	if (!ConfMan.get("renderer").equalsIgnoreCase("software") &&
	    (Graphics::Renderer::getAvailableTypes() & Graphics::kRendererTypeOpenGLShaders)) {
		const int originalMode = _system->getGraphicsMode();
		initGraphics3d(kScreenWidth, kScreenHeight);
		gl.reset(new WorldGL());
		if (gl->initialize()) {
			accelerator = gl.get();
		} else {
			gl.reset();
			// SDL keeps its 3D flag across initSize calls. Clear it before
			// asking for a lockable software screen.
			_system->beginGFXTransaction();
			const bool selected = _system->setGraphicsMode(originalMode, OSystem::kGfxModeNoFlags);
			const auto status = _system->endGFXTransaction();
			if (!selected || status != OSystem::kTransactionSuccess)
				return Common::Error(Common::kUnsupportedColorMode, "Could not restore 2D graphics");
		}
	}
#endif
	if (!accelerator)
		initGraphics(kScreenWidth, kScreenHeight, nullptr);
	debug(1, "Telltale graphics: %s", accelerator ? "OpenGL shaders" : "software");
	if (!store.open(root, ReadLimits(), error, stopRequested, nullptr))
		return shouldQuit() ? Common::kNoError : runtimeError(error);

	const auto format = Graphics::PixelFormat::createFormatRGBA32();
	Graphics::ManagedSurface card(LegalCard::kWidth, LegalCard::kHeight, format);
	Graphics::ManagedSurface output(LegalCard::kWidth, LegalCard::kHeight, format);
	GameDisplay display(*_system, *output.surfacePtr());
#ifdef USE_OPENGL_SHADERS
	display.gl = gl.get();
#endif
	LegalFade fade;
	MenuView menu;
	WorldView world;
	HudView hud;
	InventoryView inventory;
	bool inInventory = false;
	int inventoryScene = -1;
	Common::ScopedPtr<OpeningRun> audit;
	Audio::Mixer *mixer = _mixer;
	if (ConfMan.hasKey("telltale_opening_report")) {
		audit.reset(new OpeningRun());
		if (!audit->begin(ConfMan.getPath("telltale_opening_report"), ConfMan.get("telltale_opening_run"),
		                  ConfMan.hasKey("telltale_opening_record") && ConfMan.getBool("telltale_opening_record"),
		                  ConfMan.hasKey("telltale_input_route") ? ConfMan.getPath("telltale_input_route") : Common::Path(), error))
			return runtimeError(error);
		mixer = audit->mixer();
		output.clear(format.RGBToColor(0, 0, 0));
	}
	display.showProgress = !audit;
	const int slot = ConfMan.getInt("save_slot");
	if (slot >= 0) {
		ReplayLog saved;
		Common::ScopedPtr<Common::InSaveFile> input(getSaveFileManager()->openForLoading(getSaveStateName(slot)));
		if (input) {
			if (!saved.readSlot(*input))
				return Common::kReadingFailed;
		} else if (slot != 0 || !loadCheckpoint(*getSaveFileManager(), checkpointName, saved)) {
			return Common::Error(Common::kReadingFailed, "No readable Telltale replay checkpoint in this slot");
		}
		if (!display.restore(*session, store, saved, saved.duration(), error))
			return shouldQuit() ? Common::kNoError : runtimeError(error);
	} else {
		session->setLoadingDisplay(&display);
		if (!session->start(store, error, stopRequested, nullptr))
			return shouldQuit() ? Common::kNoError : runtimeError(error);
	}
	if (!menuFiles.mount(*session, error))
		return runtimeError(error);
	TimelineMixer timelineMixer(mixer);
	int activeWorld = -1;
	bool inWorld = false;
	bool menuReady = false, hudReady = false, inMenu = false, pointerVisible = false;
	uint32 animationRevision = 0;
	double menuFrame = -1;
	Common::Point mouse = _system->getEventManager()->getMousePos();
	if (slot >= 0) {
		mouse = Common::Point(session->mouseX(), session->mouseY());
		if (audit)
			audit->restored(session->history().duration());
		else
			_system->warpMouse(mouse.x, mouse.y);
	} else {
		if (audit)
			mouse = Common::Point(kScreenWidth / 2, kScreenHeight / 2);
		session->setMousePosition(mouse.x, mouse.y);
	}
	Common::List<SceneVoice> voices;
	uint32 generation = session->generation();
	uint checkpoint = session->checkpointRevision();
	uint profile = session->scheduler().profileRevision();
	uint32 start = getTotalPlayTime();
	float timeOrigin = session->history().duration();
	int previous = -1;
	bool restoring = slot >= 0;
	while (!shouldQuit()) {
		GameSession &game = *session;
		game.setDate(localDate(*_system, audit.get()));
		Common::String pendingLoad = game.takeLoadRequest();
		const auto &scheduler = game.scheduler();
		bool changed = false, moved = false, restart = false;
		Common::Event event;
		if (audit) {
			// Keep quit events responsive without merging physical input
			// into the recorded command sequence.
			while (_system->getEventManager()->pollEvent(event)) {}
			event = Common::Event();
		}
		SaveContext saves{game, store, display, inWorld, Common::ScopedPtr<GameSession>()};
		auto nextEvent = [&]() {
			if (!pendingLoad.empty())
				return true;
			if (audit)
				return audit->event(event);
			_saves = restoring ? nullptr : &saves;
			const bool received = _system->getEventManager()->pollEvent(event);
			_saves = nullptr;
			return received || saves.loaded;
		};
		while (nextEvent()) {
			// Picking still refers to the old session until the restored
			// actors and camera have produced their first frame.
			if (restoring)
				continue;
			if (event.type == Common::EVENT_SCREEN_CHANGED)
				previous = -1;

			const bool hotkey = event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat &&
			                    (event.kbd.keycode == Common::KEYCODE_F7 || event.kbd.keycode == Common::KEYCODE_F8);
			if ((hotkey || !pendingLoad.empty()) && !saves.loaded) {
				const bool rewind = pendingLoad.empty() && event.kbd.keycode == Common::KEYCODE_F7;
				const Common::String requested = pendingLoad;
				pendingLoad.clear();
				ReplayLog saved;
				const ReplayLog *log = rewind ? &game.history() : &game.checkpoint();
				if (!requested.empty() || (!rewind && !log->count())) {
					const auto path = requested.empty() ? checkpointName : menuFiles.filename(requested);
					if (loadCheckpoint(*getSaveFileManager(), path, saved)) {
						log = &saved;
					} else if (requested != ScriptSaves::kAuto || !log->count()) {
						warning("Telltale: no readable replay checkpoint");
						_system->displayMessageOnOSD(_("Could not load game."));
						if (requested.empty() || !game.menuEntry().count())
							continue;
						log = &game.menuEntry();
					}
				}
				const float through = rewind ? MAX(0.0f, log->duration() - 5.0f) : log->duration();
				Common::ScopedPtr<GameSession> restored(new GameSession());
				const uint32 before = getTotalPlayTime();
				mixer->pauseAll(true);
				const bool ok = display.restore(*restored, store, *log, through, error);
				mixer->pauseAll(false);
				if (!ok) {
					previous = -1;
					if (shouldQuit())
						return Common::kNoError;
					start += getTotalPlayTime() - before;
					warning("Telltale replay stopped: %s", error.detail.c_str());
					error.clear();
					continue;
				}
				saves.loaded.reset(restored.release());
			}
			if (saves.loaded) {
				voices.clear();
				timelineMixer.clear();
				if (!menuFiles.mount(*saves.loaded, error))
					return runtimeError(error);
				session.reset(saves.loaded.release());
				profile = session->scheduler().profileRevision();
				mouse = Common::Point(session->mouseX(), session->mouseY());
				if (!audit)
					_system->warpMouse(mouse.x, mouse.y);
				timeOrigin = session->history().duration();
				if (audit)
					audit->restored(timeOrigin);
				start = getTotalPlayTime();
				generation = 0;
				checkpoint = session->checkpointRevision();
				restoring = true;
				restart = true;
				break;
			}
			const bool left = event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP;
			const bool right = event.type == Common::EVENT_RBUTTONDOWN || event.type == Common::EVENT_RBUTTONUP;
			const bool pointer = left || right || event.type == Common::EVENT_MOUSEMOVE;
			const bool inCredits = hud.hasVisibleScene(scheduler, "ui_credits") ||
			                       hud.hasVisibleScene(scheduler, "ui_creditsText");
			if (pointer) {
				mouse = event.mouse;
				game.setMousePosition(mouse.x, mouse.y);
			}
			if (!inMenu && !inWorld && !inCredits) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return Common::kNoError;
				continue;
			}

			InputEvent input;
			input.x = CLIP(float(mouse.x) / kScreenWidth, 0.0f, 1.0f);
			input.y = CLIP(float(mouse.y - kActiveTop) / kActiveHeight, 0.0f, 1.0f);
			if (event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP) {
				if (event.kbdRepeat)
					continue;
				input.code = inputCode(event.kbd.keycode);
				input.phase = event.type == Common::EVENT_KEYUP;
			} else if (pointer) {
				moved = true;
				input.phase = event.type == Common::EVENT_LBUTTONUP || event.type == Common::EVENT_RBUTTONUP;
				if (scheduler.cursorHidden()) {
					// Examine hides the system cursor while its authored cursor is
					// positioned by mouse-move input. Its active input map still needs
					// the button events to close the view.
					const bool examineCursor = inWorld && !inMenu &&
					                          hud.hasVisibleScene(scheduler, "ui_examine");
					// The menu can hide the cursor on button-down. Always finish
					// that press so it cannot become a drag after Resume.
					if (left || right) {
						if (!examineCursor && (!input.phase || !scheduler.mouseButtonDown(right)))
							continue;
					} else if (!inWorld || inMenu) {
						continue;
					}
				} else if (hud.modal()) {
					input.agent = hud.pick(mouse.x, mouse.y);
				} else if (inMenu) {
					input.agent = menu.pick(mouse.x, mouse.y, &input.hiddenAgent);
				} else {
					input.agent = hud.pick(mouse.x, mouse.y);
					if (input.agent.empty())
						input.agent = inInventory ? inventory.pick(mouse.x, mouse.y) : world.pick(mouse.x, mouse.y);
					if (inInventory)
						input.hiddenAgent = inventory.hiddenItemAt(mouse.x, mouse.y);
					if (input.hiddenAgent.empty())
						input.hiddenAgent = hud.triggerAt(mouse.x, mouse.y);
				}
				if (!scheduler.cursorHidden() && input.agent != scheduler.rolloverAgent()) {
					if (!game.rollover(input.agent, error, input.hiddenAgent))
						return runtimeError(error);
					changed = true;
				}
				input.code = left ? 768 : right ? 769 : inWorld && !inMenu ? 784 : 0;
			}
			if (input.code) {
				if (!game.input(input, error) || (audit && !audit->receipt(input, game, error)))
					return runtimeError(error);
				changed = true;
			}
		}
		if (shouldQuit())
			break;
		if (restart)
			continue;
		const float now = audit ? audit->gameTime() : timeOrigin + (getTotalPlayTime() - start) * 0.001f;
		if (!game.tick(now, error))
			return shouldQuit() ? Common::kNoError : runtimeError(error);

		if (game.cursorWarped()) {
			mouse = Common::Point(game.mouseX(), game.mouseY());
			moved = true;
			if (!audit)
				_system->warpMouse(mouse.x, mouse.y);
		}
		if (scheduler.quitRequested())
			return Common::kNoError;
		if ((!game.manualSave().empty() || !game.replacedSave().empty()) && !menuFiles.apply(game)) {
			warning("Telltale: could not update the manual saves");
			_system->displayMessageOnOSD(_("Could not save game."));
			if (!menuFiles.mount(game, error))
				return runtimeError(error);
		}
		if (game.checkpointRevision() != checkpoint) {
			checkpoint = game.checkpointRevision();
			if (!saveCheckpoint(*getSaveFileManager(), checkpointName, game.checkpoint()))
				warning("Telltale replay checkpoint remains available only in memory");
		}
		if (scheduler.profileRevision() != profile) {
			profile = scheduler.profileRevision();
			if (!menuFiles.saveProfile(scheduler.profile()))
				warning("Telltale: could not persist player preferences");
		}
		if (game.generation() != generation) {
			// A new environment owns new scene indices and controller identities.
			generation = game.generation();
			voices.clear();
			menu = MenuView();
			world = WorldView();
			inventory = InventoryView();
			hud = HudView();
			inventoryScene = -1;
			inInventory = false;
			timelineMixer.clear();
			inWorld = false;
			activeWorld = -1;
			menuReady = false;
			hudReady = false;
			inMenu = false;
			previous = -1;
			fade = LegalFade();
		}
		if (!mixScene(mixer, voices, scheduler, error) || !timelineMixer.mix(store, scheduler, error))
			return runtimeError(error);
		if (scheduler.renderingDelayed() || (audit && !restoring && !audit->draw(scheduler.subtitleId()))) {
			if (audit) {
				if (!audit->advance(game, output.rawSurface(), error))
					return runtimeError(error);
				if (audit->done())
					return Common::kNoError;
			} else {
				_system->delayMillis(16);
			}
			continue;
		}

		uint scene = 0;
		while (scene < scheduler.scenes().size()) {
			const auto &entry = scheduler.scenes()[scene];
			if (entry.active && entry.name == "ui_menu")
				break;
			++scene;
		}
		if (scene < scheduler.scenes().size() && !menuReady) {
			if (!menu.load(store, scheduler, scene, error) || !hud.load(store, scheduler, error))
				return runtimeError(error);
			menuReady = true;
			hudReady = true;
			debug(1, "Telltale loaded menu materials and cursors");
		}
		const bool showMenu = scene < scheduler.scenes().size() && !scheduler.scenes()[scene].hidden;
		changed |= inMenu != showMenu;
		inMenu = showMenu;
		float elapsed;
		int level = 0;
		const bool legalCardActive = scheduler.choreTime("ui_legal", elapsed);
		if (legalCardActive) {
			if (fade.duration() == 0) {
				const SceneDefinition *legalScene = nullptr;
				for (const auto &entry : scheduler.scenes()) {
					if (entry.active && entry.name == "ui_legal")
						legalScene = &entry.definition;
				}
				if (!legalScene)
					return Common::Error(Common::kReadingFailed, "Missing active legal scene");
				LegalCard layers;
				if (!layers.load(store, *legalScene, error) || !fade.load(store, "ui_legal", error))
					return runtimeError(error);
				layers.draw(*card.surfacePtr());
				debug(1, "Telltale playing ui_legal for %.6f seconds", fade.duration());
			}
			level = (int)(255 * fade.brightness(elapsed) + 0.5f);
		}
		inWorld = false;
		// The last visible navigation scene covers any earlier one.
		for (uint i = scheduler.scenes().size(); !inMenu && i > 0;) {
			const auto &entry = scheduler.scenes()[--i];
			// SceneOpen also owns the legal card. Its dedicated presentation
			// above includes text and the original full-screen fade.
			if (!entry.active || !entry.world || entry.name == "ui_legal" || entry.hidden || entry.cameraStack.empty())
				continue;
			if (activeWorld != int(i)) {
#ifdef USE_OPENGL_SHADERS
				if (gl)
					gl->resetTextures();
#endif
				if (!world.load(store, scheduler, i, error) || !hud.load(store, scheduler, error))
					return runtimeError(error);
				activeWorld = i;
				hudReady = true;
				debug(1, "Telltale loaded world %s", entry.name.c_str());
			}
			inWorld = true;
			break;
		}
		inInventory = false;
		if (inWorld) {
			if (!world.draw(store, scheduler, *card.surfacePtr(), error, accelerator) ||
			    !hud.drawTitles(scheduler, *card.surfacePtr(), error))
				return runtimeError(error);
			for (uint i = 0; i < scheduler.scenes().size(); ++i) {
				const auto &entry = scheduler.scenes()[i];
				if (!entry.active || entry.hidden || entry.name != "ui_inventory")
					continue;
				if (inventoryScene != int(i)) {
					if (!inventory.load(store, scheduler, i, error))
						return runtimeError(error);
					inventoryScene = i;
				}
				if (!inventory.draw(scheduler, *card.surfacePtr(), error))
					return runtimeError(error);
				inInventory = true;
				break;
			}
			if (!hud.drawOverlay(scheduler, *card.surfacePtr(), error))
				return runtimeError(error);
			const float brightness = scheduler.overlayBrightness();
			fadeCard(card.rawSurface(), *output.surfacePtr(), int(255 * brightness + .5f));
			pointerVisible = !scheduler.cursorHidden();
			if (pointerVisible && menuReady) {
				if (const auto *props = scheduler.cursorProperties()) {
					if (!menu.drawItemCursor(store, *props, *output.surfacePtr(), mouse.x, mouse.y, error))
						return runtimeError(error);
				} else {
					menu.drawCursor(*output.surfacePtr(), mouse.x, mouse.y, scheduler.cursorActive());
				}
			}
			if (!display.present())
				return Common::kUnsupportedColorMode;
			previous = -1;
		} else if (inMenu) {
			// Idle effects continue after the blocking menu transition.
			const double frame = floor(double(scheduler.scenes()[scene].elapsed) * 30);
			changed |= animationRevision != scheduler.animationRevision() || frame != menuFrame;
			menuFrame = frame;
			if (changed && (!menu.draw(scheduler, *card.surfacePtr(), error) ||
			                !hud.drawMenu(scheduler, *card.surfacePtr(), error)))
				return runtimeError(error);
			animationRevision = scheduler.animationRevision();
			const bool showPointer = !scheduler.cursorHidden();
			if (showPointer && !pointerVisible) {
				Common::String under;
				const auto picked = hud.modal() ? hud.pick(mouse.x, mouse.y) : menu.pick(mouse.x, mouse.y, &under);
				if (!game.rollover(picked, error, under))
					return runtimeError(error);
				debug(1, "Telltale menu ready at %.3f", now);
			}
			level = int(255 * scheduler.overlayBrightness() + 0.5f);
			if (changed || moved || previous != level || pointerVisible != showPointer) {
				if (level == 255)
					output.surfacePtr()->copyRectToSurface(card.getPixels(), card.pitch, 0, 0, card.w, card.h);
				else
					fadeCard(card.rawSurface(), *output.surfacePtr(), level);
				if (showPointer)
					menu.drawCursor(*output.surfacePtr(), mouse.x, mouse.y, scheduler.cursorActive());
				if (!display.present())
					return Common::kUnsupportedColorMode;
			}
			pointerVisible = showPointer;
			previous = level;
		} else if (!legalCardActive && hud.hasVisibleScene(scheduler)) {
			if (!hudReady) {
				if (!hud.load(store, scheduler, error))
					return runtimeError(error);
				hudReady = true;
			}
			card.surfacePtr()->fillRect(Common::Rect(0, 0, card.w, card.h), format.RGBToColor(0, 0, 0));
			if (!hud.drawTitles(scheduler, *card.surfacePtr(), error) ||
			    !hud.drawOverlay(scheduler, *card.surfacePtr(), error))
				return runtimeError(error);
			fadeCard(card.rawSurface(), *output.surfacePtr(), int(255 * scheduler.overlayBrightness() + 0.5f));
			if (!display.present())
				return Common::kUnsupportedColorMode;
			pointerVisible = false;
			previous = -1;
		} else if (level != previous) {
			fadeCard(card.rawSurface(), *output.surfacePtr(), level);
			if (!display.present())
				return Common::kUnsupportedColorMode;
			debug(3, "Telltale presentation %.3f %d", now, level);
			previous = level;
			pointerVisible = false;
		}
		_system->updateScreen();
		restoring = false;
		if (audit) {
			const uint32 subtitle = inWorld && scheduler.overlayBrightness() > 0 ? hud.drawnSubtitle() : 0;
			if (!audit->advance(game, output.rawSurface(), error, subtitle))
				return runtimeError(error);
			if (audit->done())
				return Common::kNoError;
		} else {
			_system->delayMillis(inWorld ? 1 : 10);
		}
	}
	return Common::kNoError;
}

} // End of namespace Telltale
