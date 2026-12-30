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
#include "telltale/animation.h"
#include "telltale/chores.h"
#include "telltale/cinematic.h"
#include "telltale/cinematic_sound.h"
#include "telltale/dialog_graph.h"
#include "telltale/input_map.h"
#include "telltale/lua_chunk.h"
#include "telltale/lua50/lauxlib.h"
#include "telltale/lua50/lopcodes.h"
#include "telltale/lua50/lstate.h"
#include "telltale/script_audit.h"
#include "telltale/script_scheduler.h"

namespace Telltale {

using namespace Lua50;

namespace {

// The registry roots the original C closures even if a script replaces
// a global later. All scheduler tasks share the same table. Record only
// the first call with each argument count, never the argument values.
char traceKey;

void observeBinding(lua_State *state, lua_Debug *frame) {
	if (!iscfunction(state->base - 1))
		return;
	const int arguments = lua_gettop(state);
	lua_pushlightuserdata(state, &traceKey);
	lua_rawget(state, LUA_REGISTRYINDEX);
	lua_getinfo(state, "f", frame);
	lua_rawget(state, -2);
	if (!lua_istable(state, -1))
		return;
	lua_rawgeti(state, -1, arguments + 1);
	if (!lua_isnil(state, -1))
		return;
	lua_pop(state, 1);
	lua_pushboolean(state, true);
	lua_rawseti(state, -2, arguments + 1);
	lua_rawgeti(state, -1, 0);
	debug(6, "Telltale observed %s %d", lua_tostring(state, -1), arguments);
	// Lua restores the stack on return from a debug hook.
}

using Registers = Common::Array<int>;

void merge(Registers &left, const Registers &right) {
	for (uint i = 0; i < left.size(); ++i)
		if (left[i] != right[i])
			left[i] = -1;
}

// Only report a global when it is still the callee on every known path.
// Dynamic table dispatch, upvalues and calls across loop back edges are
// deliberately left unresolved.
void inspect(const Proto &fn, ScriptAudit &out) {
	Registers regs(fn.maxstacksize, -1);
	Common::HashMap<int, Registers> jumps;
	Common::Array<byte> loops(fn.sizecode, 0);
	for (int pc = 0; pc < fn.sizecode; ++pc) {
		const Instruction ins = fn.code[pc];
		const OpCode op = GET_OPCODE(ins);
		if (op == OP_JMP || op == OP_FORLOOP || op == OP_TFORPREP) {
			const int dest = pc + 1 + GETARG_sBx(ins);
			if (dest >= 0 && dest <= pc)
				loops[dest] = 1;
		}
	}
	for (int pc = 0; pc < fn.sizecode; ++pc) {
		const auto arrival = jumps.find(pc);
		if (arrival != jumps.end()) {
			merge(regs, arrival->_value);
			jumps.erase(pc);
		}
		if (loops[pc])
			Common::fill(regs.begin(), regs.end(), -1);

		const Instruction ins = fn.code[pc];
		const OpCode op = GET_OPCODE(ins);
		const uint a = GETARG_A(ins), b = GETARG_B(ins);
		const int bx = GETARG_Bx(ins);
		if (op == OP_GETGLOBAL) {
			regs[a] = bx;
		} else if (op == OP_SETGLOBAL) {
			out.declared[getstr(tsvalue(fn.k + bx))] = true;
		} else if (op == OP_MOVE) {
			regs[a] = regs[b];
		} else if (op == OP_CALL || op == OP_TAILCALL) {
			if (regs[a] >= 0) {
				const char *name = getstr(tsvalue(fn.k + regs[a]));
				out.calls.push_back({name, pc < fn.sizelineinfo ? fn.lineinfo[pc] : 0, int(b) - 1});
			}
			Common::fill(regs.begin() + a, regs.end(), -1);
		} else if (op == OP_LOADNIL || op == OP_SELF) {
			Common::fill(regs.begin() + a, regs.begin() + (op == OP_SELF ? a + 2 : b + 1), -1);
		} else if (op == OP_CLOSURE) {
			regs[a] = -1;
			pc += fn.p[bx]->nups; // Capture descriptors are not executable moves.
		} else if (op == OP_RETURN || op == OP_FORLOOP || op == OP_TFORPREP || op == OP_TFORLOOP) {
			Common::fill(regs.begin(), regs.end(), -1);
		} else if (testOpMode(op, OpModesetA) && a < regs.size()) {
			regs[a] = -1;
		}
		if (op == OP_JMP || (op == OP_LOADBOOL && GETARG_C(ins))) {
			const int dest = pc + 1 + (op == OP_JMP ? GETARG_sBx(ins) : 1);
			if (dest > pc) {
				if (jumps.contains(dest))
					merge(jumps[dest], regs);
				else
					jumps[dest] = regs;
			}
		}
	}
	for (int i = 0; i < fn.sizep; ++i)
		inspect(*fn.p[i], out);
}

bool failed(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

// These checks run only during the offline audit. They use the same
// readers and clocks as the player without starting a scene or the mixer.
const char *inspectAnimation(const ResourceStore &store, const Common::String &name) {
	Diagnostic issue;
	ByteBuffer data;
	Common::String archive;
	AnimationClip clip;
	if (!store.read(Common::Path(name), data, archive, issue, 1024 * 1024))
		return "unreadable";
	if (!clip.parse(data, name, issue, AnimationClip::kArchiveName))
		return "invalid";
	if (!clip.lips().empty())
		return "speech";
	Common::Array<AnimationPose> poses;
	for (float time : {0.f, clip.duration() / 2, clip.duration()})
		if (!clip.sampleAll(data, time, poses))
			return "sample";
	return "ok";
}

void inspectMedia(const ResourceStore &store, const Common::String &name, const Cinematic &clip) {
	Common::HashMap<Common::String, bool> used;
	bool audio = false;
	for (const auto &target : clip.targets()) {
		for (uint index : target.resources) {
			const auto &r = clip.resources()[index];
			if (r.intervals.empty())
				continue;
			audio |= r.type == CinematicResource::kLanguage || r.type == CinematicResource::kSound;
			if (r.type == CinematicResource::kAnimation || r.type == CinematicResource::kChore)
				used[r.reference] = true;
		}
	}
	for (const auto &entry : used)
		debug(5, "Telltale audit use %s %s", name.c_str(), entry._key.c_str());

	CinematicSound sound;
	Diagnostic issue;
	if (audio && !sound.load(store, clip, issue)) {
		debug(5, "Telltale audit audio %s error %s %s", name.c_str(), issue.resource.c_str(), issue.detail.c_str());
		return;
	}
	Common::Array<CinematicCue> cues;
	Common::Array<uint> counts;
	for (const auto &track : sound.tracks()) {
		const auto &r = clip.resources()[track.resource];
		const bool expected = !track.member.empty() || track.type == CinematicCue::kSpeech;
		uint count = 0;
		for (const auto &span : r.intervals) {
			const float start = MAX(0.f, span.start), end = MIN(clip.duration(), span.end);
			if (start >= end)
				continue;
			++count;
			for (float time : {start, (start + end) / 2, end}) {
				const bool sampled = sound.sample(time, cues);
				bool present = false;
				for (const auto &cue : cues)
					present |= cue.resource == track.resource;
				// The end is exclusive and can coincide with the next span.
				if (!sampled || (time < end && present != expected)) {
					debug(5, "Telltale audit audio %s error %s Invalid cue sample", name.c_str(), r.reference.c_str());
					return;
				}
			}
		}
		counts.push_back(count);
	}
	uint total = 0;
	for (uint i = 0; i < counts.size(); ++i) {
		if (!counts[i])
			continue;
		++total;
		const auto &track = sound.tracks()[i];
		const char *kind = !track.member.empty() ? "sound" : track.type == CinematicCue::kSpeech ? "text" : "missing";
		debug(5, "Telltale audit track %s %u %s %u %s", name.c_str(), track.resource, kind, counts[i],
		      clip.resources()[track.resource].reference.c_str());
	}
	debug(5, "Telltale audit audio %s %u", name.c_str(), total);
}

} // End of anonymous namespace

void ScriptAudit::traceBindings(lua_State *state) {
	lua_pushlightuserdata(state, &traceKey);
	lua_newtable(state);
	lua_pushnil(state);
	while (lua_next(state, LUA_GLOBALSINDEX)) {
		if (lua_type(state, -2) == LUA_TSTRING && lua_iscfunction(state, -1)) {
			lua_pushvalue(state, -1);
			lua_newtable(state);
			lua_pushvalue(state, -4); // Global name
			lua_rawseti(state, -2, 0);
			lua_rawset(state, -5); // Index by closure identity
		}
		lua_pop(state, 1);
	}
	lua_rawset(state, LUA_REGISTRYINDEX);
	lua_sethook(state, observeBinding, LUA_MASKCALL, 0);
}

bool ScriptAudit::inspectSource(const Common::String &source, Diagnostic &error) {
	calls.clear();
	declared.clear();
	error.clear();
	if (source.size() > 4096 || (!source.empty() && source[0] == '\033'))
		return failed(error, "audit.text", "Expected a short text command");
	lua_State *state = lua_open();
	if (!state)
		return failed(error, "audit.memory", "Could not open Lua");
	const int status = luaL_loadbuffer(state, source.c_str(), source.size(), "=dialog");
	if (!status)
		inspect(*clvalue(state->top - 1)->l.p, *this);
	lua_close(state);
	if (status == LUA_ERRSYNTAX)
		return failed(error, "audit.syntax", "Invalid script command");
	return !status || failed(error, "audit.memory", "Could not compile command");
}

bool ScriptAudit::inspectModule(const ByteBuffer &bytes, const Common::String &name, Diagnostic &error) {
	calls.clear();
	declared.clear();
	error.clear();
	lua_State *state = lua_open();
	if (!state)
		return failed(error, "audit.memory", "Could not open Lua");
	const bool ok = Internal::loadTomiChunk(state, bytes, name, error);
	if (ok)
		inspect(*clvalue(state->top - 1)->l.p, *this);
	lua_close(state);
	return ok;
}

void ScriptAudit::report(const Common::String &name) const {
	for (const auto &entry : declared)
		debug(5, "Telltale audit define %s %s", name.c_str(), entry._key.c_str());
	for (const auto &call : calls)
		debug(5, "Telltale audit call %s %d %s %d", name.c_str(), call.line, call.name.c_str(), call.arguments);
}

bool ScriptAudit::inspectCommand(const Common::String &text, const Common::String &origin, Diagnostic &error) {
	if (inspectSource(text, error)) {
		debug(5, "Telltale audit source %s", origin.c_str());
		report(origin);
	} else if (error.code == "audit.syntax") {
		debug(5, "Telltale audit syntax %s", origin.c_str());
		error.clear();
	} else {
		error.resource = origin;
		return false;
	}
	return true;
}

bool ScriptAudit::inspectTimeline(const Cinematic &clip, const Common::String &name, Diagnostic &error) {
	const auto &resources = clip.resources();
	for (uint i = 0; i < resources.size(); ++i) {
		const auto &channels = resources[i].channels;
		for (uint j = 0; j < channels.size(); ++j) {
			if (channels[j].property != CinematicChannel::kScriptCommand)
				continue;
			const auto &keys = channels[j].keys;
			for (uint k = 0; k < keys.size(); ++k) {
				const auto &text = keys[k].value.string;
				if (!text.empty() && !inspectCommand(text, Common::String::format("%s/%u/%u/%u", name.c_str(), i, j, k), error))
					return false;
			}
		}
	}
	return true;
}

bool ScriptAudit::inspectDialog(const DialogGraph &graph, const Common::String &name, Diagnostic &error) {
	debug(5, "Telltale audit dialog %s", name.c_str());
	auto visit = [&](const DialogNode &node, const char *kind, const Common::String &endScript) {
		for (uint phase = 0; phase < 2; ++phase) {
			const auto &text = phase ? endScript : node.beginScript;
			if (text.empty())
				continue;
			const auto origin = Common::String::format("%s/%s/%u/%s", name.c_str(), kind, node.id, phase ? "end" : "begin");
			if (!inspectCommand(text, origin, error))
				return false;
		}
		return true;
	};
	for (const auto &root : graph._conversations)
		if (!visit(root, "conversation", root.endScript))
			return false;
	for (const auto &branch : graph._branches)
		if (!visit(branch._value, "branch", branch._value.endScript))
			return false;
	for (const auto &item : graph._items) {
		const Common::String endScript = item.playbackEndScript(name);
		if (!visit(item, "item", endScript))
			return false;
		if (endScript != item.endScript)
			debug(5, "Telltale audit repaired %s/item/%u/end", name.c_str(), item.id);
	}
	for (const auto &exchange : graph._exchanges) {
		const auto &entry = exchange._value;
		if (!visit(entry, "exchange", entry.endScript))
			return false;
		if (!entry.chore.empty()) {
			Common::String chore = entry.chore;
			chore.toLowercase();
			debug(5, "Telltale audit link %s %u %s", name.c_str(), entry.id, chore.c_str());
		}
	}
	return true;
}

bool ScriptAudit::inspectGame(const ResourceStore &store, Diagnostic &error) {
	// Use the same bindings as the player, before any game code runs.
	ScriptScheduler scheduler;
	if (!scheduler.initialize(error, &store))
		return false;
	Common::HashMap<Common::String, bool> seen;
	for (uint i = 0; i < store.archiveCount(); ++i) {
		Common::ArchiveMemberList members;
		store.listArchiveMembers(i, members);
		for (const auto &member : members) {
			auto name = member->getName();
			name.toLowercase();
			if (seen.contains(name) || (!name.hasSuffix(".lenc") && !name.hasSuffix(".dlg") &&
			                            !name.hasSuffix(".chore") && !name.hasSuffix(".imap") && !name.hasSuffix(".anm")))
				continue;
			seen[name] = true;
			if (name.hasSuffix(".lenc")) {
				ByteBuffer bytes;
				Common::String archive;
				name.chop(5);
				if (!store.readScript(name, bytes, archive, error) || !inspectModule(bytes, name, error))
					return false;
				debug(5, "Telltale audit module %s", name.c_str());
				report(name);
			} else if (name.hasSuffix(".anm")) {
				debug(5, "Telltale audit animation %s %s", inspectAnimation(store, name), name.c_str());
			} else if (name.hasSuffix(".chore")) {
				// Measure format support independently of scene binding and playback.
				ChoreDefinition chore;
				Cinematic clip;
				if (!ChoreReader::load(store, name, chore, error))
					return false;
				Diagnostic issue;
				if (clip.parse(chore, issue)) {
					debug(5, "Telltale audit timeline %s ok", name.c_str());
					inspectMedia(store, name, clip);
					if (!inspectTimeline(clip, name, error))
						return false;
				} else {
					debug(5, "Telltale audit timeline %s %s %s", name.c_str(), issue.code.c_str(), issue.detail.c_str());
				}
			} else if (name.hasSuffix(".imap")) {
				InputMap map;
				Diagnostic issue;
				if (!map.load(store, name, issue)) {
					debug(5, "Telltale audit input %s unsupported", name.c_str());
					continue;
				}
				debug(5, "Telltale audit input %s %u", name.c_str(), map._bindings.size());
				for (const auto &event : map._bindings)
					debug(5, "Telltale audit event %s %u %u %s", name.c_str(), event.code, event.phase, event.callback.c_str());
			} else if (!name.hasPrefix("ui_")) {
				// The UI text catalogs have no gameplay command fields.
				DialogGraph graph;
				if (!graph.load(store, name, error) || !inspectDialog(graph, name, error))
					return false;
			}
		}
	}
	debug(5, "Telltale audit complete");
	return true;
}

} // End of namespace Telltale
