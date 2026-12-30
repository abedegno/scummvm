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

#ifndef TELLTALE_SCRIPT_VM_H
#define TELLTALE_SCRIPT_VM_H

#include "telltale/diagnostic.h"

namespace Telltale {
namespace Lua50 { struct lua_State; }

enum class ScriptStatus { Complete, Yielded, MissingDependency, BudgetExceeded, InvalidChunk, RuntimeError, Cancelled };
struct ScriptResult {
	ScriptStatus status;
	Diagnostic error;
};

class ScriptVM {
public:
	ScriptVM() = default;
	ScriptVM(const ScriptVM &) = delete;
	ScriptVM &operator=(const ScriptVM &) = delete;
	~ScriptVM();
	bool initialize(Diagnostic &error);
	void reset();
	ScriptResult runAuthored(const Common::String &source, uint32 instructionBudget);
	ScriptResult runChunk(const ByteBuffer &bytes, const Common::String &resource, uint32 instructionBudget);
	ScriptResult resume(uint32 instructionBudget);
	void cancel();
	// The callback runs inside the instruction hook and must not re-enter the VM.
	void setCancelPoll(bool (*callback)(void *), void *context);
	bool readNumber(const char *name, float &value) const;
	bool readString(const char *name, Common::String &value) const;
	void registerCleanup(void (*release)(void *), void *context);

private:
	friend class ScriptScheduler;
	friend struct ScriptVMTestAccess;
	static int unavailableLoadScript(Lua50::lua_State *state);
	static int loadAuthored(Lua50::lua_State *thread, const Common::String &source, const char *chunkName,
	                        const Common::String &resource);
	void beginExecution(uint32 budget);
	void endExecution();
	static ScriptResult executionResult(Lua50::lua_State *thread, int status, const Common::String &resource);
	struct Cleanup {
		void (*release)(void *);
		void *context;
	};
	void releaseResources();
	ScriptResult start(const Common::String &resource);
	Common::String _resource;
	ScriptResult execute(uint32 budget);
	Lua50::lua_State *_state = nullptr;
	Lua50::lua_State *_thread = nullptr;
	Common::Array<Cleanup> _cleanups;
	uint32 randomWord();
	uint32 _randomState = 1;
	bool _cancelled = false;
	bool (*_shouldCancel)(void *) = nullptr;
	void *_pollContext = nullptr;
};

} // End of namespace Telltale
#endif
