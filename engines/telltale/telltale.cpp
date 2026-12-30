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
#include "common/fs.h"
#include "common/textconsole.h"

#include "telltale/build_admission.h"
#include "telltale/foundation.h"
#include "telltale/resources.h"
#include "telltale/script_audit.h"
#include "telltale/telltale.h"

namespace Telltale {

TelltaleEngine::TelltaleEngine(OSystem *system, const ADGameDescription *) : Engine(system) {
}

TelltaleEngine::~TelltaleEngine() = default;

Common::Error TelltaleEngine::run() {
	const Common::FSNode root(ConfMan.getPath("path"));
	if (ConfMan.hasKey("telltale_menu_callback_report"))
		return runMenuCallback(root, ConfMan.getPath("telltale_menu_callback_report"));
	if (ConfMan.hasKey("telltale_legal_after_remove_report"))
		return runLegalAfterRemove(root, ConfMan.getPath("telltale_legal_after_remove_report"));
	if (ConfMan.hasKey("telltale_legal_chore_wait_report"))
		return runLegalChoreWait(root, ConfMan.getPath("telltale_legal_chore_wait_report"));
	if (ConfMan.hasKey("telltale_legal_post_yield_report"))
		return runLegalPostYield(root, ConfMan.getPath("telltale_legal_post_yield_report"));
	if (ConfMan.hasKey("telltale_queued_boot_report"))
		return runQueuedBoot(root, ConfMan.getPath("telltale_queued_boot_report"));
	if (ConfMan.hasKey("telltale_project_phase_report"))
		return runProjectPhase(root, ConfMan.getPath("telltale_project_phase_report"));
	if (ConfMan.hasKey("telltale_deferred_startup_report"))
		return runStartupCallbacks(root, ConfMan.getPath("telltale_deferred_startup_report"), 60);
	if (ConfMan.hasKey("telltale_startup_callbacks_report"))
		return runStartupCallbacks(root, ConfMan.getPath("telltale_startup_callbacks_report"));
	if (ConfMan.hasKey("telltale_first_callback_report"))
		return runFirstSceneCallback(root, ConfMan.getPath("telltale_first_callback_report"));
	if (ConfMan.hasKey("telltale_scheduler_system_report"))
		return runSchedulerBoot(root, ConfMan.getPath("telltale_scheduler_system_report"), true);
	if (ConfMan.hasKey("telltale_scheduler_boot_report"))
		return runSchedulerBoot(root, ConfMan.getPath("telltale_scheduler_boot_report"));
	if (ConfMan.hasKey("telltale_foundation_report")) {
		const Common::Error result = runFoundation(root, ConfMan.getPath("telltale_foundation_report"));
		warning("Telltale foundation: %s", result.getDesc().c_str());
		return Common::kNoError;
	}
	Diagnostic error;
	if (!admitBuild(root, error)) {
		const Common::ErrorCode code = error.code == "missing_archive" ? Common::kNoGameDataFoundError : Common::kUnsupportedGameidError;
		return Common::Error(code, Common::String::format("%s: %s (%s)", error.code.c_str(), error.detail.c_str(), error.resource.c_str()));
	}

	if (ConfMan.hasKey("telltale_script_audit") && ConfMan.getBool("telltale_script_audit")) {
		ResourceStore store;
		ScriptAudit audit;
		if (!store.open(root, ReadLimits(), error) || !audit.inspectGame(store, error))
			return Common::Error(Common::kReadingFailed, Common::String::format("%s: %s (%s)",
			                     error.code.c_str(), error.detail.c_str(), error.resource.c_str()));
		return Common::kNoError;
	}

	if ((ConfMan.hasKey("telltale_preview_legal") && ConfMan.getBool("telltale_preview_legal")) || ConfMan.hasKey("telltale_preview_output"))
		return previewLegal(root);

	return playGame(root);
}

} // End of namespace Telltale
