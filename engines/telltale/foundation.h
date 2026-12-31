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


#ifndef TELLTALE_FOUNDATION_H
#define TELLTALE_FOUNDATION_H

#include "common/error.h"
#include "common/formats/json.h"
#include "telltale/diagnostic.h"

namespace Common {
class FSNode;
class Path;
}

struct ADGameDescription;

namespace Telltale {

class ScriptScheduler;
struct ScriptResult;

Common::Error runFoundation(const Common::FSNode &root, const Common::Path &reportPath,
		const ADGameDescription *description = nullptr);

Common::Error runSchedulerBoot(const Common::FSNode &root, const Common::Path &reportPath, bool system = false);
Common::Error runProjectPhase(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runQueuedBoot(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runLegalPostYield(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runLegalChoreWait(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runLegalAfterRemove(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runMenuCallback(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runFirstSceneCallback(const Common::FSNode &root, const Common::Path &reportPath);
Common::Error runStartupCallbacks(const Common::FSNode &root, const Common::Path &reportPath, uint32 maxTicks = 1);

class ResourceStore;

namespace Internal {

// Starts the original project chunk only after its system chunk completed in this scheduler.
ScriptResult startProjectAfterSystem(ScriptScheduler &scheduler, const ScriptResult &system,
		const ByteBuffer &projectChunk, uint32 &projectTask);

// Dispatches only callbacks registered before this pass begins.
void dispatchStartupCallbacks(ScriptScheduler &scheduler, Common::JSONArray &callbacks, uint32 &callbackTask,
		uint callbackSceneLimit = 0xffffffffU);

// Dispatches scene activation and startup callbacks only after an entry completes.
// A yielded callback may remain running when the next boot environment begins.
bool dispatchEntryCallbacks(ScriptScheduler &scheduler, const ScriptResult &entry,
		Common::JSONArray &activations, Common::JSONArray &callbacks, uint32 &callbackTask,
		uint callbackSceneLimit = 0xffffffffU);

// One bounded diagnostic tick after a yielded startup callback; false when none is running.
bool dispatchOneStartupTick(ScriptScheduler &scheduler, uint32 callbackTask, ScriptResult &result);

// Bounded diagnostic continuation; records every dispatched tick and stops on non-Yielded status.
uint32 dispatchStartupTicks(ScriptScheduler &scheduler, uint32 callbackTask, uint32 maxTicks,
		Common::JSONArray &ticks, ScriptResult &first);

// Runs the same report path against a pre-mounted authored fixture.
Common::Error auditMounted(ResourceStore &store, const Common::Path &reportPath);

// Exercises the queued boot coordinator with four authored Lua sources:
// system, project, boot, and queued Legal entry. Takes and closes the mounted store.
Common::Error runQueuedBootAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]);
Common::Error runLegalPostYieldAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]);
Common::Error runLegalChoreWaitAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]);
Common::Error runLegalAfterRemoveAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]);
Common::Error runMenuCallbackAuthored(ResourceStore &store, const Common::Path &reportPath,
		const Common::String authored[4]);

} // End of namespace Internal
} // End of namespace Telltale

#endif
