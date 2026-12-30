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

#include <cxxtest/TestSuite.h>
#include "test/engines/telltale/fixtures.h"
#include "telltale/acting_style.h"

class TelltaleActingStyleTestSuite : public CxxTest::TestSuite {
	using Buffer = Telltale::ByteBuffer;

	struct Writer {
		Buffer data;
		uint defaultId, first, palette, resource, group, flag;

		void word(uint32 v) { TelltaleFixtures::word(data, v); }
		void symbol(uint64 v) { word((uint32)v); word(v >> 32); }
		void text(const char *s) {
			word(strlen(s));
			data.push_back(Buffer((const byte *)s, strlen(s)));
		}
		void properties() {
			word(1); word(0); word(0); word(8); word(0);
		}

		explicit Writer(bool withResources = true) {
			static const struct { uint64 type; uint32 version; } types[] = {
				{0x5a4ea6259bad5c4bULL, 0xd1b7bd0a}, {0x4bd04e27e6716ea0ULL, 0xb5de5a2f},
				{0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7}, {0x84283cb979d71641ULL, 0x1d4adba7},
				{0x004f023463d89fb0ULL, 0x8472f3d3}, {0x7e3d4347720bf477ULL, 0x5c609ab2},
				{0xf0205400d4c83ebcULL, 0x0c60b735}, {0xd1ef776f1befca35ULL, 0x766a4a71},
				{0x48588668f74fed9fULL, 0xdd92e1db}, {0x42dd5cd9e73b958cULL, 0xacbb5848},
				{0xa3a864e970b64e7cULL, 0x2f18d0de}, {0x5e8e43ad80a10ee7ULL, 0x2f18d0de},
				{0x3966f9db419371baULL, 0x3d696ad6}, {0xa5b4e0529a022754ULL, 0xe1bc3af9},
				{0x45d149740d9b1df0ULL, 0xf47ce23d}
			};
			data = Buffer((const byte *)"ERTM", 4);
			word(withResources ? 15 : 14);
			for (uint i = 0; i < (withResources ? 15u : 14u); ++i) {
				const auto &d = types[!withResources && i == 12 ? 14 : i];
				symbol(d.type); word(d.version);
			}
			word(10); properties();
			defaultId = data.size();
			word(3); data.push_back('1'); word(1); word(0); word(0xffffffff); word(2);
			first = data.size();
		}

		void expression(uint id, const char *name, const char *alias, const char *anim, const char *chore, bool withResource = true) {
			word(7); word(id);
			word(1); word(0x400); word(0); word(49); word(0);
			word(1); word(0); word(0); word(29); word(1);
			symbol(0x9004c5587575d6c0ULL); word(1); symbol(12);
			flag = data.size();
			data.push_back('1');
			text(name); word(alias ? 1 : 0);
			if (alias)
				text(alias);
			word(1); word(1); word(1);
			palette = data.size();
			word(1); word(0); word(1); word(0);
			word(32); word(1); symbol(0xbae4cbd77f139a91ULL); word(1); symbol(42); word(0x3f800000);
			word(4); text("Gesture"); word(2);
			for (uint i = 0; i < 8; ++i)
				word(0);
			word(1); word(1); word(1); word(withResource ? 1 : 0);
			resource = data.size();
			if (withResource) {
				properties(); text("other.anm"); text("");
			}
			group = data.size();
			word(1); word(1); text("dEfAuLt"); text(anim); text(chore);
			word(0); word(0); word(0x3f800000); word(0); word(0); word(0); word(0); word(0xbf800000);
		}
	};

public:
	void testNamedVariationAndAlias() {
		Writer w;
		w.expression(3, "Neutral", nullptr, "Stand.ANM", "");
		w.expression(8, "Glee", "Bright", "", "Smile.Chore");
		Telltale::ActingStyle style;
		Telltale::Diagnostic error;
		Common::String out;
		TS_ASSERT(style.parse(w.data, "Sample.STYLE", error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(style.idle("NEUTRAL", out));
		TS_ASSERT_EQUALS(out, "Stand.ANM");
		for (const char *key : {"glee", "BRIGHT"}) {
			TS_ASSERT(style.idle(key, out));
			TS_ASSERT_EQUALS(out, "Smile.Chore");
		}
		TS_ASSERT(!style.idle("", out));
		TS_ASSERT(!style.idle("Default", out));
		TS_ASSERT(!style.idle("Gesture", out));
		TS_ASSERT(!style.idle(Common::String("glee\0unknown", 12), out));
		TS_ASSERT_EQUALS(out, "Smile.Chore");
		Writer empty(false);
		empty.expression(3, "Neutral", nullptr, "", "", false);
		empty.expression(8, "Calm", nullptr, "", "", false);
		TS_ASSERT(style.parse(empty.data, "other.style", error));
		TS_ASSERT(!style.idle("Neutral", out));
		TS_ASSERT(!style.idle("Glee", out));
		TS_ASSERT_EQUALS(out, "Smile.Chore");
	}

	void testRejectAmbiguityAndMalformedHandles() {
		Telltale::ActingStyle style;
		Telltale::Diagnostic error;
		const struct { uint id; const char *name, *alias, *anim, *chore; } cases[] = {
			{3, "New", nullptr, "", ""}, {10, "New", nullptr, "", ""},
			{4, "OLD", nullptr, "", ""}, {4, "New", "old", "", ""}, {4, "New", "new", "", ""},
			{4, "New", nullptr, "bad.chore", ""}, {4, "New", nullptr, "", "bad.anm"},
			{4, "New", nullptr, "a.anm", "b.chore"}, {4, "New", nullptr, "../bad.anm", ""},
			{4, "New", nullptr, "", "c:\\bad.chore"}, {4, "New", nullptr, ".anm", ""}
		};
		for (const auto &entry : cases) {
			Writer w;
			w.expression(3, "Old", nullptr, "", "");
			w.expression(entry.id, entry.name, entry.alias, entry.anim, entry.chore);
			TS_ASSERT(!style.parse(w.data, "bad.style", error));
			TS_ASSERT_EQUALS(error.code, "acting_style");
			TS_ASSERT_EQUALS(error.resource, "bad.style");
		}
	}

	void testBadSizesIndicesAndTruncationPreservePreviousResult() {
		Writer w;
		w.expression(3, "Old", nullptr, "valid.anm", "");
		w.expression(8, "New", nullptr, "", "fresh.chore");
		Telltale::ActingStyle style;
		Telltale::Diagnostic error;
		TS_ASSERT(style.parse(w.data, "good.style", error));
		for (uint offset : {0u, 4u, 16u, w.defaultId, w.first - 4, w.first, w.first + 4, w.flag, w.palette + 8,
		                    w.palette + 16, w.palette + 24, w.palette + 44, w.palette + 48, w.resource - 4, w.resource + 20,
		                    w.group, w.group + 4, w.group + 12, w.data.size() - 4}) {
			Buffer bad = w.data;
			WRITE_LE_UINT32(bad.data() + offset, 0xffffffff);
			TS_ASSERT(!style.parse(bad, "bad.style", error));
		}
		Buffer bad = w.data;
		bad[w.flag] = 'X';
		TS_ASSERT(!style.parse(bad, "bad.style", error));
		w.data.push_back(0);
		TS_ASSERT(!style.parse(w.data, "bad.style", error));
		for (uint n = w.data.size() - 1; n > 0; --n) {
			w.data.resize(n - 1);
			TS_ASSERT(!style.parse(w.data, "bad.style", error));
		}
		Common::String out;
		TS_ASSERT(style.idle("New", out));
		TS_ASSERT_EQUALS(out, "fresh.chore");
	}
};
