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

#include "telltale/lua_chunk.h"
#include "common/endian.h"
#include "telltale/lua50/lapi.h"
#include "telltale/lua50/ldebug.h"
#include "telltale/lua50/ldo.h"
#include "telltale/lua50/lfunc.h"
#include "telltale/lua50/lmem.h"
#include "telltale/lua50/lopcodes.h"
#include "telltale/lua50/lstring.h"

namespace Telltale {
using namespace Lua50;
namespace {

const byte signature[] = {27, 'L', 'u', 'a', 0x50, 1, 4, 4, 4, 6, 8, 9, 9, 4, 0x3b, 0xaf, 0xef, 0x4b};
const int opcodeMap[] = {
	-1, OP_MOVE, OP_LOADK, OP_LOADBOOL, OP_LOADNIL, OP_GETUPVAL, OP_GETGLOBAL, OP_GETTABLE, -1,
	OP_SETGLOBAL, OP_SETUPVAL, OP_SETTABLE, OP_NEWTABLE, -1, OP_SELF, -1, OP_ADD, OP_SUB, OP_MUL,
	OP_DIV, OP_POW, OP_UNM, OP_NOT, OP_CONCAT, -1, OP_JMP, OP_EQ, OP_LT, OP_LE, OP_TEST, OP_CALL,
	OP_RETURN, OP_TAILCALL, -1, OP_FORLOOP, OP_TFORLOOP, OP_TFORPREP, OP_SETLIST, OP_SETLISTO, -1,
	OP_CLOSE, OP_CLOSURE
};

// Only trivially destructible reader state crosses the VM's protected allocation frame.
struct Reader {
	Reader(lua_State *s, const ByteBuffer &bytes, byte *flags, const Common::String &name)
		: state(s), roles(flags), data(bytes.data()), size(bytes.size()), resource(name) {}
	lua_State *state;
	byte *roles;
	const byte *data;
	uint32 size, offset = 0;
	const Common::String &resource;
	uint32 instructions = 0, constants = 0, strings = 0, prototypes = 0;
	uint32 prototype = 0xffffffff, pc = 0xffffffff;
	const char *reason = nullptr;

	void require(bool condition, const char *message) {
		if (!condition) {
			reason = message;
			luaG_runerror(state, "%s", message);
		}
	}
	const byte *take(uint32 n) {
		require(n <= size - offset, "Truncated chunk");
		offset += n;
		return data + offset - n;
	}
	byte octet() { return *take(1); }
	uint32 word() { return READ_LE_UINT32(take(4)); }
	int integer() {
		uint32 value = word();
		require(value <= 0x7fffffff, "Negative integer");
		return value;
	}
	int count(uint32 minBytes) {
		int n = integer();
		require(static_cast<uint32>(n) <= (size - offset) / minBytes, "Truncated vector");
		return n;
	}
	void charge(uint32 &used, uint32 amount, uint32 limit) {
		require(amount <= limit - used, "Chunk exceeds aggregate limit");
		used += amount;
	}
	TString *string(bool optional = false) {
		uint32 length = word();
		if (optional && !length)
			return nullptr;
		require(length != 0, "Missing string");
		charge(strings, length, 16 * 1024 * 1024);
		const byte *bytes = take(length);
		require(bytes[length - 1] == 0, "Unterminated string");
		return luaS_newlstr(state, reinterpret_cast<const char *>(bytes), length - 1);
	}
	template<class T> void vector(T *&out, int &length, int n) {
		if (n) {
			out = luaM_newvector(state, n, T);
			memset(out, 0, n * sizeof(T));
		}
		length = n;
	}

