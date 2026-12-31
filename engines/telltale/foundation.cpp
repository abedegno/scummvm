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


#include "common/config-manager.h"
#include "common/events.h"
#include "common/formats/json.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/system.h"

#include "engines/advancedDetector.h"
#include "telltale/build_admission.h"
#include "telltale/foundation.h"
#include "telltale/lua_chunk.h"
#include "telltale/resources.h"
#include "telltale/script_scheduler.h"
#include "telltale/script_vm.h"

#include <cfloat>

namespace Telltale {
namespace {

struct AuditPoll {
	explicit AuditPoll(bool pollEvents) : enabled(pollEvents) {}

	bool enabled;
	bool cancelled = false;
	bool polled = false;
	uint32 lastPoll = 0;

	static bool stop(void *opaque) {
		AuditPoll &poll = *static_cast<AuditPoll *>(opaque);
		if (!poll.enabled || poll.cancelled)
			return poll.cancelled;
		const uint32 now = g_system->getMillis();
		if (!poll.polled || now - poll.lastPoll >= 10) {
			poll.polled = true;
			poll.lastPoll = now;
			Common::EventManager *events = g_system->getEventManager();
			Common::Event event;
			events->pollEvent(event);
			poll.cancelled = events->shouldQuit() || events->shouldReturnToLauncher();
		}
		return poll.cancelled;
	}