	void checkCode(Proto *f);
	Proto *function(TString *parent, int depth);
};

Proto *Reader::function(TString *parent, int depth) {
	const uint32 index = prototypes++;
	prototype = index;
	pc = 0xffffffff;
	require(depth <= 128, "Prototype nesting limit");
	Proto *f = luaF_newproto(state);
	f->guestIndex = index;
	f->source = string(true);
	if (!f->source)
		f->source = parent;
	f->lineDefined = integer();
	f->nups = octet();
	f->numparams = octet();
	f->is_vararg = octet();
	f->maxstacksize = octet();
	require((depth > 1 || !f->nups) && f->is_vararg <= 1 && f->maxstacksize >= 2 &&
	        f->maxstacksize <= MAXSTACK && f->numparams + f->is_vararg <= f->maxstacksize, "Invalid frame");
	vector(f->lineinfo, f->sizelineinfo, count(4));
	for (int i = 0; i < f->sizelineinfo; ++i)
		f->lineinfo[i] = integer();
	vector(f->locvars, f->sizelocvars, count(12));
	for (int i = 0; i < f->sizelocvars; ++i) {
		f->locvars[i].varname = string();
		f->locvars[i].startpc = integer();
		f->locvars[i].endpc = integer();
	}
	int n = count(4);
	require(n == 0 || n == f->nups, "Invalid upvalue names");
	vector(f->upvalues, f->sizeupvalues, n);
	for (int i = 0; i < n; ++i)
		f->upvalues[i] = string();
	n = count(1);
	charge(constants, n, 1000000);
	vector(f->k, f->sizek, n);
	for (int i = 0; i < n; ++i) {
		TObject *value = f->k + i;
		switch (octet()) {
		case LUA_TNUMBER: {
			uint32 bits = word();
			float number;
			memcpy(&number, &bits, 4);
			setnvalue(value, number);
			break;
		}
		case LUA_TSTRING: {
			TString *s = string();
			setsvalue2n(value, s);
			break;
		}
		case LUA_TNIL:
			setnilvalue(value);
			break;
		default:
			require(false, "Unsupported constant");
		}
	}
	vector(f->p, f->sizep, count(36));
	for (int i = 0; i < f->sizep; ++i)
		f->p[i] = function(f->source, depth + 1);
	prototype = index;
	pc = 0xffffffff;
	n = count(4);
	charge(instructions, n, 1000000);
	require(n > 0 && (!f->sizelineinfo || f->sizelineinfo == n), "Invalid instruction count");
	for (int i = 0; i < f->sizelocvars; ++i)
		require(f->locvars[i].startpc <= f->locvars[i].endpc && f->locvars[i].endpc <= n, "Invalid local extent");
	vector(f->code, f->sizecode, n);
	for (int i = 0; i < n; ++i) {
		pc = i;
		Instruction ins = word();
		uint32 id = ins & 63;
		require(id < ARRAYSIZE(opcodeMap) && opcodeMap[id] >= 0, "Unsupported opcode");
		OpCode op = static_cast<OpCode>(opcodeMap[id]);
		SET_OPCODE(ins, op);
		// Retail encodes K[0] as 300 in RK operands. The private VM uses MAXSTACK.
		if (testOpMode(op, OpModeBrk)) {
			int b = GETARG_B(ins);
			require(b < f->maxstacksize || (b >= 300 && b - 300 < f->sizek), "Invalid RK operand");
			if (b >= 300)
				SETARG_B(ins, MAXSTACK + b - 300);
		}
		if (testOpMode(op, OpModeCrk)) {
			int c = GETARG_C(ins);
			require(c < f->maxstacksize || (c >= 300 && c - 300 < f->sizek), "Invalid RK operand");
			if (c >= 300)
				SETARG_C(ins, MAXSTACK + c - 300);
		}
		f->code[i] = ins;
	}
	checkCode(f);
	return f;
}

void Reader::checkCode(Proto *f) {
	const int end = f->sizecode;
	memset(roles, 0, end);
	for (int i = 0; i < end; ++i) {
		pc = i;
		Instruction ins = f->code[i];
		OpCode op = GET_OPCODE(ins);
		if (op == OP_CLOSURE) {
			int child = GETARG_Bx(ins);
			require(child < f->sizep && f->p[child]->nups < end - i, "Invalid closure");
			for (int j = 0; j < f->p[child]->nups; ++j) {
				pc = ++i;
				Instruction capture = f->code[i];
				require((GET_OPCODE(capture) == OP_MOVE && GETARG_B(capture) < f->maxstacksize) ||
				        (GET_OPCODE(capture) == OP_GETUPVAL && GETARG_B(capture) < f->nups), "Invalid closure descriptor");
				roles[i] = 1;
			}
		} else if (op == OP_SETLISTO || ((op == OP_CALL || op == OP_RETURN || op == OP_TAILCALL) && GETARG_B(ins) == 0)) {
			require(i > 0, "Missing open call");
			Instruction prior = f->code[i-1];
			require((GET_OPCODE(prior) == OP_CALL || GET_OPCODE(prior) == OP_TAILCALL) && GETARG_C(prior) == 0 &&
			        (op == OP_RETURN ? GETARG_A(prior) >= GETARG_A(ins) : GETARG_A(prior) > GETARG_A(ins)), "Invalid open results");
			roles[i] = 2;
		}
	}
	for (int i = 0; i < end; ++i) {
		pc = i;
		Instruction ins = f->code[i];
		OpCode op = GET_OPCODE(ins);
		int a = GETARG_A(ins), b = GETARG_B(ins), c = GETARG_C(ins), bx = GETARG_Bx(ins);
		require(a < f->maxstacksize, "Invalid register");
		if (getOpMode(op) == iABx && testOpMode(op, OpModeK))
			require(bx < f->sizek, "Invalid constant");
		if (getOpMode(op) == iAsBx) {
			int destination = i + 1 + GETARG_sBx(ins);
			require(destination >= 0 && destination < end && !roles[destination], "Invalid jump");
		}
		if (op == OP_NEWTABLE)
			require((b >> 3) < 20 && c <= 20, "Excessive table size");
		if (op == OP_TFORPREP)
			require(a + 1 < f->maxstacksize, "Invalid iterator frame");
		if (op == OP_LOADNIL)
			require(b >= a, "Invalid nil range");
		if (testOpMode(op, OpModeBreg))
			require(b < f->maxstacksize, "Invalid source register");
		if (op == OP_GETUPVAL || op == OP_SETUPVAL)
			require(b < f->nups, "Invalid upvalue");
		if (op == OP_GETGLOBAL || op == OP_SETGLOBAL)
			require(ttisstring(&f->k[bx]), "Global name must be a string");
		if (op == OP_LOADBOOL || op == OP_TEST)
			require(c <= 1 && (op != OP_LOADBOOL || b <= 1), "Invalid boolean");
		if (op == OP_LOADBOOL && c)
			require(i + 2 < end && !roles[i+2], "Invalid skip");
		if (testOpMode(op, OpModeT))
			require(i + 2 < end && GET_OPCODE(f->code[i+1]) == OP_JMP && !roles[i+2], "Invalid conditional jump");
		if (op == OP_CALL || op == OP_TAILCALL) {
			require(!b || a + b <= f->maxstacksize, "Invalid call arguments");
			require(!c || a + c - 1 <= f->maxstacksize, "Invalid call results");
			require(op != OP_TAILCALL || c == 0, "Invalid tail call");
			require(c || (i + 1 < end && roles[i+1] == 2), "Missing open result consumer");
		}
		if (op == OP_RETURN)
			require(!b || a + b - 1 <= f->maxstacksize, "Invalid return range");
		if (op == OP_SELF)
			require(c != a + 1, "Method name overlaps receiver slot");
		if (op == OP_FORLOOP || op == OP_SELF)
			require(a + (op == OP_FORLOOP ? 2 : 1) < f->maxstacksize, "Invalid register range");
		if (op == OP_TFORLOOP)
			require(a + c + 5 < f->maxstacksize, "Invalid iterator range");
		if (op == OP_CONCAT)
			require(b < c && c < f->maxstacksize, "Invalid concatenation");
		// Lua 5.0 SETLIST carries the list offset and count inline in Bx.
		if (op == OP_SETLIST)
			require(a + (bx % LFIELDS_PER_FLUSH) + 1 < f->maxstacksize, "Invalid list range");
	}
	pc = end - 1;
	require(GET_OPCODE(f->code[pc]) == OP_RETURN, "Missing final return");
	require(luaG_checkcode(f), "Invalid operand or control flow");
}

void readChunk(lua_State *state, void *context) {
	Reader &r = *static_cast<Reader *>(context);
	r.require(r.size <= 64 * 1024 * 1024, "Chunk exceeds input limit");
	r.require(!memcmp(r.take(sizeof(signature)), signature, sizeof(signature)), "Invalid TOMI header");
	Proto *f = r.function(luaS_newliteral(state, "=guest"), 1);
	r.prototype = r.pc = 0xffffffff;
	r.require(r.offset == r.size, "Trailing chunk data");
	Closure *closure = luaF_newLclosure(state, 0, gt(state));
	closure->l.p = f;
	setclvalue(state->top, closure);
	incr_top(state);
	Internal::tagScriptResource(state, r.resource);
}
} // End of anonymous namespace

static void tagPrototype(Proto *proto, TString *resource) {
	proto->loaderResource = resource;
	for (int i = 0; i < proto->sizep; ++i)
		tagPrototype(proto->p[i], resource);
}

// The completed closure is rooted on the stack. Call inside a recovery frame.
void Internal::tagScriptResource(lua_State *state, const Common::String &resource) {
	tagPrototype(clvalue(state->top - 1)->l.p, luaS_newlstr(state, resource.c_str(), resource.size()));
}

bool Internal::loadTomiChunk(lua_State *state, const ByteBuffer &bytes, const Common::String &resource, Diagnostic &error) {
	error.clear();
	// Keep scratch ownership outside Lua recovery frames. Each prototype reuses it.
	ByteBuffer roles;
	roles.resize(MIN<uint32>(bytes.size() / 4, 1000000));
	Reader reader(state, bytes, roles.data(), resource);
	int top = lua_gettop(state);
	if (!luaD_pcall(state, readChunk, &reader, savestack(state, state->top), 0))
		return true;
	lua_settop(state, top);
	error.code = "chunk.load";
	error.resource = resource;
	error.prototype = reader.prototype;
	error.pc = reader.pc;
	error.detail = reader.reason ? reader.reason : "VM allocation failed";
	return false;
}

bool validateTomiChunk(const ByteBuffer &bytes, const Common::String &resource, Diagnostic &error) {
	lua_State *state = lua_open();
	if (!state) {
		error.clear();
		error.code = "chunk.initialize";
		error.resource = resource;
		error.detail = "Could not initialize chunk validator";
		return false;
	}
	bool valid = Internal::loadTomiChunk(state, bytes, resource, error);
	lua_close(state);
	return valid;
}
} // End of namespace Telltale