	static bool hashProgress(void *opaque, int) {
		return !stop(opaque);
	}
};

Common::JSONValue *integer(int64 value) {
	return new Common::JSONValue(static_cast<long long>(value));
}

const char *statusName(ScriptStatus status) {
	switch (status) {
	case ScriptStatus::Complete: return "Complete";
	case ScriptStatus::Yielded: return "Yielded";
	case ScriptStatus::MissingDependency: return "MissingDependency";
	case ScriptStatus::BudgetExceeded: return "BudgetExceeded";
	case ScriptStatus::InvalidChunk: return "InvalidChunk";
	case ScriptStatus::RuntimeError: return "RuntimeError";
	case ScriptStatus::Cancelled: return "Cancelled";
	}
	return "Failed";
}

Common::JSONValue *diagnostic(const char *status, const Diagnostic &error) {
	Common::JSONObject value;
	value["status"] = new Common::JSONValue(status);
	value["code"] = new Common::JSONValue(error.code);
	value["resource"] = new Common::JSONValue(error.resource);
	value["detail"] = new Common::JSONValue(error.detail);
	value["prototype"] = integer(error.prototype);
	value["pc"] = integer(error.pc);
	return new Common::JSONValue(value);
}

bool fail(Diagnostic &error, const char *code, const Common::String &resource, const char *detail) {
	error.clear();
	error.code = code;
	error.resource = resource;
	error.detail = detail;
	return false;
}

bool inspectMember(ResourceStore &store, const Common::ArchiveMember &member, const Common::String &source,
                   Common::JSONObject &archive, Common::JSONObject &scripts, ByteBuffer &bootChunk,
                   AuditPoll &poll, Diagnostic &error) {
	const Common::String name = member.getName();
	if (AuditPoll::stop(&poll))
		return fail(error, "audit.cancelled", name, "Quit requested");
	Common::ScopedPtr<Common::SeekableReadStream> stream(member.createReadStream());
	if (!stream || stream->size() < 0)
		return fail(error, "audit.member", name, "Could not open member stream");
	const int64 size = stream->size();
	const Common::String md5 = Common::computeStreamMD5AsString(*stream, 0, AuditPoll::hashProgress, &poll);
	if (poll.cancelled)
		return fail(error, "audit.cancelled", name, "Quit requested");
	if (md5.empty() || stream->err() || stream->pos() != size)
		return fail(error, "audit.member", name, "Could not hash entire member");
	Common::JSONObject decoded;
	decoded["size"] = integer(size);
	decoded["md5"] = new Common::JSONValue(md5);
	archive[name] = new Common::JSONValue(decoded);

	if (!name.hasSuffixIgnoreCase(".lenc"))
		return true;
	Common::String stem = name;
	stem.chop(5);
	ByteBuffer chunk;
	Common::String provenance;
	bool valid = store.readScript(stem, chunk, provenance, error);
	Common::String plaintextMD5;
	if (valid) {
		Common::MemoryReadStream plaintext(chunk.data(), chunk.size());
		plaintextMD5 = Common::computeStreamMD5AsString(plaintext, 0, AuditPoll::hashProgress, &poll);
		if (poll.cancelled)
			return fail(error, "audit.cancelled", name, "Quit requested");
		valid = validateTomiChunk(chunk, name, error);
	}
	Common::JSONObject script;
	script["archive"] = new Common::JSONValue(source);
	script["encrypted_md5"] = new Common::JSONValue(md5);
	script["decrypted_md5"] = new Common::JSONValue(plaintextMD5);
	script["valid"] = new Common::JSONValue(valid);
	if (!valid)
		script["diagnostic"] = diagnostic("InvalidChunk", error);
	scripts[name] = new Common::JSONValue(script);
	if (valid && stem.equalsIgnoreCase("_boot"))
		bootChunk.swap(chunk);
	return valid;
}

bool inspectArchives(ResourceStore &store, Common::JSONObject &archives, Common::JSONObject &scripts,
                     ByteBuffer &bootChunk, AuditPoll &poll, Diagnostic &error) {
	for (uint i = 0; i < store.archiveCount(); ++i) {
		if (AuditPoll::stop(&poll))
			return fail(error, "audit.cancelled", "", "Quit requested");
		const Common::String &name = store.archiveName(i);
		Common::ArchiveMemberList members;
		store.listArchiveMembers(i, members);
		Common::JSONObject archive;
		bool ok = true;
		for (const auto &member : members) {
			if (!inspectMember(store, *member, name, archive, scripts, bootChunk, poll, error)) {
				ok = false;
				break;
			}
		}
		archives[name] = new Common::JSONValue(archive);
		if (!ok)
			return false;
	}
	return true;
}

void appendArchiveCheck(Common::JSONArray &checks, const Common::String &name, const Diagnostic &error) {
	Common::JSONObject entry;
	const bool failed = !error.code.empty();
	entry["name"] = new Common::JSONValue(name);
	entry["status"] = new Common::JSONValue(failed ? "Failed" : "Complete");
	if (!failed) {
		entry["error"] = new Common::JSONValue();
	} else {
		Common::JSONObject detail;
		detail["code"] = new Common::JSONValue(error.code);
		detail["resource"] = new Common::JSONValue(error.resource);
		detail["detail"] = new Common::JSONValue(error.detail);
		entry["error"] = new Common::JSONValue(detail);
	}
	checks.push_back(new Common::JSONValue(entry));
}

Common::Error audit(ResourceStore &store, const Common::FSNode *root, const Common::Path &reportPath,
		const ADGameDescription *description = nullptr) {
	const uint32 start = g_system->getMillis();
	Common::ScopedPtr<Common::SeekableWriteStream> output;
	if (!reportPath.empty())
		output.reset(Common::FSNode(reportPath).createExclusiveWriteStream());
	if (!output) {
		store.close();
		return Common::Error(Common::kWritingFailed, "Could not create a new foundation report");
	}

	AuditPoll poll{root != nullptr};
	Diagnostic error;
	Common::JSONObject sources, runtime, archives, scripts;
	Common::JSONArray archiveChecks;
	Common::Array<Diagnostic> archiveReadChecks;
	Common::JSONValue *boot = nullptr;
	bool expected = false;
	const char *gameId = description ? description->gameId : "tomi101";
	const ADGameDescription *selected = root && gameId ? findGameDescription(gameId) : nullptr;
	if (root && !selected) {
		fail(error, "unknown_game", gameId ? gameId : "", "Unsupported Telltale episode");
		boot = diagnostic("Failed", error);
	} else if (root && !store.openForGame(*root, *selected, ReadLimits(), error, AuditPoll::stop, &poll, &archiveReadChecks)) {
		boot = diagnostic(poll.cancelled ? "Cancelled" : "Failed", error);
	} else {
		ByteBuffer chunk;
		if (!inspectArchives(store, archives, scripts, chunk, poll, error)) {
			boot = diagnostic(poll.cancelled ? "Cancelled" : "Failed", error);
		} else if (chunk.empty()) {
			fail(error, "missing_resource", "_boot", "Diagnostic boot chunk is missing");
			boot = diagnostic("Failed", error);
		} else {
			ScriptVM vm;
			if (!vm.initialize(error)) {
				boot = diagnostic("Failed", error);
			} else {
				vm.setCancelPoll(AuditPoll::stop, &poll);
				const ScriptResult result = vm.runChunk(chunk, "_boot", 1000);
				boot = diagnostic(statusName(result.status), result.error);
				expected = result.status == ScriptStatus::MissingDependency && result.error.detail == "IsToolBuild";
			}
			vm.reset();
		}
	}
	if (selected && !archiveReadChecks.empty()) {
		// The build check verifies all file sizes and prefixes before reading any table.
		uint index = 0;
		for (const auto *entry = selected->filesDescriptions; entry->fileName; ++entry, ++index) {
			Common::JSONObject file;
			file["size"] = integer(entry->fileSize);
			file["prefix_md5"] = new Common::JSONValue(entry->md5);
			sources[entry->fileName] = new Common::JSONValue(file);
			if (index < archiveReadChecks.size())
				appendArchiveCheck(archiveChecks, Common::lastPathComponent(entry->fileName, '/'), archiveReadChecks[index]);
		}
	}
	store.close();

	runtime["version"] = new Common::JSONValue(ConfMan.get("versioninfo", Common::ConfigManager::kApplicationDomain));
	runtime["pointer_bits"] = integer(sizeof(void *) * 8);
#ifdef SCUMM_BIG_ENDIAN
	runtime["byte_order"] = new Common::JSONValue("big");
#else
	runtime["byte_order"] = new Common::JSONValue("little");
#endif
	Common::JSONObject report;
	report["schema_version"] = integer(1);
	report["complete"] = new Common::JSONValue(true);
	report["source"] = new Common::JSONValue(sources);
	report["runtime"] = new Common::JSONValue(runtime);
	report["archives"] = new Common::JSONValue(archives);
	report["archive_checks"] = new Common::JSONValue(archiveChecks);
	report["scripts"] = new Common::JSONValue(scripts);
	report["boot"] = boot;
	report["elapsed_ms"] = integer(g_system->getMillis() - start);
	report["cleanup"] = new Common::JSONValue("complete");

	const Common::String contents = Common::JSONValue(report).stringify();
	const uint32 written = output->write(contents.c_str(), contents.size());
	if (written != contents.size() || !output->flush() || output->err())
		return Common::Error(Common::kWritingFailed, "Could not write the foundation report");
	output->finalize();
	if (output->err())
		return Common::Error(Common::kWritingFailed, "Could not finish the foundation report");
	output.reset();
	if (!expected)
		return Common::Error(Common::kUnknownError, "Foundation audit did not reach the expected boot dependency");
	return Common::Error(Common::kNoError, "Foundation audit reached the expected boot dependency");
}

} // End of anonymous namespace

Common::Error runFoundation(const Common::FSNode &root, const Common::Path &reportPath,
		const ADGameDescription *description) {
	ResourceStore store;
	return audit(store, &root, reportPath, description);
}

Common::Error runSchedulerBoot(const Common::FSNode &root, const Common::Path &reportPath, bool system) {
	Common::ScopedPtr<Common::SeekableWriteStream> output(Common::FSNode(reportPath).createExclusiveWriteStream());
	if (!output)
		return Common::Error(Common::kWritingFailed, "Could not create scheduler boot report");

	ResourceStore store;
	ScriptScheduler scheduler;
	AuditPoll poll(true);
	ByteBuffer chunk;
	Common::String archive;
	uint32 task = 0;
	ScriptResult result{ScriptStatus::RuntimeError, {}};
	const char *entry = system ? "_system" : "_boot";
	if (store.open(root, ReadLimits(), result.error, AuditPoll::stop, &poll) &&
			store.readScript(entry, chunk, archive, result.error) && scheduler.initialize(result.error, system ? &store : nullptr)) {
		scheduler.setCancelPoll(AuditPoll::stop, &poll);
		result = scheduler.startChunk(chunk, entry, system ? 1000000 : 1000, task);
	} else if (poll.cancelled) {
		result.status = ScriptStatus::Cancelled;
	}

	Common::JSONObject report;
	report[system ? "system" : "boot"] = diagnostic(statusName(result.status), result.error);
	report["archive"] = new Common::JSONValue(archive);
	report["task_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(task));
	if (system) {
		Common::JSONArray scenes;
		for (const auto &registration : scheduler.scenes()) {
			Common::JSONObject scene;
			scene["name"] = new Common::JSONValue(registration.name);
			if (!registration.callback.empty())
				scene["callback"] = new Common::JSONValue(registration.callback);
			scenes.push_back(new Common::JSONValue(scene));
		}
		report["scenes"] = new Common::JSONValue(scenes);
		report["loading_callback"] = new Common::JSONValue(scheduler.loadingCallback());
		report["completed_imports"] = integer(scheduler.importedCount());
	}
	scheduler.reset();
	store.close();
	report["archives_after_close"] = integer(store.archiveCount());
	const Common::String contents = Common::JSONValue(report).stringify();
	const uint32 written = output->write(contents.c_str(), contents.size());
	output->finalize();
	if (written != contents.size() || output->err())
		return Common::Error(Common::kWritingFailed, "Could not write scheduler boot report");
	return Common::kNoError;
}

ScriptResult Internal::startProjectAfterSystem(ScriptScheduler &scheduler, const ScriptResult &system,
		const ByteBuffer &projectChunk, uint32 &projectTask) {
	projectTask = 0;
	if (system.status != ScriptStatus::Complete) {
		ScriptResult result{ScriptStatus::RuntimeError, {}};
		result.error.code = "project.not_started";
		result.error.resource = "_project";
		result.error.detail = "System phase did not complete";
		return result;
	}
	return scheduler.startChunk(projectChunk, "_project", 1000000, projectTask);
}

Common::Error runProjectPhase(const Common::FSNode &root, const Common::Path &reportPath) {
	Common::ScopedPtr<Common::SeekableWriteStream> output(Common::FSNode(reportPath).createExclusiveWriteStream());
	if (!output)
		return Common::Error(Common::kWritingFailed, "Could not create project phase report");

	ResourceStore store;
	ScriptScheduler scheduler;
	AuditPoll poll(true);
	ByteBuffer systemChunk, projectChunk;
	Common::String systemArchive, projectArchive;
	uint32 systemTask = 0, projectTask = 0;
	ScriptResult system{ScriptStatus::RuntimeError, {}};
	ScriptResult project{ScriptStatus::RuntimeError, {}};
	project.error.code = "project.not_started";
	project.error.resource = "_project";
	project.error.detail = "System phase did not complete";
	if (store.open(root, ReadLimits(), system.error, AuditPoll::stop, &poll) &&
			store.readScript("_system", systemChunk, systemArchive, system.error) &&
			scheduler.initialize(system.error, &store)) {
		scheduler.setCancelPoll(AuditPoll::stop, &poll);
		system = scheduler.startChunk(systemChunk, "_system", 1000000, systemTask);
		if (system.status == ScriptStatus::Complete) {
			if (store.readScript("_project", projectChunk, projectArchive, project.error))
				project = Internal::startProjectAfterSystem(scheduler, system, projectChunk, projectTask);
			else
				project.status = poll.cancelled ? ScriptStatus::Cancelled : ScriptStatus::RuntimeError;
		}
	} else if (poll.cancelled) {
		system.status = ScriptStatus::Cancelled;
	}

	Common::JSONObject report;
	report["system"] = diagnostic(statusName(system.status), system.error);
	report["project"] = diagnostic(statusName(project.status), project.error);
	report["system_archive"] = new Common::JSONValue(systemArchive);
	report["project_archive"] = new Common::JSONValue(projectArchive);
	report["project_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(projectTask));
	report["completed_imports"] = integer(scheduler.importedCount());
	scheduler.reset();
	store.close();
	report["archives_after_close"] = integer(store.archiveCount());
	const Common::String contents = Common::JSONValue(report).stringify();
	const uint32 written = output->write(contents.c_str(), contents.size());
	output->finalize();
	if (written != contents.size() || output->err())
		return Common::Error(Common::kWritingFailed, "Could not write project phase report");
	return Common::kNoError;
}

enum class QueuedBootStop {
	EntryCallbacks,
	LegalTick,
	LegalWait,
	LegalRemoval,
	MenuCallback
};

static Common::JSONArray sceneSnapshot(const ScriptScheduler &scheduler, uint start = 0) {
	Common::JSONArray scenes;
	for (uint i = start; i < scheduler.scenes().size(); ++i) {
		const auto &registration = scheduler.scenes()[i];
		Common::JSONObject scene;
		scene["name"] = new Common::JSONValue(registration.name);
		scene["active"] = new Common::JSONValue(registration.active);
		scene["hidden"] = new Common::JSONValue(registration.hidden);
		if (!registration.callback.empty())
			scene["callback"] = new Common::JSONValue(registration.callback);
		scenes.push_back(new Common::JSONValue(scene));
	}
	return scenes;
}

static void skipMenuCallback(Common::JSONObject &probe, const char *code, const char *detail) {
	Diagnostic error;
	error.code = code;
	error.resource = "ui_menu";
	error.detail = detail;
	probe["skip"] = diagnostic("Skipped", error);
}

static void probeMenuCallback(ScriptScheduler &scheduler, Common::JSONObject &probe) {
	const ScriptScheduler::SceneRegistration *menu = nullptr;
	for (const auto &scene : scheduler.scenes()) {
		if (scene.name != "ui_menu")
			continue;
		if (menu) {
			skipMenuCallback(probe, "menu.registration", "Multiple ui_menu registrations");
			return;
		}
		menu = &scene;
	}
	if (!menu || menu->active || menu->callback != "Menu_Init") {
		skipMenuCallback(probe, "menu.registration", "Expected inactive ui_menu registered with Menu_Init");
		return;
	}

	const Common::String scene = menu->name;
	const Common::String callback = menu->callback;
	probe["scene"] = new Common::JSONValue(scene);
	probe["name"] = new Common::JSONValue(callback);
	Diagnostic error;
	const bool activated = scheduler.activateScene(scene, error);
	probe["activation"] = diagnostic(activated ? "Complete" : "Failed", error);
	if (!activated)
		return;

	probe["scenes_after_activation"] = new Common::JSONValue(sceneSnapshot(scheduler));
	uint32 callbackTask = 0;
	const ScriptResult result = scheduler.startGlobal(callback, 1000000, callbackTask);
	probe["callback"] = diagnostic(statusName(result.status), result.error);
	probe["callback_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
	probe["scenes_after_callback"] = new Common::JSONValue(sceneSnapshot(scheduler));
}

static Common::Error runQueuedBootWithStore(ResourceStore &store, const Common::Path &reportPath,
		AuditPoll &poll, bool admitted, const Diagnostic &admissionError, const Common::String *authored,
		QueuedBootStop stop = QueuedBootStop::EntryCallbacks) {
	Common::ScopedPtr<Common::SeekableWriteStream> output(Common::FSNode(reportPath).createExclusiveWriteStream());
	if (!output)
		return Common::Error(Common::kWritingFailed, "Could not create queued boot report");

	ScriptScheduler scheduler;
	Common::JSONArray phases;
	Common::String queuedEntry;
	bool continueBoot = admitted;
	for (uint phaseIndex = 0; continueBoot && phaseIndex < 3; ++phaseIndex) {
		const Common::String entryName = phaseIndex == 0 ? "_project" : phaseIndex == 1 ? "_boot" : queuedEntry;
		Common::String systemArchive, entryArchive;
		uint32 systemTask = 0, entryTask = 0, callbackTask = 0, openedCallbackTask = 0, legalTask = 0;
		ScriptResult system{ScriptStatus::RuntimeError, {}};
		ScriptResult entry{ScriptStatus::RuntimeError, {}};
		entry.error.code = "boot.not_started";
		entry.error.resource = entryName;
		entry.error.detail = "System phase did not complete";
		Common::JSONArray activations, callbacks, requests, sceneOpenRequests, sceneOpenResults, openedCallbacks;
		Common::Array<uint32> openedCallbackTasks;
		Common::JSONObject postTick;
		Common::JSONObject waitTick;
		Common::JSONObject waitSkip;
		Common::JSONObject removeReport;
		Common::JSONObject menuProbe;
		const bool probeMenu = stop == QueuedBootStop::MenuCallback && phaseIndex == 2;
		bool ticked = false;
		bool waitTicked = false;
		bool waitSkipped = false;
		bool removeReported = false;
		ScriptStatus legalStatus = ScriptStatus::RuntimeError;
		bool callbacksSucceeded = false;
		auto runScript = [&](const Common::String &name, uint authoredIndex, Common::String &archive,
				ScriptResult &result, uint32 &task) {
			if (authored) {
				archive = store.archiveName(0);
				result = scheduler.startAuthored(authored[authoredIndex], name, 1000000, task);
				return;
			}
			ByteBuffer chunk;
			if (store.readScript(name, chunk, archive, result.error))
				result = scheduler.startChunk(chunk, name, 1000000, task);
			else
				result.status = poll.cancelled ? ScriptStatus::Cancelled : ScriptStatus::RuntimeError;
		};
		if (scheduler.initialize(system.error, &store)) {
			scheduler.setCancelPoll(AuditPoll::stop, &poll);
			runScript("_system", 0, systemArchive, system, systemTask);
			if (system.status == ScriptStatus::Complete) {
				runScript(entryName, phaseIndex + 1, entryArchive, entry, entryTask);
				if (entry.status == ScriptStatus::Complete) {
					const uint originalSceneCount = scheduler.scenes().size();
					bool opensSucceeded = true;
					for (uint requestIndex = 0; requestIndex < scheduler.sceneOpenRequests().size(); ++requestIndex) {
						const auto &request = scheduler.sceneOpenRequests()[requestIndex];
						Diagnostic openError;
						const bool succeeded = scheduler.realizeSceneOpen(requestIndex, openError);
						Common::JSONObject opened;
						opened["scene"] = new Common::JSONValue(request.scene);
						opened["callback"] = new Common::JSONValue(request.callback);
						opened["succeeded"] = new Common::JSONValue(succeeded);
						opened["diagnostic"] = diagnostic(succeeded ? "Complete" : "Failed", openError);
						sceneOpenResults.push_back(new Common::JSONValue(opened));
						if (!succeeded) {
							opensSucceeded = false;
							break;
						}
					}
					if (opensSucceeded) {
						callbacksSucceeded = Internal::dispatchEntryCallbacks(scheduler, entry, activations,
								callbacks, callbackTask, originalSceneCount);
						if (callbacksSucceeded) {
							for (const auto &request : scheduler.sceneOpenRequests()) {
								const ScriptResult result = scheduler.startGlobal(request.callback, 1000000, openedCallbackTask);
								if (request.callback == "Legal" && (!probeMenu || request.scene == "ui_legal")) {
									legalTask = openedCallbackTask;
									legalStatus = result.status;
								}
								Common::JSONObject callback;
								callback["scene"] = new Common::JSONValue(request.scene);
								callback["name"] = new Common::JSONValue(request.callback);
								callback["result"] = diagnostic(statusName(result.status), result.error);
								callback["running_at_stop"] = new Common::JSONValue(scheduler.isRunning(openedCallbackTask));
								openedCallbacks.push_back(new Common::JSONValue(callback));
								openedCallbackTasks.push_back(openedCallbackTask);
								if (result.status != ScriptStatus::Complete && result.status != ScriptStatus::Yielded) {
									callbacksSucceeded = false;
									break;
								}
							}
						}
						if (stop >= QueuedBootStop::LegalTick && phaseIndex == 2 && callbacksSucceeded &&
								legalStatus == ScriptStatus::Yielded && scheduler.isRunning(legalTask)) {
							const uint sceneCountBeforeTicks = scheduler.scenes().size();
							const ScriptResult tick = scheduler.dispatch(1.0f / 60.0f, 1000000);
							auto refreshRunning = [](Common::JSONArray &entries, uint index, bool running) {
								Common::JSONValue *previous = entries[index];
								Common::JSONObject updated;
								updated["scene"] = new Common::JSONValue(previous->child("scene")->asString());
								updated["name"] = new Common::JSONValue(previous->child("name")->asString());
								updated["result"] = new Common::JSONValue(*previous->child("result"));
								updated["running_at_stop"] = new Common::JSONValue(running);
								entries[index] = new Common::JSONValue(updated);
								delete previous;
							};
							if (!callbacks.empty())
								refreshRunning(callbacks, callbacks.size() - 1, scheduler.isRunning(callbackTask));
							for (uint i = 0; i < openedCallbackTasks.size(); ++i)
								refreshRunning(openedCallbacks, i, scheduler.isRunning(openedCallbackTasks[i]));
							postTick["game_time_seconds"] = new Common::JSONValue(double(1.0f / 60.0f));
							postTick["result"] = diagnostic(statusName(tick.status), tick.error);
							postTick["subtitle_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
							postTick["legal_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(legalTask));
							ticked = true;
							if (tick.status == ScriptStatus::RuntimeError || tick.status == ScriptStatus::Cancelled)
								callbacksSucceeded = false;
							if (stop >= QueuedBootStop::LegalWait && tick.status == ScriptStatus::Yielded) {
								float legalDeadline = 0;
								const bool hasDeadline = scheduler.taskDeadline(legalTask, legalDeadline);
								if (!hasDeadline || !(legalDeadline > 1.0f / 60.0f &&
										legalDeadline < FLT_MAX - .001f)) {
									waitSkip["code"] = new Common::JSONValue("scheduler.deadline_unavailable");
									waitSkip["detail"] = new Common::JSONValue("Legal has no future finite task deadline after first tick");
									waitSkipped = true;
								} else {
									const float gameTime = legalDeadline + .001f;
									const ScriptResult completion = scheduler.dispatch(gameTime, 1000000);
									if (!callbacks.empty())
										refreshRunning(callbacks, callbacks.size() - 1, scheduler.isRunning(callbackTask));
									for (uint i = 0; i < openedCallbackTasks.size(); ++i)
										refreshRunning(openedCallbacks, i, scheduler.isRunning(openedCallbackTasks[i]));
									waitTick["legal_deadline_seconds"] = new Common::JSONValue(double(legalDeadline));
									waitTick["game_time_seconds"] = new Common::JSONValue(double(gameTime));
									waitTick["result"] = diagnostic(statusName(completion.status), completion.error);
									waitTick["subtitle_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
									waitTick["legal_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(legalTask));
									waitTicked = true;
									if (stop >= QueuedBootStop::LegalRemoval &&
											(!probeMenu || (completion.status == ScriptStatus::Complete && !scheduler.isRunning(legalTask)))) {
										bool legalRemovalRequested = false;
										Common::JSONArray pending;
										for (const auto &name : scheduler.sceneRemoveRequests()) {
											pending.push_back(new Common::JSONValue(name));
											legalRemovalRequested |= name == "ui_legal";
										}
										removeReport["pending_requests"] = new Common::JSONValue(pending);
										removeReport["scenes_before_apply"] = new Common::JSONValue(sceneSnapshot(scheduler));
										removeReport["new_registrations"] = new Common::JSONValue(sceneSnapshot(scheduler, sceneCountBeforeTicks));
										removeReport["callback_result"] = diagnostic(statusName(completion.status), completion.error);
										Diagnostic applyError;
										const bool applied = scheduler.applySceneRemovals(applyError);
										removeReport["apply_succeeded"] = new Common::JSONValue(applied);
										removeReport["apply_diagnostic"] = diagnostic(applied ? "Complete" : "Failed", applyError);
										removeReport["scenes_after_apply"] = new Common::JSONValue(sceneSnapshot(scheduler));
										Common::JSONArray pendingAfter;
										for (const auto &name : scheduler.sceneRemoveRequests())
											pendingAfter.push_back(new Common::JSONValue(name));
										removeReport["pending_requests_after_apply"] = new Common::JSONValue(pendingAfter);
										removeReported = true;
										if (probeMenu) {
											if (!legalRemovalRequested)
												skipMenuCallback(menuProbe, "menu.legal_removal_missing", "Legal did not queue ui_legal for removal");
											else if (!applied)
												skipMenuCallback(menuProbe, "menu.legal_removal_failed", "Could not apply the queued Legal scene removal");
											else
												probeMenuCallback(scheduler, menuProbe);
										}
									}
									if (completion.status == ScriptStatus::RuntimeError || completion.status == ScriptStatus::Cancelled)
										callbacksSucceeded = false;
								}
							}
						}
					}
				}
			}
		} else if (poll.cancelled) {
			system.status = ScriptStatus::Cancelled;
		}
		for (const Common::String &request : scheduler.scriptRequests())
			requests.push_back(new Common::JSONValue(request));
		for (const auto &request : scheduler.sceneOpenRequests()) {
			Common::JSONObject opened;
			opened["scene"] = new Common::JSONValue(request.scene);
			opened["callback"] = new Common::JSONValue(request.callback);
			sceneOpenRequests.push_back(new Common::JSONValue(opened));
		}
		// The request belongs to this environment; copy it before initialize() resets the scheduler.
		if (phaseIndex == 1 && !scheduler.scriptRequests().empty())
			queuedEntry = scheduler.scriptRequests()[0];
		Common::JSONObject phase;
		phase["name"] = new Common::JSONValue(entryName);
		phase["system"] = diagnostic(statusName(system.status), system.error);
		phase["entry"] = diagnostic(statusName(entry.status), entry.error);
		phase["system_archive"] = new Common::JSONValue(systemArchive);
		phase["entry_archive"] = new Common::JSONValue(entryArchive);
		phase["activations"] = new Common::JSONValue(activations);
		phase["callbacks"] = new Common::JSONValue(callbacks);
		phase["queued_requests"] = new Common::JSONValue(requests);
		phase["scene_open_requests"] = new Common::JSONValue(sceneOpenRequests);
		phase["scene_open_results"] = new Common::JSONValue(sceneOpenResults);
		phase["opened_callbacks"] = new Common::JSONValue(openedCallbacks);
		phase["completed_imports"] = integer(scheduler.importedCount());
		phase["system_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(systemTask));
		phase["entry_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(entryTask));
		phase["callback_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
		phase["opened_callback_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(openedCallbackTask));
		phase["callbacks_succeeded"] = new Common::JSONValue(callbacksSucceeded);
		if (ticked)
			phase["post_legal_tick"] = new Common::JSONValue(postTick);
		if (waitTicked)
			phase["post_chore_wait_tick"] = new Common::JSONValue(waitTick);
		if (waitSkipped)
			phase["post_chore_wait_skip"] = new Common::JSONValue(waitSkip);
		if (removeReported)
			phase["post_scene_remove"] = new Common::JSONValue(removeReport);
		if (probeMenu) {
			if (menuProbe.empty())
				skipMenuCallback(menuProbe, "menu.legal_incomplete", "The bounded Legal continuation did not complete");
			phase["menu_callback_probe"] = new Common::JSONValue(menuProbe);
		}
		phases.push_back(new Common::JSONValue(phase));
		continueBoot = system.status == ScriptStatus::Complete && entry.status == ScriptStatus::Complete && callbacksSucceeded;
		if (phaseIndex == 1)
			continueBoot = continueBoot && !queuedEntry.empty();
		// The first two native Subtitle_Init calls have no observed exit before the next environment.
		// Resetting here deliberately does not resume or finish a yielded callback.
		scheduler.reset();
	}
	scheduler.reset();
	store.close();
	Common::JSONObject report;
	report["admission"] = diagnostic(admitted ? "Complete" : poll.cancelled ? "Cancelled" : "Failed", admissionError);
	report["phases"] = new Common::JSONValue(phases);
	report["queued_entry"] = new Common::JSONValue(queuedEntry);
	report["archives_after_close"] = integer(store.archiveCount());
	const Common::String contents = Common::JSONValue(report).stringify();
	const uint32 written = output->write(contents.c_str(), contents.size());
	output->finalize();
	if (written != contents.size() || output->err())
		return Common::Error(Common::kWritingFailed, "Could not write queued boot report");
	return Common::kNoError;
}

Common::Error runQueuedBoot(const Common::FSNode &root, const Common::Path &reportPath) {
	ResourceStore store;
	AuditPoll poll(true);
	Diagnostic admissionError;
	const bool admitted = store.open(root, ReadLimits(), admissionError, AuditPoll::stop, &poll);
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, nullptr);
}

Common::Error runLegalPostYield(const Common::FSNode &root, const Common::Path &reportPath) {
	ResourceStore store;
	AuditPoll poll(true);
	Diagnostic admissionError;
	const bool admitted = store.open(root, ReadLimits(), admissionError, AuditPoll::stop, &poll);
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, nullptr, QueuedBootStop::LegalTick);
}

Common::Error runLegalChoreWait(const Common::FSNode &root, const Common::Path &reportPath) {
	ResourceStore store;
	AuditPoll poll(true);
	Diagnostic admissionError;
	const bool admitted = store.open(root, ReadLimits(), admissionError, AuditPoll::stop, &poll);
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, nullptr, QueuedBootStop::LegalWait);
}

Common::Error runLegalAfterRemove(const Common::FSNode &root, const Common::Path &reportPath) {
	ResourceStore store;
	AuditPoll poll(true);
	Diagnostic admissionError;
	const bool admitted = store.open(root, ReadLimits(), admissionError, AuditPoll::stop, &poll);
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, nullptr, QueuedBootStop::LegalRemoval);
}

Common::Error runMenuCallback(const Common::FSNode &root, const Common::Path &reportPath) {
	ResourceStore store;
	AuditPoll poll(true);
	Diagnostic admissionError;
	const bool admitted = store.open(root, ReadLimits(), admissionError, AuditPoll::stop, &poll);
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, nullptr, QueuedBootStop::MenuCallback);
}

Common::Error Internal::runQueuedBootAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]) {
	AuditPoll poll(false);
	Diagnostic admissionError;
	const bool admitted = store.archiveCount() != 0;
	if (!admitted) {
		admissionError.code = "missing_archive";
		admissionError.detail = "Authored fixture store is empty";
	}
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, authored);
}

Common::Error Internal::runLegalPostYieldAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]) {
	AuditPoll poll(false);
	Diagnostic admissionError;
	const bool admitted = store.archiveCount() != 0;
	if (!admitted) {
		admissionError.code = "missing_archive";
		admissionError.detail = "Authored fixture store is empty";
	}
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, authored, QueuedBootStop::LegalTick);
}

Common::Error Internal::runLegalChoreWaitAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]) {
	AuditPoll poll(false);
	Diagnostic admissionError;
	const bool admitted = store.archiveCount() != 0;
	if (!admitted) {
		admissionError.code = "missing_archive";
		admissionError.detail = "Authored fixture store is empty";
	}
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, authored, QueuedBootStop::LegalWait);
}

Common::Error Internal::runLegalAfterRemoveAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]) {
	AuditPoll poll(false);
	Diagnostic admissionError;
	const bool admitted = store.archiveCount() != 0;
	if (!admitted) {
		admissionError.code = "missing_archive";
		admissionError.detail = "Authored fixture store is empty";
	}
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, authored, QueuedBootStop::LegalRemoval);
}

Common::Error Internal::runMenuCallbackAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]) {
	AuditPoll poll(false);
	Diagnostic admissionError;
	const bool admitted = store.archiveCount() != 0;
	if (!admitted) {
		admissionError.code = "missing_archive";
		admissionError.detail = "Authored fixture store is empty";
	}
	return runQueuedBootWithStore(store, reportPath, poll, admitted, admissionError, authored, QueuedBootStop::MenuCallback);
}

Common::Error runFirstSceneCallback(const Common::FSNode &root, const Common::Path &reportPath) {
	Common::ScopedPtr<Common::SeekableWriteStream> output(Common::FSNode(reportPath).createExclusiveWriteStream());
	if (!output)
		return Common::Error(Common::kWritingFailed, "Could not create first callback report");

	ResourceStore store;
	ScriptScheduler scheduler;
	AuditPoll poll(true);
	ByteBuffer chunk;
	Common::String archive;
	uint32 rootTask = 0;
	uint32 callbackTask = 0;
	ScriptResult system{ScriptStatus::RuntimeError, {}};
	ScriptResult callback{ScriptStatus::RuntimeError, {}};
	callback.error.code = "callback.not_started";
	callback.error.resource = "LogicInit";
	callback.error.detail = "System root did not complete";
	if (store.open(root, ReadLimits(), system.error, AuditPoll::stop, &poll) &&
			store.readScript("_system", chunk, archive, system.error) &&
			scheduler.initialize(system.error, &store)) {
		scheduler.setCancelPoll(AuditPoll::stop, &poll);
		system = scheduler.startChunk(chunk, "_system", 1000000, rootTask);
	} else if (poll.cancelled) {
		system.status = ScriptStatus::Cancelled;
	}

	auto sceneSnapshot = [&scheduler]() {
		Common::JSONArray scenes;
		for (const auto &registration : scheduler.scenes()) {
			Common::JSONObject scene;
			scene["name"] = new Common::JSONValue(registration.name);
			if (!registration.callback.empty())
				scene["callback"] = new Common::JSONValue(registration.callback);
			scene["active"] = new Common::JSONValue(registration.active);
			scenes.push_back(new Common::JSONValue(scene));
		}
		return scenes;
	};
	const Common::JSONArray beforeActivation = sceneSnapshot();
	Diagnostic activationError;
	const bool activated = system.status == ScriptStatus::Complete &&
			scheduler.activateScene("logic", activationError);
	const Common::JSONArray afterActivation = sceneSnapshot();
	if (activated)
		callback = scheduler.startGlobal("LogicInit", 1000000, callbackTask);

	Common::JSONObject activation;
	activation["scene"] = new Common::JSONValue("logic");
	activation["succeeded"] = new Common::JSONValue(activated);
	Common::JSONObject report;
	report["system"] = diagnostic(statusName(system.status), system.error);
	report["archive"] = new Common::JSONValue(archive);
	report["completed_imports"] = integer(scheduler.importedCount());
	report["scenes_before_activation"] = new Common::JSONValue(beforeActivation);
	report["activation"] = new Common::JSONValue(activation);
	report["scenes_after_activation"] = new Common::JSONValue(afterActivation);
	report["callback"] = diagnostic(statusName(callback.status), callback.error);
	report["selected_game_logic_agent"] = new Common::JSONValue(scheduler.selectedGameLogicAgent());
	report["root_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(rootTask));
	report["callback_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
	scheduler.reset();
	store.close();
	report["archives_after_close"] = integer(store.archiveCount());
	const Common::String contents = Common::JSONValue(report).stringify();
	const uint32 written = output->write(contents.c_str(), contents.size());
	output->finalize();
	if (written != contents.size() || output->err())
		return Common::Error(Common::kWritingFailed, "Could not write first callback report");
	return Common::kNoError;
}

Common::Error runStartupCallbacks(const Common::FSNode &root, const Common::Path &reportPath, uint32 maxTicks) {
	Common::ScopedPtr<Common::SeekableWriteStream> output(Common::FSNode(reportPath).createExclusiveWriteStream());
	if (!output)
		return Common::Error(Common::kWritingFailed, "Could not create startup callbacks report");

	ResourceStore store;
	ScriptScheduler scheduler;
	AuditPoll poll(true);
	ByteBuffer chunk;
	Common::String archive;
	uint32 rootTask = 0;
	uint32 callbackTask = 0;
	ScriptResult system{ScriptStatus::RuntimeError, {}};
	if (store.open(root, ReadLimits(), system.error, AuditPoll::stop, &poll) &&
			store.readScript("_system", chunk, archive, system.error) &&
			scheduler.initialize(system.error, &store)) {
		scheduler.setCancelPoll(AuditPoll::stop, &poll);
		system = scheduler.startChunk(chunk, "_system", 1000000, rootTask);
	} else if (poll.cancelled) {
		system.status = ScriptStatus::Cancelled;
	}

	auto sceneSnapshot = [&scheduler]() {
		Common::JSONArray scenes;
		for (const auto &registration : scheduler.scenes()) {
			Common::JSONObject scene;
			scene["name"] = new Common::JSONValue(registration.name);
			if (!registration.callback.empty())
				scene["callback"] = new Common::JSONValue(registration.callback);
			scene["active"] = new Common::JSONValue(registration.active);
			scenes.push_back(new Common::JSONValue(scene));
		}
		return scenes;
	};
	const Common::JSONArray beforeActivation = sceneSnapshot();
	Common::JSONArray activations;
	Common::JSONArray callbacks;
	bool activated = system.status == ScriptStatus::Complete;
	if (activated) {
		for (const auto &registration : scheduler.scenes()) {
			Diagnostic error;
			const bool succeeded = scheduler.activateScene(registration.name, error);
			Common::JSONObject activation;
			activation["scene"] = new Common::JSONValue(registration.name);
			activation["succeeded"] = new Common::JSONValue(succeeded);
			activation["diagnostic"] = diagnostic(succeeded ? "Complete" : "Failed", error);
			activations.push_back(new Common::JSONValue(activation));
			if (!succeeded) {
				activated = false;
				break;
			}
		}
	}
	const Common::JSONArray afterActivation = sceneSnapshot();
	if (activated)
		Internal::dispatchStartupCallbacks(scheduler, callbacks, callbackTask);
	ScriptResult postYield{ScriptStatus::Complete, {}};
	Common::JSONArray deferredTicks;
	const bool ticked = maxTicks > 1 ?
		Internal::dispatchStartupTicks(scheduler, callbackTask, maxTicks, deferredTicks, postYield) != 0 :
		Internal::dispatchOneStartupTick(scheduler, callbackTask, postYield);
	Common::JSONObject report;
	report["system"] = diagnostic(statusName(system.status), system.error);
	report["archive"] = new Common::JSONValue(archive);
	report["completed_imports"] = integer(scheduler.importedCount());
	report["scenes_before_activation"] = new Common::JSONValue(beforeActivation);
	report["activations"] = new Common::JSONValue(activations);
	report["scenes_after_activation"] = new Common::JSONValue(afterActivation);
	report["callbacks"] = new Common::JSONValue(callbacks);
	if (ticked)
		report["post_yield_dispatch"] = diagnostic(statusName(postYield.status), postYield.error);
	if (maxTicks > 1)
		report["deferred_dispatches"] = new Common::JSONValue(deferredTicks);
	report["selected_game_logic_agent"] = new Common::JSONValue(scheduler.selectedGameLogicAgent());
	report["root_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(rootTask));
	report["callback_running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
	scheduler.reset();
	store.close();
	report["archives_after_close"] = integer(store.archiveCount());
	const Common::String contents = Common::JSONValue(report).stringify();
	const uint32 written = output->write(contents.c_str(), contents.size());
	output->finalize();
	if (written != contents.size() || output->err())
		return Common::Error(Common::kWritingFailed, "Could not write startup callbacks report");
	return Common::kNoError;
}

void Internal::dispatchStartupCallbacks(ScriptScheduler &scheduler, Common::JSONArray &callbacks, uint32 &callbackTask,
		uint callbackSceneLimit) {
	struct Entry {
		Common::String scene;
		Common::String callback;
	};
	Common::Array<Entry> startup;
	const auto &scenes = scheduler.scenes();
	for (uint i = 0; i < MIN(callbackSceneLimit, scenes.size()); ++i) {
		const auto &registration = scenes[i];
		if (!registration.callback.empty())
			startup.push_back({registration.name, registration.callback});
	}
	for (const Entry &entry : startup) {
		callbackTask = 0;
		const ScriptResult result = scheduler.startGlobal(entry.callback, 1000000, callbackTask);
		Common::JSONObject callback;
		callback["scene"] = new Common::JSONValue(entry.scene);
		callback["name"] = new Common::JSONValue(entry.callback);
		callback["result"] = diagnostic(statusName(result.status), result.error);
		callback["running_at_stop"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
		callbacks.push_back(new Common::JSONValue(callback));
		if (result.status != ScriptStatus::Complete)
			break;
	}
}

bool Internal::dispatchEntryCallbacks(ScriptScheduler &scheduler, const ScriptResult &entry,
		Common::JSONArray &activations, Common::JSONArray &callbacks, uint32 &callbackTask,
		uint callbackSceneLimit) {
	callbackTask = 0;
	if (entry.status != ScriptStatus::Complete)
		return false;
	for (const auto &registration : scheduler.scenes()) {
		Diagnostic error;
		const bool succeeded = scheduler.activateScene(registration.name, error);
		Common::JSONObject activation;
		activation["scene"] = new Common::JSONValue(registration.name);
		activation["succeeded"] = new Common::JSONValue(succeeded);
		activation["diagnostic"] = diagnostic(succeeded ? "Complete" : "Failed", error);
		activations.push_back(new Common::JSONValue(activation));
		if (!succeeded)
			return false;
	}
	dispatchStartupCallbacks(scheduler, callbacks, callbackTask, callbackSceneLimit);
	return callbacks.empty() || callbacks.back()->child("result")->child("status")->asString() == "Complete" ||
			callbacks.back()->child("result")->child("status")->asString() == "Yielded";
}

bool Internal::dispatchOneStartupTick(ScriptScheduler &scheduler, uint32 callbackTask, ScriptResult &result) {
	if (!scheduler.isRunning(callbackTask))
		return false;
	result = scheduler.dispatch(1.0f / 60.0f, 1000000);
	return true;
}

uint32 Internal::dispatchStartupTicks(ScriptScheduler &scheduler, uint32 callbackTask, uint32 maxTicks,
		Common::JSONArray &ticks, ScriptResult &first) {
	ticks.clear();
	if (!maxTicks || !dispatchOneStartupTick(scheduler, callbackTask, first))
		return 0;
	const uint32 limit = MIN(maxTicks, 60U);
	ScriptResult current = first;
	for (uint32 tick = 1; tick <= limit; ++tick) {
		if (tick > 1)
			current = scheduler.dispatch(float(tick) / 60.0f, 1000000);
		Common::JSONObject entry;
		entry["tick"] = integer(tick);
		entry["game_time_seconds"] = new Common::JSONValue(double(float(tick) / 60.0f));
		entry["result"] = diagnostic(statusName(current.status), current.error);
		entry["callback_running_after"] = new Common::JSONValue(scheduler.isRunning(callbackTask));
		ticks.push_back(new Common::JSONValue(entry));
		if (current.status != ScriptStatus::Yielded)
			break;
	}
	return ticks.size();
}

Common::Error Internal::auditMounted(ResourceStore &store, const Common::Path &reportPath) {
	return audit(store, nullptr, reportPath);
}

} // End of namespace Telltale
