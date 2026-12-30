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
#include "telltale/cinematic.h"
#include "telltale/preferences.h"
#include "telltale/script_scheduler.h"

class TelltaleCinematicTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using ChoreDefinition = Telltale::ChoreDefinition;
	using Cinematic = Telltale::Cinematic;
	using CinematicResource = Telltale::CinematicResource;
	using Diagnostic = Telltale::Diagnostic;
	using MenuValue = Telltale::MenuValue;

	enum Fault {
		kValid, kBadVersion, kWrongName, kNoScene, kResourceCount, kGroupCount, kChannelType,
		kBadSize, kBadMode, kWrongPrefix, kBadMark, kInvalidValue, kInvalidTime, kOutOfOrder,
		kZeroQuat, kWrongPose, kBadInterval, kOverlapping, kBadOffset, kTimeRange,
		kBadTarget, kDuplicateTarget, kWrongIndex, kDuplicateIndex, kUnassigned, kBadPath,
		kWrongTexture, kBadTail, kBadPair, kUnsupportedLips, kBadWeight, kBadSymbol, kTimeBounds, kTimeSpline, kWrongScene, kBadEmbedded,
		kScrollBounds, kScrollAxis, kScrollValue, kExtraTextureKey, kNestedSize, kNestedGroup, kNestedTag,
		kColorAlpha, kColorRGB, kPitchRange, kTimeEnd, kNonemptyEnd, kEarlyClear, kPackedPadding,
		kColorDefaults, kTextureDefaults, kExternalTag, kNoChannels, kNoKeys,
		kSpeechFlags, kSpeechGain, kSpeechTime, kNoStyle, kWrongStyle,
		kLimitCount, kLimitValue, kJointName, kNestedDuplicate, kLookAtLink, kLookAtId,
		kLateReset, kLateKey, kLateValue, kNoMetadata
	};

	enum Look { kPlain, kHead, kInherited, kShortLook, kFaceLook, kEyeLook, kEyeOff, kTargetOffset };

	struct Writer {
		ByteBuffer data;
		Fault fault;
		uint sizeAt = 0;
		uint poseMode = 1;
		uint32 rotationX = 0;
		float upperElevation = 20;
		uint alphaKeys = 0;
		uint firstTime = 0, firstInterval = 0;
		bool constantTime = false;
		uint id = 17;
		float duration = 5;
		uint headerPropertySize = 0;
		uint32 renderDelay = 0;
		char sceneFlag = '0';
		const char *motionTags = "00100100";

		explicit Writer(Fault f) : fault(f) {}

		void word(uint32 value, uint n = 1) {
			for (uint i = 0; i < n; ++i)
				TelltaleFixtures::word(data, value);
		}

		void scalar(float value) {
			byte bytes[4];
			WRITE_LE_FLOAT32(bytes, value);
			data.push_back(ByteBuffer(bytes, 4));
		}

		void hash(uint64 value) {
			word((uint32)value);
			word(value >> 32);
		}

		void type(uint64 value, uint32 flags) {
			hash(value);
			word(flags);
		}

		void text(const char *str, bool sized = true) {
			if (sized)
				word(strlen(str));
			data.push_back(ByteBuffer((const byte *)str, strlen(str)));
		}

		void header(const byte *order = nullptr, uint count = 0, uint resources = 1, uint targets = 1) {
			static const struct { uint64 type; uint32 version; } descriptors[] = {
				{0x72b05ee52ab65857ULL, 0xe7dd4b2e}, {0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7},
				{0x84283cb979d71641ULL, 0x1d4adba7}, {0x004f023463d89fb0ULL, 0x8472f3d3},
				{0x3ee075753b1f4572ULL, 0x64e7e218}, {0x774cfa08ca715d06ULL, 0x05c681be},
				{0x6b070125830ef084ULL, 0x34f09fe2}, {0x6c1b0ba38a23328dULL, 0x303ea0ee},
				{0x88e2a4048b7cac53ULL, 0x09fcf001}, {0xe2eb8a63e2065e7eULL, 0x07e47823},
				{0x2e6fe36f92e0e957ULL, 0xb25d00a7}, {0xda3d01bdbecede15ULL, 0x7ef6455f},
				{0x5ba42d3de8ef60abULL, 0x303ea0ee}, {0x7c3b4835ac024c7eULL, 0xa66d764e},
				{0x72d57a55d36d2c57ULL, 0x522ca8df}, {0xe0fdb8250ad3923dULL, 0x303ea0ee},
				{0x64bcead0f0233316ULL, 0x9d3958b5}, {0xe2acf7cebea09992ULL, 0xb12b72e5},
				{0xcf8a73b34bc665ccULL, 0x303ea0ee}, {0xa5b4e0529a022754ULL, 0xe1bc3af9},
				{0x23f45a685c64f85fULL, 0x0e6d7267}, {0xd713bf2f0eef6fe0ULL, 0x34f09fe2},
				{0x954b47e44a5ffa6eULL, 0x303ea0ee}, {0x5c7125ac81ed2bf7ULL, 0x07e47823},
				{0xee65a936c01e9c9aULL, 0x522ca8df}, {0xc604c9307f8a6eb1ULL, 0x303ea0ee},
				{0x50244e8c35100e64ULL, 0x9d3958b5}, {0x1019453eb19c1abdULL, 0x54b491b4},
				{0x918069bee7bda403ULL, 0x303ea0ee}, {0x9c5798c4acdcdefeULL, 0xe249caa5},
				{0xf6f394af6e4003adULL, 0x6765f631}, {0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee},
				{0x6e9b3398f0b327afULL, 0x57e3ea67}, {0xcd9b448f1003e791ULL, 0x87b9d52b},
				{0xca874e09192e2598ULL, 0x303ea0ee}, {0xc16762f7763d62abULL, 0xbda12e25},
				{0x0a5030be2c2b62c7ULL, 0xe4710e29}, {0xe98036e69062c8f4ULL, 0xb6ddbd8b},
				{0x0d5642485492311fULL, 0xf87b5377}, {0x849bd029b8fb3c04ULL, 0x973dc2c4},
				{0x599c62c7a01a35e3ULL, 0x9146fcaa}, {0x345ed4751ac4a74fULL, 0x87d3508d},
				{0x4492c4cea3c7d14dULL, 0x34f09fe2}, {0x586df4e458014768ULL, 0x303ea0ee},
				{0x7a8b06ccc243c6eaULL, 0x07e47823}, {0x5ab7a3011948922bULL, 0x522ca8df},
				{0x2b1a694f2f80deecULL, 0x303ea0ee}, {0x6113dd4685b2760cULL, 0x9d3958b5},
				{0x13701cc75d2e8f76ULL, 0x522ca8df}, {0xe7d7c131b05a9d80ULL, 0x303ea0ee},
				{0xcc644d410f58e65cULL, 0x9d3958b5}
			};
			text("ERTM", false);
			if (!order)
				count = 40;
			word(count);
			for (uint i = 0; i < count; ++i) {
				const auto &d = descriptors[order ? order[i] : i];
				type(d.type, d.version);
			}
			if (fault == kBadVersion)
				data.back() ^= 1;
			text("example.chore");
			data.push_back('0');
			scalar(duration);
			word(order ? resources : fault == kResourceCount ? 0xffffffff : 6);
			word(order ? targets : 3);
			word(1);
			word(headerPropertySize ? 1024 : 0);
			word(0);
			if (headerPropertySize) {
				word(headerPropertySize);
				word(0);
				word(1);
				word(0, 2);
			}
			word(8);
			word(0);
			text("01", false);
			text(fault == kNoScene ? "" : fault == kWrongScene ? "other.scene" : "stage.scene");
			data.push_back(sceneFlag);
			word(renderDelay);
			hash(0x87148a6c74762518ULL);
		}

		void resource(const char *label, const char *ref, uint flags, float length, uint total, uint groups,
		              uint priority = 0) {
			word(1);
			text(label);
			scalar(length);
			word(priority ? priority : *ref ? 1 : flags ? 100000 : 1);
			word(flags);
			word(0);
			text(ref);
			word(1);
			word(0);
			hash(id);
			word(0);
			sizeAt = data.size();
			word(0);
			word(total);
			word(fault == kGroupCount ? 0xffffffff : groups);
		}

		void finish(uint count = 0) {
			word(count);
			WRITE_LE_UINT32(data.data() + sizeAt, fault == kBadSize ? 0xffffffff : data.size() - sizeAt - 4);
		}

		void tail(const char *tags = "00110100", bool weighted = false) {
			text(tags, false);
			word(1);
			word(4);
			word(0);
			word(8);
			word(0);
			word(weighted ? 2 : 0);
			if (weighted) {
				for (const char *group : {"chest", "eyes"}) {
					text(group);
					scalar(1);
				}
			}
			word(0);
		}

		void key(float time, uint mode = 1, bool mark = true) {
			scalar(time);
			data.push_back(mark ? '1' : '0');
			word(mode);
		}

		void camera(const char *scene = "stage.scene", bool overlay = false) {
			resource(scene, "", 8, 1, 1, 1);
			type(fault == kChannelType ? 42 : 0x72d57a55d36d2c57ULL, 1);
			type(0x38d71a4440796addULL, 0x05000020);
			word(0, 2);
			word(overlay ? 1 : 2);
			if (overlay) {
				key(3);
				text("example.chore:map");
			} else {
				key(2, fault == kBadMode ? 2 : 1);
				text(fault == kWrongPrefix ? "other.chore:front" : "example.chore:front");
				key(4);
				text("example.chore:side");
			}
			finish();
			tail();
		}

		void plate() {
			resource("plate", "", 8, 2, 7, 7);
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(0x9c3c5c9dcb9e790eULL, 0x05000020);
			text("11", false);
			word(2);
			key(1);
			data.push_back('1');
			key(3);
			data.push_back(fault == kInvalidValue ? '2' : '0');
			type(0x6b070125830ef084ULL, 1);
			type(0xf8407c48dbd6b349ULL, 0x05000020);
			scalar(0);
			scalar(1);
			word(2);
			alphaKeys = data.size();
			key(1, 4, fault != kBadMark);
			scalar(0);
			key(fault == kOutOfOrder ? 1 : 3, 4);
			if (fault == kInvalidTime)
				WRITE_LE_UINT32(data.data() + data.size() - 9, 0x7f800000);
			scalar(1);
			type(0xe2acf7cebea09992ULL, 1);
			type(0x1a23907d9f49150bULL, 0x05000020);
			word(0, 4);
			word(2);
			key(0);
			text(fault == kBadPair ? "bad.anm" : "");
			text("idle.chore");
			key(2);
			text("raise.anm");
			text("");
			type(0xee65a936c01e9c9aULL, 1);
			type(0x1641e320e6ab658dULL, 0x05000020);
			word(0, 2);
			word(1);
			key(0);
			text("actor.ptable");
			type(0xda3d01bdbecede15ULL, 1);
			type(0x5838ddbed0b5f83dULL, 0x05000020);
			for (uint i = 0; i < 2; ++i) {
				hash(0x5ca5959f3bc916c7ULL);
				word(0, 3);
				scalar(1);
			}
			word(fault == kUnsupportedLips ? 1 : 0);
			type(0x72d57a55d36d2c57ULL, 1);
			type(0x3a19c2cc84e6a163ULL, 0x05001020);
			word(0, 2);
			word(1);
			key(1);
			text("ordinary.d3dtx");
			type(0xcd9b448f1003e791ULL, 1);
			type(0x2718db2f25907aeeULL, 0x05000020);
			for (uint i = 0; i < 2; ++i) {
				word(0, 3);
				scalar(1);
			}
			word(2);
			key(1, 4);
			scalar(1);
			word(0, 2);
			scalar(1);
			key(3, 4);
			word(0, 2);
			scalar(1);
			scalar(1);
			finish();
			tail();
		}

		void gain() {
			type(0x9bd341586e7fb5f6ULL, 0x02000000);
			scalar(0);
			scalar(1);
			word(1);
			key(-1);
			scalar(1);
		}

		void pose(const char *label = "plate blocking", float first = 0, float last = 2) {
			resource(label, "", 16, 2, 3, 3);
			type(0x6b070125830ef084ULL, 1);
			gain();
			for (uint i = 0; i < 2; ++i) {
				type(i ? 0xf6f394af6e4003adULL : 0x1019453eb19c1abdULL, 1);
				type(0xe469742866da9111ULL, 0x04000100);
				for (uint j = 0; j < 2; ++j) {
					word(0, 3);
					if (!i)
						scalar(1);
				}
				word(3);
				key(first, poseMode == 4 ? 4 : 2);
				if (i) {
					scalar(1);
					word(0, 2);
				} else {
					word(rotationX);
					word(0, 2);
					scalar(fault == kZeroQuat ? 0 : 1);
				}
				key(1, poseMode, poseMode != 1);
				if (i) {
					scalar(9);
					word(0, 2);
				} else {
					word(0, 2);
					scalar(poseMode == 1 ? 1 : 0.5f);
					scalar(poseMode == 1 ? 0 : 0.8660254f);
				}
				key(i && fault == kWrongPose ? 1.5f : poseMode == 1 ? 1.00001f : last, 2);
				if (i) {
					scalar(200);
					word(0, 2);
				} else {
					word(0, 2);
					scalar(poseMode == 1 ? 0 : -1);
					scalar(poseMode == 1 ? 1 : 0);
				}
			}
			finish();
			tail();
		}

		void clip() {
			resource("Turn.chore", fault == kBadPath ? "../turn.chore" : "turn.chore", 0, 2, 2, 1);
			type(0x6b070125830ef084ULL, 2);
			type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			scalar(0);
			scalar(fault == kTimeBounds ? 42 : 2);
			word(7);
			for (float point : {-0.125f, 0.0f, 1.0f, 1.00001f, 2.0f, 3.0f, 5.0f}) {
				key(point, point == 1 ? 1 : fault == kTimeSpline ? 3 : 2);
				scalar(point == 1 || point == 2 || point == 3 ? 1 : fault == kTimeRange ? -1 : 0);
			}
			gain();
			finish(2);
			scalar(-0.125f);
			scalar(fault == kBadInterval ? -1 : 2);
			data.push_back('0');
			scalar(1);
			scalar(fault == kOverlapping ? 1 : 3);
			scalar(5);
			data.push_back('0');
			scalar(fault == kBadOffset ? 0 : 1);
			text("00100100", false);
			word(1);
			word(4);
			word(0);
			word(8);
			word(0);
			word(1);
			text("hand");
			if (fault == kBadWeight)
				word(0x7fc00000);
			else
				scalar(-1);
			word(1);
		}

		void texture(bool scroll = false, bool nested = false, uint axes = 0, bool replace = false, bool tile = false) {
			resource("map.d3dtx", "map.d3dtx", 0, -1, 7, 3);
			const uint64 source = fault == kWrongTexture ? 12 : 0xfb7ba1a17d68db62ULL;
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(source, 0x17000000);
			text(fault == kTextureDefaults ? "10" : "11", false);
			word(0);
			type(0x6b070125830ef084ULL, 5);
			const float bounds[][2] = {{-1, 1}, {-1, 1}, {0, 2}, {0, 2}, {-180, 180}};
			for (uint i = 0; i < 5; ++i) {
				type(source, (17 + i) << 24);
				if (!i && (fault == kLateReset || fault == kLateKey || fault == kLateValue)) {
					scalar(0);
					scalar(1);
					word(3);
					key(0);
					scalar(0);
					key(3);
					scalar(0.75f);
					key(5.25f, fault == kLateKey ? 2 : 1);
					scalar(fault == kLateValue ? 1 : 0);
					continue;
				}
				scalar(!i && fault == kScrollBounds ? -2 : tile && !i ? 0 : bounds[i][0]);
				scalar(axes && !tile && i == 1 ? 15 : tile && !i ? 2 : bounds[i][1]);
				if (axes & (1U << i)) {
					word(2);
					key(0, 2);
					scalar(i == 1 ? 5 : 0);
					key(5, 2);
					scalar(i == 1 ? (fault == kScrollValue ? 16 : -1) : 1);
				} else if (scroll && i == (fault == kScrollAxis ? 1U : 0U)) {
					word(2);
					key(1, 2);
					scalar(1);
					key(3, 2);
					scalar(fault == kScrollValue ? -2 : -1);
				} else {
					word(0);
				}
			}
			type(0x72d57a55d36d2c57ULL, 1);
			type(source, 0x16000000);
			word(0, 2);
			if ((scroll || axes) && fault != kExtraTextureKey) {
				word(0);
			} else {
				word(replace ? 1 : 2);
				key(1);
				text("map.d3dtx");
				if (!replace) {
					key(2);
					text("paper.d3dtx");
				}
			}
			finish();
			if (nested) {
				text(fault == kNestedTag ? "00100100" : "00100000", false);
				word(1);
				word(1028);
				word(0);
				word(fault == kNestedSize ? 24 : 28);
				word(fault == kNestedGroup ? 1 : 0);
				word(1);
				word(0, 2);
				word(8);
				word(0, 3);
			} else {
				tail(fault == kExternalTag ? "00000100" : (axes && !tile) || replace ? "00101100" : "00100100");
			}
		}

		void visibility(const char *label, bool visible, bool start = false, uint64 keyName = 0x9c3c5c9dcb9e790eULL) {
			resource(label, "", 8, 2, 1, 1);
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(fault == kChannelType ? 0x03a705213e7cb2a7ULL : keyName, 0x05000020);
			text("11", false);
			word(start ? 2 : 1);
			key(0.1f);
			if (start) {
				data.push_back('0');
				key(1);
			}
			data.push_back(visible ? '1' : '0');
			finish();
			tail(fault == kExternalTag ? "00110100" : "00111100");
		}

		void overlay(bool fadeIn) {
			resource("plate", "", 8, 2, 2, 2);
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(0x9c3c5c9dcb9e790eULL, 0x05000020);
			text("11", false);
			word(fadeIn ? 2 : 1);
			key(0);
			data.push_back('1');
			if (fadeIn) {
				key(fault == kEarlyClear ? 3 : 5);
				data.push_back('0');
			}
			type(0xcd9b448f1003e791ULL, 1);
			type(0x7d913146e3037ec4ULL, 0x05000020);
			for (uint i = 0; i < 2; ++i) {
				word(0, 3);
				scalar(fault == kColorDefaults ? 0 : 1);
			}
			word(2);
			for (uint i = 0; i < 2; ++i) {
				key(i * 5, 4);
				word(0, 2);
				scalar(fault == kColorRGB ? 0.25f : 0);
				scalar(fault == kColorAlpha ? 0.5f : fadeIn ? 1 - i : i);
			}
			finish();
			tail("00111100");
		}

		void color(bool light, bool intensity = false, bool ordinary = false, bool textColor = false) {
			if (fault == kNoChannels) {
				resource("plate", "", 8, 2, 0, 0);
				finish();
				tail();
				return;
			}
			resource("plate", "", 8, 2, intensity ? 2 : 1, intensity ? 2 : 1);
			type(0xcd9b448f1003e791ULL, 1);
			type(textColor ? 0xa055586a6075983cULL : light ? 0x2718db2f25907aeeULL : 0x7d913146e3037ec4ULL, 0x05000020);
			for (uint i = 0; i < 2; ++i) {
				word(0, 3);
				scalar(fault == kColorDefaults ? 0 : 1);
			}
			if (fault == kNoKeys) {
				word(0);
				finish();
				tail();
				return;
			}
			word(2);
			key(0, 2);
			word(0, 3);
			scalar(1);
			key(2);
			word(0, 2);
			scalar(fault == kColorRGB ? (light ? 4 : 2) : (light && !intensity ? 3 : 1));
			scalar(fault == kColorAlpha ? 2 : 0);
			if (intensity) {
				type(0x6b070125830ef084ULL, 1);
				type(0x9bf739c3aa0cb52dULL, fault == kChannelType ? 0x05000022 : ordinary ? 0x05000020 : 0x05000021);
				scalar(0);
				scalar(4);
				word(1);
				key(1, 4);
				scalar(1);
			}
			finish();
			tail(intensity ? "00111100" : "00110100");
		}

		void atlas(uint side) {
			const uint64 source = 0xfb7ba1a17d68db62ULL;
			resource("map.d3dtx", "map.d3dtx", 0, -1, 7, 3);
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(source, 0x17000000);
			text("11", false);
			word(side == 2 ? 3 : 0);
			if (side == 2) {
				for (uint i = 0; i < 3; ++i) {
					key(i);
					data.push_back(i == 1 ? '1' : '0');
				}
			}
			type(0x6b070125830ef084ULL, 5);
			for (uint i = 0; i < 5; ++i) {
				type(source, (17 + i) << 24);
				scalar(i == 4 ? -180 : 0);
				scalar(i == 4 ? 180 : i < 2 ? 1 : 2);
				const uint count = i == 0 ? side * side : i == 1 ? side : 0;
				word(count);
				for (uint j = 0; j < count; ++j) {
					key(float(j) / count, fault == kTimeSpline ? 2 : 1);
					scalar(fault == kScrollValue ? 0.1f : float(j % side) / side);
				}
			}
			type(0x72d57a55d36d2c57ULL, 1);
			type(source, 0x16000000);
			word(0, 3);
			finish();
			tail("00101100");
		}

		void sound(bool extended = false) {
			const float start = extended ? 0 : 1, end = extended ? 6 : 1.5f;
			resource("Click.wav", "click.wav", 0, end - start, 4, 1);
			type(0x6b070125830ef084ULL, 4);
			type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			scalar(0);
			scalar(extended ? 1 : 0.5f);
			word(2);
			key(start, 2);
			scalar(0);
			key(end, 2);
			scalar(1);
			const uint64 controls[] = {0x9bd341586e7fb5f6ULL, 0xd4ea83fdb828a5beULL, 0xa3795043d4771e81ULL};
			const uint32 flags[] = {0x02000000, 0x21000000, 0x22000000};
			for (uint i = 0; i < 3; ++i) {
				type(controls[i], flags[i]);
				scalar(i == 1 ? -1 : 0);
				scalar(i == 2 ? (fault == kPitchRange ? 3 : 2) : 1);
				word(1);
				key(start, 2);
				scalar(i == 1 ? 0 : 0.5f);
			}
			finish(1);
			scalar(start);
			scalar(fault == kTimeEnd ? 7 : end);
			data.push_back('0');
			scalar(1);
			tail("00100100");
		}

		void actorClip(const char *ref, uint flags, bool nested = false, bool gap = false, bool strike = false) {
			const bool effect = Common::String(ref).hasSuffix(".wav");
			resource(ref, ref, flags, 1, effect ? 4 : 2, 1);
			type(0x6b070125830ef084ULL, effect ? 4 : 2);
			type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			scalar(0);
			scalar(1);
			const uint points = constantTime ? 1 : 4;
			word(gap ? 6 : points);
			firstTime = data.size();
			for (uint i = 0; i < points; ++i) {
				if (gap && i == 2) {
					key(1.25f, 2);
					scalar(strike || fault == kOutOfOrder ? 0 : 1);
					key(2, strike ? 1 : 2);
					scalar(strike || fault == kOutOfOrder ? 1 : 0);
				}
				key(i == 3 && fault == kSpeechTime ? 3.5f : i / 2 * 3 + i % 2, 2);
				scalar(i % 2);
			}
			type(0x9bd341586e7fb5f6ULL, 0x02000000);
			scalar(0);
			scalar(1);
			word(effect ? 10 : 8);
			for (uint i = 0; i < 2; ++i) {
				for (float t : {0.0f, 0.125f, 0.5f, 0.875f, 1.0f}) {
					if (!effect && t == 0.5f)
						continue;
					key(i * 3 + t, 2);
					const float level = effect ? t : fault == kSpeechGain ? 0.25f : 1;
					scalar(t == 0 || t == 1 ? 0 : level);
				}
			}
			if (effect) {
				for (bool pan : {true, false}) {
					type(pan ? 0xd4ea83fdb828a5beULL : 0xa3795043d4771e81ULL, pan ? 0x21000000 : 0x22000000);
					scalar(pan ? -1 : 0);
					scalar(pan ? 1 : 2);
					word(1);
					key(0, 2);
					scalar(pan ? 0 : 1);
				}
			}
			finish(2);
			firstInterval = data.size();
			for (uint i = 0; i < 2; ++i) {
				scalar(i * 3);
				scalar(i * 3 + 1);
				data.push_back('0');
				scalar(1);
			}
			if (!nested) {
				tail(motionTags, flags == 0x300 && motionTags[7] == '1');
				return;
			}
			text("00100100", false);
			word(1);
			word(1028);
			word(0);
			word(fault == kNestedSize ? 25 : 28);
			word(0);
			word(1);
			word(0, 2);
			word(8);
			word(0);
			word(1);
			text("torso");
			scalar(-2);
			word(0);
		}

		void idleClip(const char *ref, float length, float upper, uint priority, bool weighted, float hold = -1) {
			resource(ref, ref, 0, length, 2, 1, priority);
			type(0x6b070125830ef084ULL, 2);
			type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			scalar(0);
			scalar(upper);
			word(hold >= 0 ? 1 : 2);
			key(hold >= 0 ? hold : 0, 2);
			scalar(hold >= 0 ? 0.5f : 0);
			if (hold < 0) {
				key(5, 2);
				scalar(1);
			}
			type(0x9bd341586e7fb5f6ULL, 0x02000000);
			scalar(0);
			scalar(1);
			word(2);
			for (float t : {0.f, 5.f}) {
				key(t, 2);
				scalar(1);
			}
			finish(1);
			scalar(0);
			scalar(5);
			data.push_back('0');
			scalar(1);
			tail(fault == kExternalTag ? "00101101" : "00100100", weighted);
		}

		void light(float intensity) {
			resource("plate", "", 8, 2, 1, 1);
			type(0x6b070125830ef084ULL, 1);
			type(0x9bf739c3aa0cb52dULL, 0x05000020);
			scalar(0);
			scalar(4);
			word(1);
			key(1, 2);
			scalar(intensity);
			finish();
			tail();
		}

		void style(bool withLip = true, float expressionTime = 1, uint lipFlags = 0x05000020) {
			resource("plate", "", 8, 2, withLip ? 3 : 2, withLip ? 2 : 1);
			if (withLip) {
				type(0xda3d01bdbecede15ULL, 1);
				type(0x5838ddbed0b5f83dULL, lipFlags);
				for (uint i = 0; i < 2; ++i) {
					hash(0x5ca5959f3bc916c7ULL);
					word(0, 3);
					scalar(1);
				}
				word(fault == kUnsupportedLips ? 1 : 0);
			}
			type(0x72d57a55d36d2c57ULL, 2);
			type(0x3a19c2cc84e6a163ULL, 0x05001020);
			word(0, 2);
			word(1);
			key(0);
			text(fault == kNoStyle ? "" : "neutral");
			type(fault == kWrongStyle ? 0x3a19c2cc84e6a163ULL : 0x16637976bee9313dULL, 0x05001020);
			word(0, 2);
			word(1);
			key(expressionTime);
			text("surprise");
			finish();
			tail("00111100");
		}

		void packedScale(uint64 property = 0x8535a38d15763109ULL) {
			resource("plate", "", 8, 2, 1, 1);
			type(0xf8e76ec13e469046ULL, 1);
			type(property, 0x05000020);
			uint bit = 0;
			auto put = [&](uint value, uint width) {
				for (uint i = 0; i < width; ++i, ++bit) {
					if (!(bit % 8))
						data.push_back(0);
					data.back() |= ((value >> i) & 1) << (bit % 8);
				}
			};
			// Two linear, unit-size differences on each axis.
			data.push_back(6);
			put(2, 10);
			for (uint i = 0; i < 3; ++i)
				put(1, 3);
			put(0, 4);
			put(5, 4);
			put(1, 3);
			put(1, 2);
			put(1, 1);
			put(0, 1);
			put(7, 3);
			put(2, 2);
			put(1, 2);
			put(63, 6);
			// Two +0.1 s second differences, from the fixed menu range table.
			data.push_back(3);
			bit = 0;
			put(3, 3);
			put(1, 3);
			put(0, 7);
			put(1, 1);
			put(1, 3);
			put(2, 2);
			put(3, 2);
			if (fault == kPackedPadding)
				data.back() |= 0x80;
			finish();
			tail();
		}

		void idle() {
			resource("plate", "", 8, 2, 1, 1);
			type(0xe2acf7cebea09992ULL, 1);
			type(0x1a23907d9f49150bULL, 0x05000020);
			word(0, 4);
			word(2);
			key(1, fault == kEarlyClear ? 2 : 1);
			text("");
			text("idle.chore");
			key(3, 2);
			text("");
			text(fault == kNonemptyEnd ? "other.chore" : "");
			finish();
			tail();
		}

		ChoreDefinition oneTarget(uint count = 1) {
			const uint indices[] = {0, 1, 2};
			target("Plate", indices, count);
			return ChoreDefinition{"example.chore", data};
		}

		void lookAt(Look look, bool inlineProperties) {
			const bool source = look != kInherited;
			const bool target = look != kEyeOff;
			const bool eye = look == kEyeLook || look == kFaceLook;
			const bool offset = look == kHead || look == kInherited || look == kFaceLook;
			const bool metadata = look != kShortLook && fault != kNoMetadata;
			const uint start = data.size();
			word(0);
			word(1 + target + eye + offset);
			type(0xcd9c6e605f5af4b4ULL, source + target + offset);
			if (source) {
				hash(0x3d3dfe9d72e94239ULL);
				text(fault == kJointName ? "../arm" : id == 17 ? "arm" : "hand");
			}
			if (target) {
				hash(0x2d756e9fdb0d3513ULL);
				text("Person");
			}
			if (offset) {
				hash(0x31f4c373fd380039ULL);
				text(source ? "" : "back");
			}
			if (eye) {
				type(0x9004c5587575d6c0ULL, 1);
				hash(0xa78b70f0da57ede0ULL);
				data.push_back(fault == kInvalidValue ? '2' : '1');
			}
			if (offset) {
				type(0x394c43af4ff52c94ULL, 1);
				hash(0xacf23f708ee8ff37ULL);
				scalar(1);
				scalar(-2);
				scalar(3);
			}
			if (target) {
				type(0xb5d28db9aa796f18ULL, 1);
				type(0xf23bc06f7799b3e8ULL, fault == kLimitCount ? 2 : 1);
				for (float value : {40.f, -40.f, upperElevation, -25.f, 8.f, 45.f})
					if (fault == kLimitValue)
						word(0x7fc00000);
					else
						scalar(value);
			}
			if (inlineProperties) {
				WRITE_LE_UINT32(data.data() + start, data.size() - start);
				return;
			}
			word(1);
			word(0, 2);
			word(!metadata ? 8 : fault == kNestedSize ? 712 : 716);
			word(metadata ? 2 : 0);
			if (metadata) {
				type(0xcd9c6e605f5af4b4ULL, fault == kNestedGroup ? 13 : 12);
				for (uint i = 0; i < 12; ++i) {
					hash(i + 1);
					text("cascading");
				}
				type(0x9004c5587575d6c0ULL, 48);
				for (uint i = 0; i < 48; ++i) {
					hash(i + (fault == kNestedDuplicate ? 12 : 13));
					data.push_back(fault == kNestedTag ? 'x' : '1');
				}
			}
			WRITE_LE_UINT32(data.data() + start, data.size() - start);
		}

		void procedural(const char *tags = "01100100", Look look = kPlain, uint priority = 1, bool inlineProperties = false, bool inactive = false) {
			resource("Aim", "", 0, 1, 1, 1, look == kEyeLook || look == kFaceLook ? 50 : priority);
			type(0x6b070125830ef084ULL, 1);
			gain();
			finish(inactive ? 0 : 1);
			if (!inactive) {
				scalar(0);
				scalar(4);
				data.push_back('0');
				scalar(1);
			}
			text(tags, false);
			word(1);
			word(look && !inlineProperties ? 1028 : 4);
			word(1);
			text("aim.prop");
			if (look == kTargetOffset) {
				const uint start = data.size();
				word(0);
				word(2);
				type(0xcd9c6e605f5af4b4ULL, 1);
				hash(0x2d756e9fdb0d3513ULL);
				text("Target");
				type(0x394c43af4ff52c94ULL, 1);
				hash(0xacf23f708ee8ff37ULL);
				scalar(0);
				scalar(-2);
				scalar(1);
				word(1);
				word(0, 2);
				word(8);
				word(0);
				WRITE_LE_UINT32(data.data() + start, data.size() - start);
			} else if (look) {
				lookAt(look, inlineProperties);
			} else {
				word(8);
				word(0);
			}
			word(0, 2);
			hash(0xbc6b9f28cc33a947ULL);
			hash(0xbc6b9f28cc33a947ULL);
			word(1);
			word(0);
			const bool linked = look && id == 19 && fault != kLookAtLink;
			hash(fault == kBadSymbol ? 37 : linked ? 18 : id);
			if (look && fault != kLookAtId)
				++id;
			scalar(1);
			word(fault == kBadEmbedded ? 23 : 24);
			word(1, 2);
			hash(0xb1f4edb8750e7bfaULL);
			word(1);
		}

		void target(const char *name, const uint *indices, uint count, const char *parent = "",
		            const char *joint = "", const char *tags = "10", float x = 0) {
			text(name);
			word(0);
			word(count);
			for (uint i = 0; i < count; ++i)
				word(indices[i]);
			data.push_back(*parent ? '1' : '0');
			text(parent);
			text(joint);
			scalar(x);
			word(0, 5);
			scalar(1);
			text(tags, false);
			word(0, 3);
			word(fault == kBadTail ? 3 : 0);
		}

		ChoreDefinition build() {
			header();
			camera();
			plate();
			pose();
			clip();
			texture();
			procedural();
			const uint scene[] = {0};
			const uint object[] = {1, 2, 3, fault == kDuplicateIndex ? 3U : 4U, 5};
			const uint other[] = {fault == kWrongIndex ? 6U : 3U};
			target("stage.scene", scene, ARRAYSIZE(scene));
			target(fault == kBadTarget ? "loose" : "Plate", object, fault == kUnassigned ? 4 : 5, "sign");
			target(fault == kDuplicateTarget ? "PLATE" : "sign", other, ARRAYSIZE(other));
			return ChoreDefinition{fault == kWrongName ? "wrong.chore" : "example.chore", data};
		}
	};

public:
	void testChoreAgentsAreEnumeratedByNameAndHandleBeforePlayback() {
		class Store : public Telltale::ResourceStore {
		public:
			using Telltale::ResourceStore::mount;
		};
		const auto chore = Writer(kValid).build();
		auto bytes = TelltaleFixtures::fixture("example.chore", "empty", 0, chore.bytes.size());
		bytes.resize(bytes.size() - 3);
		bytes.push_back(chore.bytes);
		WRITE_LE_UINT32(bytes.data() + 20, chore.bytes.size());
		Store store;
		Diagnostic error;
		TS_ASSERT(store.mount("example", TelltaleFixtures::open(bytes, error), error));
		Telltale::ScriptScheduler scheduler;
		TS_ASSERT(scheduler.initialize(error, &store));
		uint32 id;
		const auto result = scheduler.startAuthored(R"lua(
			local loaded = Load("example.chore")
			local a = ChoreGetAgents(loaded)
			assert(a[1]=="stage.scene" and a[2]=="Plate" and a[3]=="sign" and a[4]==nil)
			a[2] = "changed"
			assert(ChoreGetAgents("example")[2]=="Plate")
			assert(not pcall(ChoreGetAgents, {__ScriptObject=loaded.__ScriptObject}))
			assert(not pcall(ChoreGetAgents, "../example.chore"))
			assert(not pcall(ChoreGetAgents, loaded, nil))
		)lua", "chore-agents", 500, id);
		TS_ASSERT_EQUALS(result.error.detail, "");
		TS_ASSERT(result.status == Telltale::ScriptStatus::Complete);
	}

	void testAttachedTimeRangeMustMatchParentExpression() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		const uint child = 0, parent = 1;
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kTimeBounds, kBadTarget, kExternalTag}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2, 2);
			w.idleClip("prop.anm", 5, fault == kTimeBounds ? 0.25f : 0.5f, 1, false);
			w.idleClip("expression.anm", 0.5f, 1, 5, true);
			if (fault == kBadTarget)
				w.target("prop", &child, 1);
			else
				w.target("prop", &child, 1, "actor", "root", "01");
			w.target("actor", &parent, 1);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
		float time = 0;
		TS_ASSERT(movie.localTime(child, 2.5f, time));
		TS_ASSERT_EQUALS(time, 2.5f);
		TS_ASSERT(movie.localTime(parent, 2.5f, time));
		TS_ASSERT_EQUALS(time, 0.25f);
	}

	void testAlternateFaceAnimationTagRequiresWeights() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 24, 25, 26, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool weights : {true, false}) {
			Writer w(kExternalTag);
			w.header(order, ARRAYSIZE(order));
			w.idleClip("body.anm", 1, 1, 1, weights);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), weights);
		}
	}

	void testAnimatedTextureAndJointAttachedVisibility() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 6, 7, 9, 14, 15, 10, 27, 28, 29, 30, 31, 32, 23, 37, 38, 39};
		const uint root[] = {0, 1, 2, 3}, child[] = {4, 5};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kScrollBounds, kExtraTextureKey, kBadTarget, kWrongPose}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 6, 2);
			w.texture(false, false, 1, false, true);
			w.idleClip("spin.anm", 1, 1, 1, false);
			w.pose();
			w.visibility("plate", true);
			w.visibility("spark", true);
			w.pose("spark blocking");
			w.target("plate", root, ARRAYSIZE(root));
			w.target("spark", child, ARRAYSIZE(child), fault == kBadTarget ? "unknown" : "plate", "arm", "01", -2);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sampleTexture(0, 0x11000000, 2.5f, value));
		TS_ASSERT_EQUALS(value.components[0], 0.5f);
		TS_ASSERT(movie.sample("spark", 0x9c3c5c9dcb9e790eULL, 0, value));
		TS_ASSERT(value.boolean);
		if (movie.targets().size() == 2)
			TS_ASSERT_EQUALS(movie.targets()[1].offset.x, -2);
	}

	void testLightPoseCanOmitBothTransformChannels() {
		const byte on[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39};
		const byte off[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 33, 34, 35, 36, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool pose : {true, false}) {
			for (Fault fault : {kValid, kColorDefaults, kChannelType, kNoKeys, kWrongPose}) {
				Writer w(fault);
				w.header(pose ? on : off, pose ? ARRAYSIZE(on) : ARRAYSIZE(off), 2);
				w.color(true, true, true);
				if (pose || fault == kWrongPose) {
					w.pose();
				} else {
					w.resource("plate blocking", "", 16, 2, 1, 1);
					w.type(0x6b070125830ef084ULL, 1);
					w.gain();
					w.finish();
					w.tail("00111100");
				}
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
			}
			MenuValue value;
			TS_ASSERT(movie.sample("plate", 0x9bf739c3aa0cb52dULL, 3, value));
			TS_ASSERT_EQUALS(value.components[0], 1);
			TS_ASSERT_EQUALS(movie.sample("plate", 0xa1fb3b4404d8c439ULL, 3, value), pose);
		}
	}

	void testStormStrikeAdvancesThroughEachSpanAndSkipsTheUnusedReset() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 10, 21, 22, 23, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 3);
		w.pose();
		w.light(3);
		w.actorClip("strike.chore", 0, false, true, true);
		auto chore = w.oneTarget(3);
		TS_ASSERT(movie.parse(chore, error));
		float time = 0;
		for (float t : {.5f, 3.5f}) {
			TS_ASSERT(movie.localTime(2, t, time));
			TS_ASSERT_EQUALS(time, .5f);
		}
		TS_ASSERT(!movie.localTime(2, 1.5f, time));
		// A stepped start would freeze the entire strike on its first frame.
		WRITE_LE_UINT32(chore.bytes.data() + w.firstTime + 5, 1);
		TS_ASSERT(!movie.parse(chore, error));
	}

	void testHeldLightChoreUsesItsOnlyTimeKeyThroughoutTheInterval() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 10, 21, 22, 23, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kTimeBounds, kBadTarget, kBadInterval}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 3);
			w.pose();
			w.light(3);
			w.idleClip(fault == kBadTarget ? "light.anm" : "light.chore", 1, fault == kTimeBounds ? 2 : 1,
			           fault == kBadInterval ? 1 : 2, false, 2);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(3), error), fault == kValid);
		}
		float time = 0;
		for (float t : {0.f, 2.f, 4.f}) {
			TS_ASSERT(movie.localTime(2, t, time));
			TS_ASSERT_EQUALS(time, 0.5f);
		}
		TS_ASSERT(!movie.localTime(2, 5, time));
	}

	void testStormOffSharesOneHeldChild() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 21, 22, 23, 10, 37, 38, 39};
		const uint light = 0, bolt = 1, child = 2;
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kBadInterval, kInvalidValue, kChannelType}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 3, 4);
			w.light(0);
			w.visibility("bolt", fault == kInvalidValue);
			w.idleClip("dimmer.chore", 1, 1, 1, false, fault == kBadInterval ? 1 : 0);
			w.target("plate", &light, 1);
			w.target("bolt", &bolt, 1);
			w.target("fill", &child, 1);
			w.target("rim", &child, 1);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
		float time = 0;
		TS_ASSERT(movie.localTime(child, 4, time));
		TS_ASSERT_EQUALS(time, 0.5f);
	}

	void testIdleLookRequiresTheJointAndMetadata() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (uint priority : {1, 15, 50}) {
			for (Fault fault : {kValid, kNoMetadata, kNestedDuplicate, kJointName, kBadSymbol}) {
				Writer w(fault);
				w.header(order, ARRAYSIZE(order), 2);
				w.actorClip("stand.anm", 0);
				w.procedural("01100100", kEyeOff, priority);
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid && priority != 15);
			}
		}
	}

	void testActorRequiresExactFirstTimeEvenWhenDifferenceIsSubnormal() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.actorClip("sit.anm", 0);
		ChoreDefinition def = w.oneTarget();
		WRITE_LE_UINT32(def.bytes.data() + w.firstTime, 0x00800000);
		WRITE_LE_UINT32(def.bytes.data() + w.firstInterval, 0x00800000);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(def, error));
		WRITE_LE_UINT32(def.bytes.data() + w.firstInterval, 0x00800001);
		TS_ASSERT(!movie.parse(def, error));
	}

	void testSteppedTextureAtlasAndSoundThatOutlastsTheVisual() {
		const byte flash[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 6, 7, 9, 14, 15, 37, 38, 39};
		const byte splash[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 6, 7, 9, 14, 15, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool sound : {false, true}) {
			for (Fault fault : {kValid, kScrollValue, kTimeSpline, kTimeEnd}) {
				if (!sound && fault == kTimeEnd)
					continue;
				Writer w(fault);
				w.header(sound ? splash : flash, ARRAYSIZE(flash), 2);
				w.atlas(sound ? 5 : 2);
				if (sound) {
					w.sound(true);
				} else {
					w.resource("Plate", "", 8, 2, 0, 0);
					w.finish();
					w.tail("00111100");
				}
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
			}
			MenuValue value;
			TS_ASSERT(movie.sampleTexture(0, 0x12000000, 0.55f, value));
			TS_ASSERT_DELTA(value.components[0], sound ? 0.4f : 0.5f, 0.000001f);
		}
		TS_ASSERT(movie.activeInterval(1, 5.5f));
	}

	void testEyePairAndClearedTargetAreSeparateFromHeadAndEyeGroup() {
		const byte aim[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 40, 37, 38, 39};
		const byte off[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool active : {true, false}) {
			for (Fault fault : {kValid, kJointName, kNestedSize, kNestedTag, kBadSymbol, kExternalTag}) {
				Writer w(fault);
				const uint count = active ? 3 : 2;
				w.header(active ? aim : off, active ? ARRAYSIZE(aim) : ARRAYSIZE(off), count);
				for (uint i = 0; i < 2; ++i)
					w.procedural(fault == kExternalTag ? "01101100" : active ? "01100110" : "01101110",
					             active ? kEyeLook : kEyeOff);
				if (active) {
					w.resource("Plate", "", 8, 2, 0, 0);
					w.finish();
					w.tail();
				}
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(count), error), fault == kValid);
			}
			if (movie.resources().size() >= 2) {
				TS_ASSERT_EQUALS(movie.resources()[1].lookAtSourceJoint, "hand");
				TS_ASSERT_EQUALS(movie.resources()[1].lookAt.empty(), !active);
			}
		}
	}

	void testAttachedAnimationsCanIncludeSeparateSoundTracks() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kTimeEnd, kPitchRange, kBadTarget}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 3, 2);
			w.sound();
			w.actorClip("person.anm", 0);
			w.actorClip("sleeve.anm", 0);
			const uint a[] = {1, 2}, b[] = {0, 2};
			w.target("Person", a, fault == kBadTarget ? 2 : 1);
			w.target("Sleeve", b, fault == kBadTarget ? 1 : 2, "Person", "arm", "01");
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
	}

	void testFaceAnimationCarriesAPhonemeTableAndOptionalJointLimits() {
		const byte face[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 24, 25, 26, 37, 38, 39};
		const byte eyes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 40, 24, 25, 26, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool joints : {false, true}) {
			for (Fault fault : {kValid, kWrongName, kTimeSpline, kInvalidValue}) {
				if (!joints && fault == kInvalidValue)
					continue;
				Writer w(fault);
				w.header(joints ? eyes : face, joints ? ARRAYSIZE(eyes) : ARRAYSIZE(face), joints ? 3 : 2);
				w.actorClip("face.anm", 0);
				w.resource("Plate", "", 8, 2, 1, 1);
				w.type(0xee65a936c01e9c9aULL, 1);
				w.type(0x1641e320e6ab658dULL, 0x05000020);
				w.word(0, 2);
				w.word(1);
				w.key(2, fault == kTimeSpline ? 3 : 2);
				w.text(fault == kWrongName ? "other.anm" : "talk.ptable");
				w.finish();
				w.tail();
				if (joints)
					w.procedural("01100100", kFaceLook);
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(joints ? 3 : 2), error), fault == kValid);
			}
			MenuValue value;
			TS_ASSERT(movie.sample("Plate", 0x1641e320e6ab658dULL, 3, value));
			TS_ASSERT_EQUALS(value.string, "talk.ptable");
		}
	}

	void testEyeTextureCanHideItsAttachedOverlay() {
		const byte eye[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 6, 7, 14, 15, 16, 37, 38, 39};
		Writer w(kValid);
		w.header(eye, ARRAYSIZE(eye), 2, 2);
		w.visibility("Lamp", false);
		w.texture(false, false, 0, true);
		const uint a = 0, b = 1;
		w.target("Lamp", &a, 1, "Plate", "", "01");
		w.target("Plate", &b, 1);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(ChoreDefinition{"example.chore", w.data}, error));
		MenuValue value;
		TS_ASSERT(movie.sample("Lamp", 0x9c3c5c9dcb9e790eULL, 1, value));
		TS_ASSERT(!value.boolean);
	}

	void testAttachedEyeTextureAndLightIntensityProfiles() {
		const byte eye[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 6, 7, 14, 15, 16, 37, 38, 39};
		const byte light[] = {0, 1, 2, 3, 4, 5, 33, 34, 8, 35, 36, 6, 7, 9, 21, 22, 14, 15, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kExternalTag, kChannelType, kWrongTexture, kBadTarget}) {
			Writer w(fault);
			w.header(eye, ARRAYSIZE(eye), 2, 2);
			w.visibility("Lamp", true);
			w.texture(false, false, 0, true);
			const uint a = 0, b = 1;
			w.target("Lamp", &a, 1, fault == kBadTarget ? "Missing" : "Plate", "", "01");
			w.target("Plate", &b, 1);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
		Common::String texture;
		TS_ASSERT(movie.texture("Plate", 0xfb7ba1a17d68db62ULL, 1, texture));
		TS_ASSERT_EQUALS(texture, "map.d3dtx");
		for (Fault fault : {kValid, kChannelType, kColorRGB}) {
			Writer w(fault);
			w.header(light, ARRAYSIZE(light), 2);
			w.pose();
			w.color(true, true);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sample("Plate", 0x9bf739c3aa0cb52dULL, 1, value));
		TS_ASSERT_EQUALS(value.components[0], 1);
	}

	void testFlatAnimationTimeStaysInRangeJustBeforeAnEndpoint() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32,
		                      11, 12, 13, 21, 22, 23, 40, 17, 18, 19, 20, 37, 38, 39};
		for (float end : {0.0f, 1.0f}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.resource("turn.anm", "turn.anm", 1, 2, 2, 1);
			w.type(0x6b070125830ef084ULL, 2);
			w.type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			w.scalar(0);
			w.scalar(1);
			w.word(2);
			w.key(0, 4);
			w.scalar(end == 0 ? 0.1f : 0.9f);
			w.key(1, 4);
			w.scalar(end);
			w.gain();
			w.finish(1);
			w.scalar(0);
			w.scalar(1);
			w.data.push_back('0');
			w.scalar(1);
			w.tail("00100100");
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT(movie.parse(w.oneTarget(), error));
			const float beforeEnd = 1.0f - 1.0f / 16777216.0f;
			MenuValue value;
			TS_ASSERT(movie.sampleResource(0, 0x4bd6a30fa6dcd355ULL, beforeEnd, value));
			TS_ASSERT(value.components[0] >= 0 && value.components[0] <= 1);
			TS_ASSERT_DELTA(value.components[0], end, 0.000001f);
			float time = 0;
			TS_ASSERT(movie.localTime(0, beforeEnd, time));
			TS_ASSERT(time >= 0 && time <= 2);
			TS_ASSERT_EQUALS(time, 2 * value.components[0]);
		}
	}

	void testOrdinaryInlineTracksCannotShareATargetWithDifferentFlags() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 37, 38, 39};
		for (uint first : {0U, 8U}) {
			for (uint second : {0U, 8U}) {
				Writer w(kValid);
				w.header(order, ARRAYSIZE(order), 2);
				for (uint i = 0; i < 2; ++i) {
					w.resource("Plate", "", i ? second : first, 2, 1, 1, 100000);
					w.type(0x6b070125830ef084ULL, 1);
					w.type(0x5da54d14fd6ff2e8ULL, 0x05000020);
					w.scalar(0);
					w.scalar(2);
					w.word(1);
					w.key(0, 2);
					w.scalar(1 + i);
					w.finish();
					w.tail();
				}
				Cinematic movie;
				Diagnostic error;
				TS_ASSERT(!movie.parse(w.oneTarget(2), error));
			}
		}
	}

	void testSceneAnimationTimeSplineMustStayWithinNormalizedBounds() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32,
		                      11, 12, 13, 21, 22, 23, 40, 17, 18, 19, 20, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kTimeRange, kBadInterval, kSpeechFlags}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.resource("turn.anm", "turn.anm", fault == kSpeechFlags ? 2 : 1, 1, 2, 1);
			w.type(0x6b070125830ef084ULL, 2);
			w.type(0x4bd6a30fa6dcd355ULL, 0x01000000);
			w.scalar(0);
			w.scalar(1);
			w.word(4);
			for (uint i = 0; i < 4; ++i) {
				w.key(i, i == 0 || i == 3 ? 4 : 3);
				w.scalar(fault == kTimeRange ? i / 2 : (i % 2 ? 0.75f : 0.25f));
			}
			w.gain();
			w.finish(1);
			w.scalar(fault == kBadInterval ? 0.001f : 0.000001f);
			w.scalar(3);
			w.data.push_back('0');
			w.scalar(1);
			w.tail("00100100");
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		float time = 0;
		TS_ASSERT(!movie.localTime(0, 0, time));
		TS_ASSERT(movie.localTime(0, 0.5f, time));
		TS_ASSERT_EQUALS(time, 0.5f);
	}

	void testAttachedVisibilityTracksPreserveTheJointTranslation() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kBadTarget, kBadOffset, kExternalTag}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2, 2);
			w.visibility("Center", false);
			w.visibility("Lamp", false);
			const uint a = 0, b = 1;
			w.target("Center", &a, 1);
			w.target("Lamp", &b, 1, fault == kBadTarget ? "Other" : "Center", "top",
			         fault == kExternalTag ? "10" : "01", fault == kBadOffset ? 1000001 : -1.25f);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
		if (movie.targets().size() == 2)
			TS_ASSERT_EQUALS(movie.targets()[1].offset.x, -1.25f);
	}

	void testActorBlockingKeepsResetKeysInInactiveGaps() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kOutOfOrder, kSpeechTime, kWrongPose, kZeroQuat}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2);
			w.pose();
			w.actorClip("sit.anm", 0, false, true);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
		}
		float time = 0;
		TS_ASSERT(!movie.localTime(1, 1.25f, time));
		TS_ASSERT(!movie.localTime(1, 2, time));
		TS_ASSERT(movie.localTime(1, 3.25f, time));
		TS_ASSERT_EQUALS(time, 0.25f);
	}

	void testBlockedActorCanCarryAnAnimatedProp() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 3, 2);
		w.pose();
		w.actorClip("stand.anm", 0);
		w.actorClip("turn.anm", 0);
		const uint first[] = {0, 1}, second = 2;
		w.target("Plate", first, 2);
		w.target("Prop", &second, 1, "Plate", "hand", "01");
		TS_ASSERT(movie.parse(ChoreDefinition{"example.chore", w.data}, error));
	}

	void testCurvedNestedMotionIsTrimmedByItsActiveInterval() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 2);
		w.pose();
		w.resource("curl.chore", "curl.chore", 0, 1, 2, 1);
		w.type(0x6b070125830ef084ULL, 2);
		w.type(0x4bd6a30fa6dcd355ULL, 0x01000000);
		w.scalar(0);
		w.scalar(1);
		w.word(4);
		for (uint i = 0; i < 4; ++i) {
			w.key(i, 3);
			w.scalar(i ? 1 : 0);
		}
		w.gain();
		w.finish(1);
		w.scalar(0);
		w.scalar(2);
		w.data.push_back('0');
		w.scalar(1);
		w.tail("00101100");
		TS_ASSERT(movie.parse(w.oneTarget(2), error));
		float time;
		TS_ASSERT(movie.localTime(1, 1.5f, time));
		TS_ASSERT_EQUALS(time, 1);
		TS_ASSERT(!movie.localTime(1, 2, time));
	}

	void testStormLightJumpsFromZeroAtCoincidentLinearKeys() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		const uint64 light = 0x9bf739c3aa0cb52dULL;
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kChannelType, kTimeSpline, kOutOfOrder, kInvalidValue}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2);
			w.pose();
			w.resource("Plate", "", 8, 2, 1, 1);
			w.type(0x6b070125830ef084ULL, 1);
			w.type(fault == kChannelType ? 0x5da54d14fd6ff2e8ULL : light, 0x05000020);
			w.scalar(0);
			w.scalar(7);
			w.word(4);
			for (uint i = 0; i < 4; ++i) {
				w.key(i == 2 && fault == kOutOfOrder ? 0.5f : (i + 1) / 2, fault == kTimeSpline ? 3 : 2);
				w.scalar(i == 2 ? 4 : fault == kInvalidValue ? 1 : 0);
			}
			w.finish();
			w.tail("00111100");
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sample("Plate", light, 0.999f, value));
		TS_ASSERT_EQUALS(value.components[0], 0);
		TS_ASSERT(movie.sample("Plate", light, 1, value));
		TS_ASSERT_EQUALS(value.components[0], 4);
		TS_ASSERT(movie.sample("Plate", light, 1.5f, value));
		TS_ASSERT_EQUALS(value.components[0], 2);
	}

	void testTextureOffsetSubsetsAndSteppedResetAfterDuration() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 6, 7, 9, 14, 15, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (uint axes : {1U, 2U, 3U, 7U, 15U}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.texture(false, false, axes);
			TS_ASSERT(movie.parse(w.oneTarget(), error));
		}
		for (Fault fault : {kLateReset, kLateKey, kLateValue}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.texture(false, false, 7);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kLateReset);
		}
		MenuValue value;
		TS_ASSERT(movie.sampleTexture(0, 0x11000000, 5, value));
		TS_ASSERT_EQUALS(value.components[0], 0.75f);
	}

	void testUnflaggedGlobalScaleAndSingleVisibilityControls() {
		const byte scale[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 37, 38, 39};
		const byte hide[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kChannelType, kExternalTag}) {
			Writer w(fault);
			w.header(scale, ARRAYSIZE(scale));
			w.resource("Plate", "", 0, 2, 1, 1, 100000);
			w.type(0x6b070125830ef084ULL, 1);
			w.type(fault == kChannelType ? 0x9bf739c3aa0cb52dULL : 0x5da54d14fd6ff2e8ULL, 0x05000020);
			w.scalar(0);
			w.scalar(2);
			w.word(2);
			w.key(0, 2);
			w.scalar(1);
			w.key(3, 2);
			w.scalar(0);
			w.finish();
			w.tail(fault == kExternalTag ? "00111100" : "00110100");
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
			Writer h(fault);
			h.header(hide, ARRAYSIZE(hide));
			h.visibility("Plate", false);
			TS_ASSERT_EQUALS(movie.parse(h.oneTarget(), error), fault == kValid);
		}
	}

	void testTextureControlsCanShareASymbolAndStillBeSampledIndividually() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 6, 7, 9, 14, 15, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kExternalTag, kScrollBounds, kScrollValue, kExtraTextureKey, kWrongTexture, kTextureDefaults}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.texture(false, false, 31);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sampleTexture(0, 0x11000000, 2.5f, value));
		TS_ASSERT_EQUALS(value.components[0], 0.5f);
		TS_ASSERT(movie.sampleTexture(0, 0x12000000, 2.5f, value));
		TS_ASSERT_EQUALS(value.components[0], 2);
		TS_ASSERT(!movie.sampleResource(0, 0xfb7ba1a17d68db62ULL, 2.5f, value));
		TS_ASSERT(!movie.sample("Plate", 0xfb7ba1a17d68db62ULL, 2.5f, value));
		TS_ASSERT(!movie.sampleTexture(0, 0x17000000, 0, value));
		TS_ASSERT(!movie.sampleTexture(1, 0x11000000, 0, value));
		TS_ASSERT_EQUALS(value.components[0], 2);
		for (uint mask : {1U, 29U, 27U}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order), 2);
			w.texture(false, false, mask);
			w.resource("Plate", "", 8, 2, 0, 0);
			w.finish();
			w.tail("00111100");
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), mask == 1 || mask == 27);
		}
		TS_ASSERT(!movie.sampleTexture(0, 0x13000000, 0, value));
		TS_ASSERT(!movie.sampleTexture(1, 0x12000000, 0, value));
		Writer empty(kNoChannels);
		empty.header(order, ARRAYSIZE(order));
		empty.resource("Plate", "", 8, 2, 0, 0);
		empty.finish();
		empty.tail("00111100");
		TS_ASSERT(!movie.parse(empty.oneTarget(), error));
	}

	void testOverlayVisibilityAndAlphaFollowTheSameInterval() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 33, 34, 35, 36, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool fadeIn : {true, false}) {
			for (Fault fault : {kValid, kEarlyClear, kColorRGB, kColorAlpha, kColorDefaults}) {
				Writer w(fault);
				w.header(order, ARRAYSIZE(order));
				w.overlay(fadeIn);
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid || (!fadeIn && fault == kEarlyClear));
			}
			MenuValue value;
			TS_ASSERT(movie.sample("Plate", 0x7d913146e3037ec4ULL, 2.5f, value));
			TS_ASSERT_EQUALS(value.components[3], 0.5f);
			TS_ASSERT(movie.sample("Plate", 0x9c3c5c9dcb9e790eULL, 5, value));
			TS_ASSERT_EQUALS(value.boolean, !fadeIn);
		}
	}

	void testLookAtDistinguishesInheritedJointsFromEmptyOverrides() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 40, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kBadVersion, kLimitCount, kLimitValue, kJointName, kNestedSize, kNestedGroup,
		                    kNestedDuplicate, kNestedTag, kBadEmbedded, kBadSymbol, kExternalTag, kLookAtLink, kLookAtId}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 3);
			w.procedural(fault == kExternalTag ? "01101111" : "01101110", kHead);
			w.procedural("01101100", kInherited);
			w.procedural("01100100", kShortLook);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(3), error), fault == kValid);
		}
		TS_ASSERT_EQUALS(movie.resources().size(), 3U);
		if (movie.resources().size() != 3)
			return;
		const auto &r = movie.resources();
		TS_ASSERT_EQUALS(r[0].lookAtSourceJoint, "arm");
		TS_ASSERT_EQUALS(r[0].lookAt, "Person");
		TS_ASSERT_EQUALS(r[0].lookAtOffset.y, -2);
		TS_ASSERT(r[0].hasLookAtTargetJoint && r[0].lookAtTargetJoint.empty());
		TS_ASSERT(r[1].lookAtSourceJoint.empty());
		TS_ASSERT_EQUALS(r[1].lookAtTargetJoint, "back");
		TS_ASSERT(!r[2].hasLookAtTargetJoint);
		TS_ASSERT_EQUALS(r[2].lookAtParameters.size(), 6U);
		if (r[2].lookAtParameters.size() == 6)
			TS_ASSERT_EQUALS(r[2].lookAtParameters[4], 8);
	}

	void testPropsCanFollowAnActorsHandWithoutTheirOwnKeys() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool invalid : {false, true}) {
			Writer w(kNoScene);
			w.header(order, ARRAYSIZE(order), 1, 2);
			const uint first = 0;
			w.actorClip("one.anm", 0);
			w.target("Person", &first, 1);
			w.target("Pen", nullptr, 0, "Person", "hand", "01", 0.125f);
			// The two tags and the two target hashes follow the local pose.
			WRITE_LE_FLOAT32(w.data.data() + w.data.size() - 26, 0.6f);
			WRITE_LE_FLOAT32(w.data.data() + w.data.size() - 22, invalid ? 0.6f : 0.8f);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), !invalid);
		}
		if (movie.targets().size() == 2) {
			TS_ASSERT_EQUALS(movie.targets()[1].offset.x, 0.125f);
			TS_ASSERT_EQUALS(movie.targets()[1].rotation.z, 0.6f);
		}
	}

	void testVisibilityCanShowAnEmitterAfterAHiddenLeadIn() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool start : {false, true}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.visibility("Plate", true, start);
			TS_ASSERT(movie.parse(w.oneTarget(), error));
			MenuValue state;
			TS_ASSERT(movie.sampleResource(0, 0x9c3c5c9dcb9e790eULL, 0.2f, state));
			TS_ASSERT_EQUALS(state.boolean, !start);
			TS_ASSERT(movie.sampleResource(0, 0x9c3c5c9dcb9e790eULL, 1.1f, state));
			TS_ASSERT(state.boolean);
		}
	}

	void testColorFirstLightSequenceAllowsGainOnlyForLights() {
		const byte lights[] = {0, 1, 2, 3, 4, 5, 33, 34, 8, 35, 36, 6, 7, 9, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kColorRGB, kColorAlpha}) {
			Writer w(fault);
			w.header(lights, ARRAYSIZE(lights));
			w.color(true);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		MenuValue v;
		TS_ASSERT(movie.sample("Plate", 0x2718db2f25907aeeULL, 2, v));
		TS_ASSERT_EQUALS(v.components[2], 3);
	}

	void testSequenceWithOnlyVerticalTextureMotion() {
		const byte props[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 21, 22, 14, 15, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		Writer w(kScrollAxis);
		w.header(props, ARRAYSIZE(props));
		w.texture(true);
		TS_ASSERT(movie.parse(w.oneTarget(), error));
		MenuValue v;
		TS_ASSERT(movie.sampleTexture(0, 0x12000000, 0, v));
	}

	void testEyeControlsCanBeDisabledInAnActorsIdle() {
		const byte actor[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		Writer w(kValid);
		w.header(actor, ARRAYSIZE(actor), 2);
		w.procedural("01100110", kEyeOff);
		w.procedural("01100110", kEyeOff);
		TS_ASSERT(movie.parse(w.oneTarget(2), error));
	}

	void testAttachedActorsResolveForwardParentsAndRejectBrokenChains() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		const uint first = 0, second = 1;
		auto make = [&](const char *parent, const char *joint, const char *tags, bool anchor) {
			Writer w(anchor ? kValid : kNoScene);
			w.header(order, ARRAYSIZE(order), 2, anchor ? 3 : 2);
			w.actorClip("one.anm", 0);
			w.actorClip("two.anm", 0);
			w.target("Prop", &first, 1, parent, joint, tags);
			if (anchor)
				w.target("Deck", nullptr, 0);
			w.target("Person", &second, 1, anchor ? "Deck" : "", anchor ? "root" : "", anchor ? "01" : "10");
			return ChoreDefinition{"example.chore", w.data};
		};
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(make("Person", "hand", "01", false), error));
		TS_ASSERT(movie.scene().empty());
		TS_ASSERT(movie.parse(make("Person", "hand", "00", true), error));
		TS_ASSERT(!movie.parse(make("Missing", "hand", "01", true), error));
		TS_ASSERT(!movie.parse(make("Person", "", "01", true), error));
		TS_ASSERT(!movie.parse(make("Person", "hand", "11", true), error));
		TS_ASSERT(!movie.parse(make("", "", "10", false), error));
		if (movie.targets().size() == 3) {
			TS_ASSERT_EQUALS(movie.targets()[0].parent, "Person");
			TS_ASSERT_EQUALS(movie.targets()[0].joint, "hand");
			TS_ASSERT(movie.targets()[1].resources.empty());
		}
		for (bool cycle : {false, true}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order), 2, cycle ? 2 : 3);
			w.actorClip("one.anm", 0);
			w.actorClip("two.anm", 0);
			w.target("Prop", &first, 1, "person", "hand", "01");
			w.target("Person", &second, 1, cycle ? "Prop" : "", cycle ? "root" : "", cycle ? "01" : "10");
			if (!cycle)
				w.target("Unused", nullptr, 0);
			TS_ASSERT(!movie.parse(ChoreDefinition{"example.chore", w.data}, error));
		}
	}

	void testActorProceduralContributionHasCheckedEmbeddedRecord() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kBadSymbol, kBadEmbedded, kExternalTag}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2);
			w.actorClip("one.anm", 0);
			w.procedural(fault == kExternalTag ? "00101100" : "01101100");
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
		}
	}

	void testActorSpeechHoldsTwoSeparateIntervals() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kSpeechFlags, kSpeechTime, kSpeechGain, kNoScene}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("123.langres", fault == kSpeechFlags ? 0x301 : 0x300);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		if (movie.resources().empty())
			return;
		TS_ASSERT_EQUALS(movie.resources()[0].type, CinematicResource::kLanguage);
		TS_ASSERT_EQUALS(movie.resources()[0].flags, 0x300U);
		float time = 0;
		TS_ASSERT(movie.localTime(0, 0.5f, time));
		TS_ASSERT_EQUALS(time, 0.5f);
		TS_ASSERT(!movie.localTime(0, 1, time));
		TS_ASSERT(!movie.localTime(0, 2, time));
		TS_ASSERT(movie.localTime(0, 3.75f, time));
		TS_ASSERT_EQUALS(time, 0.75f);
	}

	void testActorAnimationWithEmptyNestedSetAndGroupWeights() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kNestedSize}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("walk.anm", 0, true);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		Writer sound(kValid);
		sound.header(order, ARRAYSIZE(order));
		sound.sound();
		TS_ASSERT(!movie.parse(sound.oneTarget(), error));
		if (movie.resources().empty())
			return;
		TS_ASSERT_EQUALS(movie.resources()[0].type, CinematicResource::kAnimation);
		TS_ASSERT_EQUALS(movie.resources()[0].weights.size(), 1U);
		TS_ASSERT_EQUALS(movie.resources()[0].weights[0].value, -2);
	}

	void test_scene_tracks_accept_joint_offsets_with_or_without_a_source() {
		byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (Fault fault : {kValid, kJointName, kLimitValue, kLimitCount, kNestedSize, kExternalTag}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 3, 1);
			w.procedural("01100100", kInherited);
			w.procedural("01000100", kHead);
			w.procedural(fault == kExternalTag ? "01111100" : "01101100");
			const uint ids[] = {0, 1, 2};
			w.target("watcher", ids, 3);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
			if (movie.resources().size() == 3) {
				TS_ASSERT_EQUALS(movie.resources()[0].lookAtTargetJoint, "back");
				TS_ASSERT_EQUALS(movie.resources()[1].lookAtSourceJoint, "hand");
				TS_ASSERT_EQUALS(movie.resources()[1].lookAtParameters.size(), 6U);
			}
		}
	}

	void testSequenceInterpolatesPoseAcrossTheVisibleCut() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (float start : {-0.25f, -121.0f}) {
			Writer w(kValid);
			w.poseMode = 2;
			w.header(order, ARRAYSIZE(order));
			w.pose("plate blocking", start, 6.0f);
			Cinematic movie;
			Diagnostic error;
			const bool ok = movie.parse(w.oneTarget(), error);
			TSM_ASSERT(error.detail.c_str(), ok == (start > -120));
			if (ok) {
				MenuValue pose;
				TS_ASSERT(movie.sample("plate", 0xa1fb3b4404d8c439ULL, 0, pose));
				TS_ASSERT_DELTA(pose.components[0], 2.6f, .0001f);
			}
		}
	}

	void testSequencePhonemeHandleHoldsWithEitherDiscreteOrLinearMarker() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 24, 25, 26, 37, 38, 39};
		for (uint marker : {1, 2, 3}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order), 2);
			w.actorClip("person.anm", 0);
			w.resource("Plate", "", 8, 2, 1, 1);
			w.type(0xee65a936c01e9c9aULL, 1);
			w.type(0x1641e320e6ab658dULL, 0x05000020);
			w.word(0, 2);
			w.word(1);
			w.key(2, marker);
			w.text("talk.ptable");
			w.finish();
			w.tail();
			Cinematic movie;
			Diagnostic error;
			const bool ok = movie.parse(w.oneTarget(2), error);
			TSM_ASSERT(error.detail.c_str(), ok == (marker <= 2));
			if (ok) {
				MenuValue value;
				TS_ASSERT(movie.sample("Plate", 0x1641e320e6ab658dULL, 3, value));
				TS_ASSERT_EQUALS(value.string, "talk.ptable");
			}
		}
	}

	void testActorCanCombineNestedClipsWithAnEmptyPropertySet() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (Fault fault : {kValid, kNestedSize}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("combine.chore", 0, true, true);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
			if (fault == kValid) {
				float time = -1;
				TS_ASSERT(movie.localTime(0, 3.5f, time));
				TS_ASSERT_EQUALS(time, .5f);
			}
		}
	}

	void testTrimmedAnimationRejectsAnUnboundedTrailingCurve() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (float end : {14.0f, 125.0f}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("move.anm", 0);
			WRITE_LE_FLOAT32(w.data.data() + w.firstTime + 3 * 13, end);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), end == 14);
		}
	}

	void testSingleKeyCanHoldAnActorPoseForItsEntireInterval() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.idleClip("still.anm", 2, 1, 1, false, 5);
		Cinematic movie;
		Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), movie.parse(w.oneTarget(), error));
		float time = -1;
		TS_ASSERT(movie.localTime(0, 0, time));
		TS_ASSERT_EQUALS(time, 1);
		TS_ASSERT(!movie.localTime(0, 5, time));
	}

	void testNestedSequenceKeepsIntermediateKeysInsideInactiveGap() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.actorClip("move.chore", 0, false, true);
		WRITE_LE_FLOAT32(w.data.data() + w.firstTime + 2 * 13 + 9, .375f);
		Cinematic movie;
		Diagnostic error;
		TSM_ASSERT(error.detail.c_str(), movie.parse(w.oneTarget(), error));
		float time = -1;
		TS_ASSERT(!movie.localTime(0, 1.25f, time));
		TS_ASSERT(movie.localTime(0, 3.25f, time));
		TS_ASSERT_EQUALS(time, .25f);
	}

	void test_scene_holds_a_late_first_pose_and_accepts_trimmed_joint_tracks() {
		byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (uint i = 0; i < 4; ++i) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("wave.anm", 0);
			const uint index = 0;
			w.target("sleeve", &index, 1, "actor", "wrist", i == 3 ? "11" : i == 1 ? "00" : "01");
			WRITE_LE_FLOAT32(w.data.data() + w.firstTime, i == 0 ? .25f : -2.0f);
			if (i)
				WRITE_LE_FLOAT32(w.data.data() + w.firstInterval, i == 2 ? -121.0f : -1.5f);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), i < 2);
			if (!i) {
				float sample = -1;
				TS_ASSERT(movie.localTime(0, .125f, sample));
				TS_ASSERT_EQUALS(sample, 0);
			}
		}
	}

	void test_scene_prop_can_be_bound_to_a_wrist_on_the_ordinary_track() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (const auto *tags : {"10", "11"}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("wave.anm", 0);
			const uint index = 0;
			w.target("sleeve", &index, 1, "actor", "wrist", tags);
			Cinematic movie;
			Diagnostic error;
			const bool ok = movie.parse(ChoreDefinition{"example.chore", w.data}, error);
			TS_ASSERT_EQUALS(ok, tags[1] == '0');
			if (ok) {
				TS_ASSERT_EQUALS(movie.targets()[0].parent, "actor");
				TS_ASSERT_EQUALS(movie.targets()[0].joint, "wrist");
			}
		}
	}

	void test_scene_clips_declare_only_the_track_groups_they_need() {
		byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kBadVersion, kWrongPrefix, kBadMode, kChannelType}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2, 2);
			w.camera();
			w.actorClip("42.langres", 768);
			const uint camera = 0, actor = 1;
			w.target("stage.scene", &camera, 1);
			w.target("actor", &actor, 1);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
		}
		const uint index = 0;
		for (uint change : {0U, 1U, 2U}) {
			Writer w(kValid);
			byte table[ARRAYSIZE(order)];
			memcpy(table, order, sizeof(table));
			if (change == 1)
				table[11] = table[10]; // Duplicate descriptor.
			if (change == 2) {
				table[11] = 11;
				table[12] = 12;
				table[13] = 13; // Lip group instead of strings.
			}
			w.header(table, ARRAYSIZE(table));
			w.camera();
			w.target("stage.scene", &index, 1);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), change == 0);
		}
	}

	void testSequenceCanSpecifyEyeTargetsWithoutEditorMetadata() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 41, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kInvalidValue, kLimitCount, kLimitValue, kJointName}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2);
			w.procedural("01100100", kEyeLook, 50, true);
			w.procedural("01100100", kFaceLook, 50, true);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
		}
		if (movie.resources().size() == 2) {
			TS_ASSERT_EQUALS(movie.resources()[0].lookAt, "Person");
			TS_ASSERT_EQUALS(movie.resources()[1].lookAtOffset.z, 3);
		}
	}

	void testSequenceCarriesInlinePhonemesAndAStationaryProp() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 41, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (bool bad : {false, true}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order), 2, 2);
			w.actorClip("person.anm", 0);
			w.resource("Person", "", 8, 2, 1, 1);
			w.type(0xda3d01bdbecede15ULL, 1);
			w.type(0x5838ddbed0b5f83dULL, 0x05000020);
			for (uint i = 0; i < 2; ++i) {
				w.hash(0x5ca5959f3bc916c7ULL);
				w.word(0, 3);
				w.scalar(1);
			}
			w.word(1);
			w.key(1);
			w.hash(Telltale::Preferences::hash("aa", 2));
			w.scalar(0.1f);
			w.scalar(0.2f);
			w.scalar(0.1f);
			w.scalar(bad ? 2 : 1);
			w.finish();
			w.tail("00111100");
			const uint first[] = {0, 1};
			w.target("Person", first, 2, "", "", "01");
			w.target("Prop", nullptr, 0, "Person", "hand", "01", 0.5f);
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), !bad);
		}
		if (movie.resources().size() == 2) {
			TS_ASSERT(movie.resources()[1].lips.active(1.2f));
			TS_ASSERT(!movie.resources()[1].lips.active(1.5f));
		}
	}

	void testHintStyleLayoutsKeepLipDefaultsAndSteppedExpressions() {
		const byte orders[][20] = {
			{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 37, 38, 39},
			{0, 1, 2, 3, 4, 5, 11, 12, 8, 13, 14, 15, 16, 6, 7, 9, 10, 37, 38, 39}
		};
		Cinematic movie;
		Diagnostic error;
		for (const auto &order : orders) {
			for (float time : {-43.f, 1.f, 99.f, 150.f}) {
				Writer w(kValid);
				w.header(order, ARRAYSIZE(order));
				w.style(false, time);
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), time <= 125);
			}
			for (uint flags : {0x03000000u, 0x03000001u}) {
				Writer w(kValid);
				w.header(order, ARRAYSIZE(order));
				w.style(true, 1, flags);
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), flags == 0x03000000);
			}
			for (Fault fault : {kValid, kNoStyle, kWrongStyle, kUnsupportedLips}) {
				Writer w(fault);
				w.header(order, ARRAYSIZE(order), 2);
				w.actorClip("42.langres", 0x100);
				w.style();
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
			}
			MenuValue value;
			TS_ASSERT(movie.sample("Plate", 0x3a19c2cc84e6a163ULL, 0, value));
			TS_ASSERT_EQUALS(value.string, "neutral");
			TS_ASSERT(movie.sample("Plate", 0x16637976bee9313dULL, 2, value));
			TS_ASSERT_EQUALS(value.string, "surprise");
		}
	}

	void testEntranceTrackCanReenableAnExitTrigger() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 21, 22, 23, 37, 38, 39};
		const uint64 enabled = 0xc29a3430ddc312eaULL;
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.visibility("plate", true, true, enabled);
		Diagnostic error;
		Cinematic movie;
		TSM_ASSERT(error.detail.c_str(), movie.parse(w.oneTarget(), error));
		MenuValue value;
		TS_ASSERT(movie.sample("plate", enabled, .5f, value));
		TS_ASSERT(!value.boolean);
		TS_ASSERT(movie.sample("plate", enabled, 1, value));
		TS_ASSERT(value.boolean);
	}

	void testInterfaceBlockingWithReducedTypeTable() {
		Writer w(kValid);
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		w.header(order, ARRAYSIZE(order));
		w.pose();
		const uint indices[] = {0};
		w.target("Plate", indices, 1);
		Diagnostic error;
		Cinematic parsed;
		MenuValue value;
		ChoreDefinition source{"example.chore", w.data};
		TS_ASSERT(parsed.parse(source, error));
		TS_ASSERT(parsed.sample("Plate", 0xa1fb3b4404d8c439ULL, 1, value));
		TS_ASSERT_EQUALS(value.components[0], 9);
		source.bytes[8 + 12 * 10] ^= 1;
		TS_ASSERT(!parsed.parse(source, error));
		TS_ASSERT_EQUALS(parsed.duration(), 5);
	}

	void testInterfaceScrollHasOneUVChannelAndCheckedPropertySet() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 21, 22, 23, 14, 15, 33, 34, 35, 36, 10, 37, 38, 39};
		auto make = [&](Fault fault, bool nested) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 3);
			w.texture(true, nested);
			w.color(false);
			w.sound();
			return w.oneTarget(3);
		};
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(make(kValid, false), error));
		if (!movie.parse(make(kValid, true), error)) {
			TS_FAIL(error.detail.c_str());
			return;
		}
		const uint64 source = 0xfb7ba1a17d68db62ULL;
		MenuValue value;
		TS_ASSERT(movie.sample("plate", source, 2.5f, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kFloat);
		TS_ASSERT_EQUALS(value.components[0], -0.5f);
		Common::String name;
		TS_ASSERT(!movie.texture("plate", source, 2, name));
		TS_ASSERT_EQUALS(movie.resources()[2].type, CinematicResource::kSound);
		float time = 0;
		TS_ASSERT(movie.localTime(2, 1.25f, time));
		TS_ASSERT_EQUALS(time, 0.25f);
		TS_ASSERT(!movie.localTime(2, 1.5f, time));
		TS_ASSERT(movie.sampleResource(2, 0xa3795043d4771e81ULL, 1.25f, value));
		TS_ASSERT_EQUALS(value.components[0], 0.5f);
		for (Fault fault : {kBadVersion, kWrongTexture, kScrollBounds, kScrollAxis, kScrollValue,
		                   kExtraTextureKey, kNestedSize, kNestedGroup, kNestedTag, kColorAlpha, kColorRGB,
		                   kPitchRange, kTimeEnd, kTextureDefaults, kColorDefaults, kNoChannels, kNoKeys}) {
			TSM_ASSERT(Common::String::format("Fault %u", fault).c_str(), !movie.parse(make(fault, true), error));
		}
		TS_ASSERT(!movie.parse(make(kExternalTag, false), error));
		TS_ASSERT(movie.sample("plate", source, 0, value));
		TS_ASSERT_EQUALS(value.components[0], 1);
	}

	void testInterfaceBackgroundColorAndExternalResourceRestrictions() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 21, 22, 23, 33, 34, 35, 36, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.color(false);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(), error));
		Writer sound(kValid);
		sound.header(order, ARRAYSIZE(order));
		sound.sound();
		TS_ASSERT(!movie.parse(sound.oneTarget(), error));
		MenuValue value;
		TS_ASSERT(movie.sample("plate", 0x7d913146e3037ec4ULL, 1.5f, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kColor);
		TS_ASSERT_EQUALS(value.components[2], 0.75f);
		TS_ASSERT_EQUALS(value.components[3], 0.25f);
	}

	void testInterfaceLightGainDoesNotExtendAlphaOrEnableUndeclaredTracks() {
		byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 21, 22, 14, 15, 16, 10, 23, 33, 34, 35, 36, 37, 38, 39};
		auto make = [&](Fault fault) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 2);
			w.color(true);
			w.texture();
			return w.oneTarget(2);
		};
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(make(kValid), error));
		SWAP(order[15], order[16]);
		TS_ASSERT(movie.parse(make(kValid), error));
		TS_ASSERT(!movie.parse(make(kColorAlpha), error));
		TS_ASSERT(!movie.parse(make(kColorRGB), error));
		Writer pose(kValid);
		pose.header(order, ARRAYSIZE(order));
		pose.pose();
		TS_ASSERT(!movie.parse(pose.oneTarget(), error));
		SWAP(order[14], order[15]);
		TS_ASSERT(!movie.parse(make(kValid), error));
		MenuValue value;
		TS_ASSERT(movie.sample("plate", 0x2718db2f25907aeeULL, 1, value));
		TS_ASSERT_EQUALS(value.components[2], 1.5f);
		TS_ASSERT_EQUALS(value.components[3], 0.5f);
		Common::String name;
		TS_ASSERT(movie.texture("plate", 0xfb7ba1a17d68db62ULL, 2, name));
		TS_ASSERT_EQUALS(name, "paper.d3dtx");
	}

	void testInterfaceSelectionWithTextureSwitchAndSound() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 6, 7, 14, 15, 16, 9, 23, 10, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 2);
		w.texture();
		w.sound();
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(2), error));
		Common::String name;
		TS_ASSERT(movie.texture("plate", 0xfb7ba1a17d68db62ULL, 1, name));
		TS_ASSERT_EQUALS(name, "map.d3dtx");
		TS_ASSERT(movie.activeInterval(1, 1.125f));
		Writer scroll(kValid);
		scroll.header(order, ARRAYSIZE(order));
		scroll.texture(true);
		TS_ASSERT(!movie.parse(scroll.oneTarget(), error));
	}

	void testTextAnimationsWithoutAKeyframedVectorDescriptor() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 37, 38, 39};
		const uint64 textScale = 0x9808c3612c17497cULL;
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kChannelType, kPackedPadding}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.packedScale(fault == kChannelType ? 0xa055586a6075983cULL : textScale);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sample("plate", textScale, 1, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kVector);
		TS_ASSERT_EQUALS(value.components[1], 2);
	}

	void testTextColorSharesTheCameraAndColorLayout() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kNoKeys, kColorRGB, kColorAlpha, kColorDefaults}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.color(false, false, false, true);
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sample("plate", 0xa055586a6075983cULL, 2, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kColor);
		TS_ASSERT_EQUALS(value.components[3], 0);
	}

	void testInterfaceScaleUsesMenuTimeRanges() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27, 28, 29, 30, 31, 32, 10, 21, 22, 23, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kPackedPadding}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.packedScale();
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		MenuValue value;
		TS_ASSERT(movie.sample("plate", 0x8535a38d15763109ULL, 0, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kVector);
		TS_ASSERT_EQUALS(value.components[1], 1);
		TS_ASSERT(movie.sample("plate", 0x8535a38d15763109ULL, 1, value));
		TS_ASSERT_EQUALS(value.components[1], 2);
	}

	void testInterfaceTerminalHandleClearsIdleChore() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 21, 22, 23, 27, 28, 29, 30, 31, 32, 10, 17, 18, 19, 20, 37, 38, 39};
		Cinematic movie;
		Diagnostic error;
		for (Fault fault : {kValid, kNonemptyEnd, kEarlyClear}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.idle();
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
		}
		MenuValue value;
		const uint64 idle = 0x1a23907d9f49150bULL;
		const auto *first = movie.heldKey(0, idle, 0);
		const auto *last = movie.heldKey(0, idle, 3);
		TS_ASSERT(first && first->time == 1 && first->value.string == "idle.chore");
		TS_ASSERT(first == movie.heldKey(0, idle, 2.999f));
		TS_ASSERT(last && last->time == 3 && last->value.string.empty());
		TS_ASSERT(!movie.heldKey(1, idle, 2));
		TS_ASSERT(!movie.heldKey(0, 0, 2));
		TS_ASSERT(movie.sample("plate", 0x1a23907d9f49150bULL, 2, value));
		TS_ASSERT_EQUALS(value.string, "idle.chore");
		TS_ASSERT(movie.sample("plate", 0x1a23907d9f49150bULL, 3, value));
		TS_ASSERT(value.string.empty());
	}

	void testSharedClipKeepsSignedIntervalsAndAuthoredResets() {
		Cinematic movie;
		Diagnostic error;
		if (!movie.parse(Writer(kValid).build(), error)) {
			TS_FAIL(error.detail.c_str());
			return;
		}
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(movie.duration(), 5);
		TS_ASSERT_EQUALS(movie.scene(), "stage.scene");
		TS_ASSERT_EQUALS(movie.resources().size(), 6U);
		TS_ASSERT_EQUALS(movie.targets().size(), 3U);
		TS_ASSERT_EQUALS(movie.targets()[1].parent, "sign");
		TS_ASSERT_EQUALS(movie.targets()[1].resources[2], 3U);
		TS_ASSERT_EQUALS(movie.targets()[2].resources[0], 3U);
		const CinematicResource &clip = movie.resources()[3];
		TS_ASSERT_EQUALS(clip.type, CinematicResource::kChore);
		TS_ASSERT_EQUALS(clip.name, "Turn.chore");
		TS_ASSERT_EQUALS(clip.reference, "turn.chore");
		TS_ASSERT_EQUALS(clip.weights.size(), 1U);
		TS_ASSERT_EQUALS(clip.weights[0].name, "hand");
		TS_ASSERT_EQUALS(clip.weights[0].value, -1);
		TS_ASSERT_EQUALS(movie.resources()[5].module, "aim.prop");
		TS_ASSERT_EQUALS(clip.intervals.size(), 2U);
		TS_ASSERT_EQUALS(clip.intervals[0].start, -0.125f);
		TS_ASSERT(clip.intervals[0].looping);
		TS_ASSERT(!clip.intervals[1].looping);
		TS_ASSERT_EQUALS(clip.intervals[1].offset, 1);
		TS_ASSERT(movie.activeInterval(3, -0.125f) == &clip.intervals[0]);
		TS_ASSERT(!movie.activeInterval(3, 2));
		TS_ASSERT(movie.activeInterval(3, 3) == &clip.intervals[1]);
		TS_ASSERT(!movie.activeInterval(3, 5));
		TS_ASSERT(!movie.activeInterval(6, 0));
		TS_ASSERT(!movie.activeInterval(1, 0));
		float time = -1;
		TS_ASSERT(movie.localTime(3, 0.5f, time));
		TS_ASSERT_EQUALS(time, 1);
		TS_ASSERT(movie.localTime(3, 1.000005f, time));
		TS_ASSERT_EQUALS(time, 2);
		TS_ASSERT(movie.localTime(3, 1.00001f, time));
		TS_ASSERT_EQUALS(time, 0);
		TS_ASSERT(movie.localTime(3, 3.5f, time));
		TS_ASSERT_EQUALS(time, 1.5f);
		TS_ASSERT(!movie.localTime(3, 2.5f, time));
		TS_ASSERT(!movie.localTime(5, 1, time));
		TS_ASSERT_EQUALS(time, 1.5f);
		MenuValue value;
		TS_ASSERT(movie.sampleResource(3, 0x4bd6a30fa6dcd355ULL, 0.5f, value));
		TS_ASSERT_EQUALS(value.components[0], 0.5f);
		TS_ASSERT_EQUALS(movie.resources()[5].type, CinematicResource::kProcedural);
	}

	void testEmptyChoresRetainAuthoredDurationButNeverHaveTargets() {
		const byte order[] = {0, 1, 2, 3};
		for (float duration : {0.0f, 6.34f, -1.0f}) {
			Writer w(kValid);
			w.duration = duration;
			w.header(order, ARRAYSIZE(order), 0, 0);
			Cinematic movie;
			Diagnostic error;
			ChoreDefinition empty{"example.chore", w.data};
			TS_ASSERT_EQUALS(movie.parse(empty, error), duration >= 0);
			if (duration < 0)
				continue;
			TS_ASSERT_EQUALS(movie.duration(), duration);
			TS_ASSERT(movie.targets().empty() && movie.resources().empty());
			Common::String camera;
			TS_ASSERT(!movie.activeCamera(0, camera));
			empty.bytes.push_back(0);
			TS_ASSERT(!movie.parse(empty, error));
		}
		for (Fault fault : {kValid, kBadVersion, kNoScene}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), fault == kValid ? 1 : 0, 0);
			Cinematic movie;
			Diagnostic error;
			const ChoreDefinition clip{"example.chore", w.data};
			TS_ASSERT(!movie.parse(clip, error));
		}
	}

	void testSequenceHeaderAcceptsOnlyBinarySceneFlagAndExactNestedSet() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		const uint index = 0;
		for (char flag : {'0', '1', '2'}) {
			for (uint size : {0U, 28U, 24U}) {
				Writer w(kValid);
				w.sceneFlag = flag;
				w.headerPropertySize = size;
				w.header(order, ARRAYSIZE(order));
				w.camera();
				w.target("stage.scene", &index, 1);
				Cinematic movie;
				Diagnostic error;
				const ChoreDefinition clip{"example.chore", w.data};
				TS_ASSERT_EQUALS(movie.parse(clip, error), flag != '2' && size != 24);
			}
		}
	}

	void testFacialIdleCanBeSetOrClearedIndependentlyOfBodyAnimation() {
		const uint64 face = 0x066fa99e785587beULL;
		const byte order[] = {0, 1, 2, 3, 4, 5, 17, 18, 8, 19, 20, 37, 38, 39};
		for (bool clear : {false, true}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.resource("plate", "", 8, 2, 1, 1);
			w.type(0xe2acf7cebea09992ULL, 1);
			w.type(face, 0x05000020);
			w.word(0, 4);
			w.word(1);
			w.key(.25f);
			w.text("");
			w.text(clear ? "" : "squint.chore");
			w.finish();
			w.tail();
			Cinematic movie;
			Diagnostic error;
			TSM_ASSERT(error.detail.c_str(), movie.parse(w.oneTarget(), error));
			const auto *idle = movie.heldKey(0, face, .5f);
			TS_ASSERT(idle);
			if (idle)
				TS_ASSERT_EQUALS(idle->value.string, clear ? "" : "squint.chore");
			TS_ASSERT(!movie.heldKey(0, 0x1a23907d9f49150bULL, .5f));
		}
	}

	void testEditorSettingsDoNotDisableAnimationOrActivateDisabledKeys() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (const char *tags : {"00100101", "00101101", "00000100", "00001100", "00200100", "0010010X"}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.motionTags = tags;
			w.actorClip("jump.anm", 0);
			Cinematic movie;
			Diagnostic error;
			const bool valid = tags[2] != '2' && tags[7] != 'X';
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), valid);
			if (valid) {
				float time;
				TS_ASSERT_EQUALS(movie.localTime(0, .5f, time), tags[2] == '1');
			}
		}
	}

	void testRetargetedSpeechNeedsBothSourceIdsAndOneMatchingId() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (uint change = 0; change < 5; ++change) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("123.langres", 768);
			ChoreDefinition clip = w.oneTarget();
			byte *ids = clip.bytes.data() + clip.bytes.size() - 16;
			WRITE_LE_UINT64(ids, change == 0 || change == 1 ? Telltale::Preferences::hash("plate", 5) : 1);
			WRITE_LE_UINT64(ids + 8, change == 1 || change == 3 ? 2 : change == 4 ? 0 : Telltale::Preferences::hash("example.chore", 13));
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(clip, error), change < 3);
			if (change < 3 && !movie.targets().empty())
				TS_ASSERT_EQUALS(movie.targets()[0].name, "Plate");
		}
	}

	void testAttachmentOptionsWithoutParentDoNotAttachAnActor() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		const uint index = 0;
		for (const char *options : {"00", "01", "10", "11", "1x", "20"}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.camera();
			w.target("stage.scene", &index, 1, "", "", options);
			Cinematic movie;
			Diagnostic error;
			const ChoreDefinition clip{"example.chore", w.data};
			TS_ASSERT_EQUALS(movie.parse(clip, error), options[0] != '2' && options[1] != 'x');
			if (!movie.targets().empty())
				TS_ASSERT(movie.targets()[0].parent.empty());
		}
	}

	void testActorSoundCanHaveIndependentFadesAndRepeatedCues() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (Fault fault : {kValid, kSpeechTime}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			w.actorClip("tap.wav", 0);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
			if (fault == kValid) {
				TS_ASSERT(movie.activeInterval(0, 0.25f));
				TS_ASSERT(!movie.activeInterval(0, 2));
				TS_ASSERT(movie.activeInterval(0, 3.5f));
				MenuValue value;
				TS_ASSERT(movie.sampleResource(0, 0x9bd341586e7fb5f6ULL, 3.875f, value));
				TS_ASSERT_EQUALS(value.components[0], 0.875f);
			}
		}
	}

	void testSpeechCanCarryGroupWeights() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.motionTags = "00100101";
		w.actorClip("456.langres", 0x300);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(), error));
		if (!movie.resources().empty())
			TS_ASSERT_EQUALS(movie.resources()[0].weights.size(), 2U);
	}

	void testProceduralControlWithoutAnIntervalIsInactive() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 41, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order));
		w.procedural("01100100", kPlain, 1, false, true);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(), error));
		TS_ASSERT(!movie.activeInterval(0, 1));
	}

	void testSoundMayRunPastACutButMustStartInsideIt() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (float duration : {3.5f, 3.0f}) {
			Writer w(kValid);
			w.duration = duration;
			w.header(order, ARRAYSIZE(order));
			w.actorClip("bell.wav", 0);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), duration > 3);
			if (duration > 3) {
				TS_ASSERT_EQUALS(movie.duration(), duration);
				TS_ASSERT(movie.activeInterval(0, 3.25f));
			}
		}
	}

	void testSceneAnimationCanShareAHeldTimeBetweenSpans() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		Writer w(kValid);
		w.constantTime = true;
		w.header(order, ARRAYSIZE(order));
		w.actorClip("still.anm", 0);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(), error));
		float time = -1;
		TS_ASSERT(movie.localTime(0, 0.5f, time));
		TS_ASSERT(!movie.localTime(0, 1.5f, time));
		TS_ASSERT(movie.localTime(0, 3.5f, time));
		TS_ASSERT_EQUALS(time, 0);
	}

	void testSceneCameraIsIndependentOfOverlayOrder() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		const uint primary = 0, overlay = 1;
		for (bool first : {false, true}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order), 2, 2);
			w.camera();
			w.camera("map.scene", true);
			if (first)
				w.target("map.scene", &overlay, 1);
			w.target("stage.scene", &primary, 1);
			if (!first)
				w.target("map.scene", &overlay, 1);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT(movie.parse({"example.chore", w.data}, error));
			Common::String name;
			TS_ASSERT(movie.activeCamera(4, name));
			TS_ASSERT_EQUALS(name, "side");
			MenuValue value;
			TS_ASSERT(movie.sample("map.scene", 0x38d71a4440796addULL, 4, value));
			TS_ASSERT_EQUALS(value.string, "example.chore:map");
		}
	}

	void testEmptyHandleAndStringControlsCanOmitKeyDescriptors() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 17, 18, 19, 37, 38, 39};
		for (uint kind : {0U, 1U, 2U, 3U}) {
			const bool idle = kind < 2;
			const bool keyed = kind & 1;
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.resource("plate", "", 8, 1, 1, 1);
			w.type(idle ? 0xe2acf7cebea09992ULL : 0x72d57a55d36d2c57ULL, 1);
			w.type(idle ? 0x1a23907d9f49150bULL : 0x16637976bee9313dULL, idle ? 0x05000020 : 0x05001020);
			w.word(0, idle ? 4 : 2);
			w.word(keyed ? 1 : 0);
			if (keyed) {
				w.key(0);
				if (idle)
					w.text("");
				w.text(idle ? "wait.chore" : "neutral");
			}
			w.finish();
			w.tail();
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), !keyed);
		}
	}

	void testRenderDelayDoesNotExtendTheAuthoredTimeline() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (uint32 delay : {30U, 0xffffffffU}) {
			Writer w(kValid);
			w.renderDelay = delay;
			w.header(order, ARRAYSIZE(order));
			w.actorClip("turn.anm", 0);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), delay == 30);
			if (delay == 30) {
				TS_ASSERT_EQUALS(movie.duration(), w.duration);
				TS_ASSERT_EQUALS(movie.renderDelay(), 30U);
			}
		}
	}

	void testInlineSpeechMayReplaceAnEmptyControlButNeverAnotherVoice() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 41, 37, 38, 39};
		for (uint flags : {0x03000000U, 0x03000001U, 0x05000021U, 0x05000020U, 0x03000002U}) {
			for (bool conflict : {false, true}) {
				Writer w(kValid);
				w.header(order, ARRAYSIZE(order));
				w.resource("plate", "", 8, 1, 2, 1);
				w.type(0xda3d01bdbecede15ULL, 2);
				for (uint i = 0; i < 2; ++i) {
					w.type(i && flags == 0x05000020 ? 0x897169e25d17f0a4ULL : 0x5838ddbed0b5f83dULL, i ? flags : 0x05000020);
					for (uint j = 0; j < 2; ++j) {
						w.hash(0x5ca5959f3bc916c7ULL);
						w.word(0, 3);
						w.scalar(1);
					}
					w.word(i || conflict ? 1 : 0);
					if (i || conflict) {
						w.key(1);
						w.hash(Telltale::Preferences::hash("aa", 2));
						for (float v : {0.1f, 0.2f, 0.1f, 1.f})
							w.scalar(v);
					}
				}
				w.finish();
				w.tail("00111100");
				Cinematic movie;
				Diagnostic error;
				const bool valid = !conflict && flags != 0x03000002;
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), valid);
				if (!movie.resources().empty())
					TS_ASSERT(movie.resources()[0].lips.active(1.1f));
			}
		}
	}

	void testLayerChangesUseSignedValuesAndSteppedKeys() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 42, 43, 44, 37, 38, 39};
		const uint64 layer = 0xbbf9e1833857e778ULL;
		for (uint mode : {1U, 2U}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.resource("plate", "", 8, 1, 1, 1);
			w.type(0x4492c4cea3c7d14dULL, 1);
			w.type(layer, 0x05000020);
			w.word(0);
			w.word(10);
			w.word(2);
			w.key(1, mode);
			w.word(20);
			w.key(3);
			w.word(0xffffffffU);
			w.finish();
			w.tail();
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), mode == 1);
			if (mode == 1) {
				MenuValue value;
				TS_ASSERT(movie.sample("Plate", layer, 2.99f, value));
				TS_ASSERT_EQUALS(value.integer, 20);
				TS_ASSERT(movie.sample("Plate", layer, 3, value));
				TS_ASSERT_EQUALS(value.integer, -1);
			}
		}
	}

	void testMeshAndOneShotReferencesValidateTypeAndMember() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 45, 46, 47, 48, 49, 50, 37, 38, 39};
		for (bool mesh : {false, true}) {
			for (const char *file : {"bell.wav", "bell.d3dmesh", "../bell.wav"}) {
				const uint64 property = mesh ? 0x7adb4e5a5b3636aaULL : 0xa2cdf1ec99eef414ULL;
				Writer w(kValid);
				w.header(order, ARRAYSIZE(order));
				w.resource("plate", "", 8, 1, 1, 1);
				w.type(mesh ? 0x5ab7a3011948922bULL : 0x13701cc75d2e8f76ULL, 1);
				w.type(property, 0x05000020);
				w.word(0, 2);
				w.word(1);
				w.key(2, mesh ? 2 : 1);
				w.text(file);
				w.finish();
				w.tail();
				Cinematic movie;
				Diagnostic error;
				const bool good = !strcmp(file, mesh ? "bell.d3dmesh" : "bell.wav");
				TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), good);
				if (good) {
					MenuValue value;
					TS_ASSERT(movie.sample("Plate", property, 2, value));
					TS_ASSERT_EQUALS(value.string, file);
				}
			}
		}
	}

	void testScalarAndBooleanScenePropertiesStayTyped() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 21, 22, 23, 37, 38, 39};
		for (uint64 property : {0x074371d413e23c00ULL, 0x29fa1393518a9534ULL, 0xb7ee0d52483954bbULL,
		                        0xba330f8858b43dcaULL, 0xe41fc30dd3a33f09ULL, 0xfb78b46f00c839a9ULL}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.resource("plate", "", 8, 1, 1, 1);
			w.type(0x6b070125830ef084ULL, 1);
			w.type(property, 0x05000020);
			w.scalar(0);
			w.scalar(2);
			w.word(2);
			w.key(0, 2);
			w.scalar(0);
			w.key(4, 2);
			w.scalar(2);
			w.finish();
			w.tail();
			Cinematic movie;
			Diagnostic error;
			const bool numeric = property != 0xfb78b46f00c839a9ULL;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), numeric);
			if (numeric) {
				MenuValue value;
				TS_ASSERT(movie.sample("Plate", property, 2, value));
				TS_ASSERT_EQUALS(value.components[0], 1);
			}
		}
	}

	void testPlacedActorCanUseOnlyInheritedAimOrOverrideTargetAndOffset() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (Look mode : {kPlain, kTargetOffset}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order), 2);
			w.actorClip("sit.anm", 0);
			w.procedural("01100100", mode);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT(movie.parse(w.oneTarget(2), error));
			if (movie.resources().size() == 2) {
				const auto &aim = movie.resources()[1];
				TS_ASSERT_EQUALS(aim.lookAt, mode == kPlain ? "" : "Target");
				TS_ASSERT_EQUALS(aim.lookAtOffset.y, mode == kPlain ? 0 : -2);
			}
		}
	}

	void testWideVerticalLimitCanOnlyReachStraightUp() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 41, 37, 38, 39};
		Writer w(kValid);
		w.upperElevation = 90000;
		w.header(order, ARRAYSIZE(order));
		w.procedural("01100100", kFaceLook, 50, true);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(), error));
		if (!movie.resources().empty() && movie.resources()[0].lookAtParameters.size() == 6)
			TS_ASSERT_EQUALS(movie.resources()[0].lookAtParameters[2], 90);
	}

	void testSceneRotationFlushesOnlyTinyComponentsOfANormalizedQuaternion() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (uint32 bits : {0x80000001U, 0x7f800000U, 0x3f800000U}) {
			Writer w(kValid);
			w.rotationX = bits;
			w.header(order, ARRAYSIZE(order));
			w.pose();
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), bits == 0x80000001U);
			if (!movie.resources().empty())
				TS_ASSERT_EQUALS(movie.resources()[0].channels[1].keys[0].value.components[0], 0);
		}
	}

	void testFullLengthAnimationCanOmitItsDefaultCurves() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 41, 37, 38, 39};
		for (uint mode : {0U, 1U, 2U, 3U}) {
			Writer w(kValid);
			w.header(order, ARRAYSIZE(order));
			w.resource("blink.anm", "blink.anm", 0, 1, 2, 1, mode == 3 ? 0x7fffffffU : 1000011);
			w.type(0x6b070125830ef084ULL, 2);
			for (uint64 h : {0x4bd6a30fa6dcd355ULL, 0x9bd341586e7fb5f6ULL}) {
				w.type(h, h == 0x4bd6a30fa6dcd355ULL ? 0x01000000 : 0x02000000);
				w.scalar(0);
				w.scalar(1);
				w.word(0);
			}
			w.finish(1);
			w.scalar(1);
			w.scalar(mode == 2 ? 4 : 2);
			w.data.push_back('0');
			w.scalar(1);
			w.tail(mode == 1 ? "00001100" : "00100100");
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), mode < 2);
			float time = 0;
			TS_ASSERT_EQUALS(movie.localTime(0, 1.75f, time), !mode);
			if (!mode)
				TS_ASSERT_EQUALS(time, .75f);
		}
	}

	void testDialogEditsRetainCurvedKeysWhileTheClipIsInactive() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 1, 2);
		w.actorClip("turn.chore", 0, false, true);
		WRITE_LE_UINT32(w.data.data() + w.firstTime + 2 * 13 + 5, 3);
		const uint first = 0;
		w.target("Person", &first, 1);
		w.target("Listener", nullptr, 0);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse({"example.chore", w.data}, error));
		float time = 0;
		TS_ASSERT(movie.localTime(0, .5f, time));
		TS_ASSERT(!movie.localTime(0, 1.25f, time));
		TS_ASSERT(movie.localTime(0, 3.25f, time));
		TS_ASSERT_EQUALS(time, .25f);
	}

	void testADeckPropCanFollowAParentAndReleaseWithAnEmptyJoint() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		const uint first = 0;
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 1, 2);
		w.resource("plate blocking", "", 16, 1, 1, 1);
		w.type(0x6b070125830ef084ULL, 1);
		w.type(0x9bd341586e7fb5f6ULL, 0x02000000);
		w.scalar(0);
		w.scalar(1);
		w.word(2);
		for (uint i = 0; i < 2; ++i) {
			w.key(i);
			w.scalar(1 - i);
		}
		w.finish();
		w.tail("00111100");
		w.target("Plate", &first, 1);
		w.target("Cup", nullptr, 0, "Plate");
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse({"example.chore", w.data}, error));
		MenuValue value;
		TS_ASSERT(movie.sample("Plate", 0x9bd341586e7fb5f6ULL, 1, value));
		TS_ASSERT_EQUALS(value.components[0], 0);
		if (movie.targets().size() == 2)
			TS_ASSERT_EQUALS(movie.targets()[1].parent, "Plate");
	}

	void testSceneFreeActionBindsSynchronousAnimationsByName() {
		const byte actor[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (bool mismatch : {false, true}) {
			Writer w(kNoScene);
			w.header(actor, ARRAYSIZE(actor), 2, 2);
			w.idleClip("follow.anm", 5, 5, 1, false);
			w.idleClip("turn.anm", mismatch ? 4 : 5, 1, 1, false);
			const uint camera = 0, person = 1;
			w.target("Camera", &camera, 1);
			w.target("Person", &person, 1);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), !mismatch);
		}
	}

	void testPropCanFollowTheParentRootAlongsideAJointAttachment() {
		const byte actor[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		Writer w(kValid);
		w.header(actor, ARRAYSIZE(actor), 3, 3);
		for (const char *name : {"turn.anm", "hand.anm", "prop.anm"})
			w.idleClip(name, 5, 5, 1, false);
		const uint root = 0, hand = 1, prop = 2;
		w.target("Person", &root, 1);
		w.target("Hand", &hand, 1, "Person", "wrist", "01");
		w.target("Prop", &prop, 1, "Person", "", "01");
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(ChoreDefinition{"example.chore", w.data}, error));
		if (movie.targets().size() == 3) {
			TS_ASSERT_EQUALS(movie.targets()[2].parent, "Person");
			TS_ASSERT(movie.targets()[2].joint.empty());
		}
	}

	void testActorAimCanReuseAnEarlierProceduralControl() {
		const byte actor[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 37, 38, 39};
		for (Fault fault : {kValid, kBadSymbol, kJointName, kLimitCount, kExternalTag}) {
			Writer w(fault);
			w.header(actor, ARRAYSIZE(actor), 3);
			for (uint i = 0; i < 3; ++i)
				w.procedural(fault == kExternalTag ? "00101100" : "01101100", kShortLook);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(3), error), fault == kValid);
			if (movie.resources().size() == 3) {
				TS_ASSERT_EQUALS(movie.resources()[2].lookAt, "Person");
				TS_ASSERT_EQUALS(movie.resources()[2].lookAtSourceJoint, "hand");
			}
		}
	}

	void testFaceControlCanStoreInlineEyeOverridesAndEmptyDefaults() {
		const byte face[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 40, 24, 25, 26, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (Fault fault : {kValid, kInvalidValue, kLimitValue, kBadSymbol}) {
			Writer w(fault);
			w.header(face, ARRAYSIZE(face), 2);
			w.procedural();
			w.procedural("01100100", kEyeLook, 50, true);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(2), error), fault == kValid);
		}
	}

	void testVisibilityAndTextureAnimationCanShareAnAtlasDescriptor() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 21, 22, 8, 23, 6, 7, 9, 14, 15, 37, 38, 39};
		Writer w(kValid);
		w.header(order, ARRAYSIZE(order), 2);
		w.visibility("Plate", true);
		w.texture(true);
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(w.oneTarget(2), error));
		MenuValue value;
		TS_ASSERT(movie.sampleTexture(1, 0x11000000, 1, value));
		TS_ASSERT_EQUALS(value.components[0], 1);
	}

	void testOnlyACompleteReassignedAnimationGroupCanBeUnbound() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (Fault fault : {kValid, kWrongName, kUnassigned}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order), 6);
			for (const char *role : {"First", "Second", "Plate"}) {
				w.resource(role, "", 8, 2, 0, 0);
				w.finish();
				w.tail();
				w.actorClip(fault == kWrongName && *role == 'F' ? "wave.anm" : "stand.anm", 0);
			}
			const uint ids[] = {4, 5};
			w.target("Plate", ids, fault == kUnassigned ? 1 : 2);
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(ChoreDefinition{"example.chore", w.data}, error), fault == kValid);
			if (!movie.targets().empty()) {
				TS_ASSERT_EQUALS(movie.targets()[0].resources.size(), 2U);
				TS_ASSERT_EQUALS(movie.targets()[0].resources.back(), 5U);
			}
		}
	}

	void testTrimmedNestedChoreDiscardsOnlyASilentHalfFrameReset() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		for (Fault fault : {kValid, kBadInterval, kLateValue, kSpeechGain, kBadOffset}) {
			Writer w(fault);
			w.header(order, ARRAYSIZE(order));
			const float reset = 2 + (fault == kBadInterval ? .5f : 1.f / 60);
			w.resource("turn.chore", "turn.chore", 0, 2, 2, 1);
			w.type(0x6b070125830ef084ULL, 2);
			for (bool time : {true, false}) {
				w.type(time ? 0x4bd6a30fa6dcd355ULL : 0x9bd341586e7fb5f6ULL, time ? 0x01000000 : 0x02000000);
				w.scalar(0);
				w.scalar(1);
				w.word(4);
				for (float t : {0.f, 2.f, 2.f, reset}) {
					w.key(t, 2);
					if (time)
						w.scalar(!t || (t == reset && fault == kLateValue) ? 0 : .75f);
					else
						w.scalar(!t || (t == reset && fault == kSpeechGain) ? 1 : 0);
				}
			}
			w.finish(2);
			for (float t : {0.f, reset}) {
				w.scalar(t);
				w.scalar(2);
				w.data.push_back('0');
				w.scalar(t && fault == kBadOffset ? 0 : 1);
			}
			w.tail("00100100");
			Cinematic movie;
			Diagnostic error;
			TS_ASSERT_EQUALS(movie.parse(w.oneTarget(), error), fault == kValid);
			if (!movie.resources().empty()) {
				TS_ASSERT_EQUALS(movie.resources()[0].intervals.size(), 1U);
				TS_ASSERT(movie.activeInterval(0, 1));
				TS_ASSERT(!movie.activeInterval(0, reset));
			}
		}
	}

	void testCameraTargetCanDifferFromTheEditingScene() {
		const byte order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 27, 28, 29, 30, 31, 32, 37, 38, 39};
		const uint first = 0, second = 1;
		Cinematic movie;
		Diagnostic error;
		Common::String name;
		for (uint mode : {0U, 1U, 2U}) {
			Writer w(kWrongScene);
			const char *target = mode == 1 ? "actor" : "stage.scene";
			w.header(order, ARRAYSIZE(order), mode == 2 ? 2 : 1, mode == 2 ? 2 : 1);
			w.camera(target);
			if (mode == 2)
				w.camera("other.scene");
			w.target(target, &first, 1);
			if (mode == 2)
				w.target("other.scene", &second, 1);
			const ChoreDefinition clip{"example.chore", w.data};
			TS_ASSERT_EQUALS(movie.parse(clip, error), mode == 0);
		}
		// Failed parses must preserve the last complete clip.
		TS_ASSERT_EQUALS(movie.scene(), "other.scene");
		TS_ASSERT(movie.activeCamera(0, name));
		TS_ASSERT_EQUALS(name, "front");
		TS_ASSERT(movie.activeCamera(4, name));
		TS_ASSERT_EQUALS(name, "side");
	}

	void testHeldCameraVisibilityAndTextureChanges() {
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(Writer(kValid).build(), error));
		Common::String name;
		TS_ASSERT(movie.activeCamera(0, name));
		TS_ASSERT_EQUALS(name, "front");
		TS_ASSERT(movie.activeCamera(4, name));
		TS_ASSERT_EQUALS(name, "side");
		TS_ASSERT(movie.activeCamera(3, name));
		TS_ASSERT_EQUALS(name, "front");
		MenuValue value;
		TS_ASSERT(movie.sample(movie.scene(), 0x38d71a4440796addULL, 0, value));
		TS_ASSERT_EQUALS(value.string, "example.chore:front");
		TS_ASSERT(movie.sample("plate", 0x9c3c5c9dcb9e790eULL, 0, value));
		TS_ASSERT(value.boolean);
		TS_ASSERT(movie.sample("PLATE", 0x9c3c5c9dcb9e790eULL, 3, value));
		TS_ASSERT(!value.boolean);
		TS_ASSERT(movie.texture("plate", 0xfb7ba1a17d68db62ULL, 0, name));
		TS_ASSERT_EQUALS(name, "map.d3dtx");
		TS_ASSERT(movie.texture("Plate", 0xfb7ba1a17d68db62ULL, 2, name));
		TS_ASSERT_EQUALS(name, "paper.d3dtx");
		TS_ASSERT(!movie.texture("sign", 0xfb7ba1a17d68db62ULL, 2, name));
		TS_ASSERT(!movie.texture("plate", 0, 2, name));
		TS_ASSERT(movie.sample("plate", 0x3a19c2cc84e6a163ULL, 0, value));
		TS_ASSERT_EQUALS(value.string, "ordinary.d3dtx");
		TS_ASSERT(!movie.texture("plate", 0x3a19c2cc84e6a163ULL, 2, name));
		TS_ASSERT_EQUALS(name, "paper.d3dtx");
	}

	void testPoseInterpolationAndSubframeCut() {
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(Writer(kValid).build(), error));
		MenuValue value;
		TS_ASSERT(movie.sample("plate", 0xa1fb3b4404d8c439ULL, 0.5f, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kVector);
		TS_ASSERT_EQUALS(value.components[0], 5);
		TS_ASSERT(movie.sample("plate", 0x53f29be330d2d613ULL, 0.5f, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kQuaternion);
		TS_ASSERT_DELTA(value.components[2], 0.70710678f, 0.00001f);
		TS_ASSERT_DELTA(value.components[3], 0.70710678f, 0.00001f);
		TS_ASSERT(movie.sample("plate", 0xa1fb3b4404d8c439ULL, 1.000005f, value));
		TS_ASSERT_EQUALS(value.components[0], 9);
		TS_ASSERT(movie.sample("plate", 0xa1fb3b4404d8c439ULL, 1.00001f, value));
		TS_ASSERT_EQUALS(value.components[0], 200);
		TS_ASSERT(movie.sample("plate", 0x2718db2f25907aeeULL, 1.5f, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kColor);
		TS_ASSERT_EQUALS(value.components[0], 0.84375f);
		TS_ASSERT_EQUALS(value.components[2], 0.15625f);
		TS_ASSERT_EQUALS(value.components[3], 1);
		TS_ASSERT(movie.sample("plate", 0xf8407c48dbd6b349ULL, 1.5f, value));
		TS_ASSERT_EQUALS(value.components[0], 0.15625f);
		byte bits[4];
		WRITE_LE_UINT32(bits, 0x7fc00000);
		TS_ASSERT(!movie.sample("plate", 0xf8407c48dbd6b349ULL, READ_LE_FLOAT32(bits), value));
		TS_ASSERT(!movie.activeInterval(3, READ_LE_FLOAT32(bits)));
		WRITE_LE_UINT32(bits, 0xff800000);
		TS_ASSERT(!movie.sampleResource(1, 0xf8407c48dbd6b349ULL, READ_LE_FLOAT32(bits), value));
		TS_ASSERT(!movie.sampleResource(7, 0, 0, value));
		TS_ASSERT(!movie.sample("missing", 0xf8407c48dbd6b349ULL, 0, value));
		TS_ASSERT_EQUALS(value.components[0], 0.15625f);
	}

	void testNormalTimestampsWithSubnormalSeparation() {
		Writer writer(kValid);
		ChoreDefinition def = writer.build();
		byte *keys = def.bytes.data() + writer.alphaKeys;
		// The timestamps are normal binary32 values. Only their differences can flush to zero.
		WRITE_LE_UINT32(keys, 0x00800000);
		WRITE_LE_UINT32(keys + 13, 0x00800002);
		byte bits[4];
		WRITE_LE_UINT32(bits, 0x00800001);
		Cinematic movie;
		Diagnostic error;
		MenuValue value;
		TS_ASSERT(movie.parse(def, error));
		TS_ASSERT(movie.sample("plate", 0xf8407c48dbd6b349ULL, READ_LE_FLOAT32(bits), value));
		WRITE_LE_FLOAT32(bits, value.components[0]);
		TS_ASSERT_EQUALS(READ_LE_UINT32(bits), 0x3f000000U); // Exactly 0.5, including with flush-to-zero.
	}

	void testSmoothAndFlatRotationTangents() {
		Cinematic movie;
		Diagnostic error;
		MenuValue value;
		Writer writer(kValid);
		writer.poseMode = 3;
		TS_ASSERT(movie.parse(writer.build(), error));
		// Angles 0, 60 and 180 degrees about Z. The middle tangent is 90 degrees per segment.
		TS_ASSERT(movie.sample("plate", 0x53f29be330d2d613ULL, 0.5f, value));
		TS_ASSERT_DELTA(value.components[2], 0.22707626f, 0.00001f);
		TS_ASSERT_DELTA(value.components[3], 0.97387698f, 0.00001f);
		TS_ASSERT(movie.sample("plate", 0x53f29be330d2d613ULL, 1.5f, value));
		TS_ASSERT_DELTA(value.components[2], 0.84920218f, 0.00001f);
		TS_ASSERT_DELTA(value.components[3], 0.52806785f, 0.00001f);
		Writer flat(kValid);
		flat.poseMode = 4;
		TS_ASSERT(movie.parse(flat.build(), error));
		TS_ASSERT(movie.sample("plate", 0x53f29be330d2d613ULL, 0.25f, value));
		TS_ASSERT_DELTA(value.components[2], 0.08172107f, 0.00001f);
		TS_ASSERT_DELTA(value.components[3], 0.99665524f, 0.00001f);
	}

	void testHandleKeysAreDiscreteAndUnkeyedLipsLeaveStateAlone() {
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(Writer(kValid).build(), error));
		MenuValue value;
		TS_ASSERT(movie.sample("plate", 0x1a23907d9f49150bULL, 1, value));
		TS_ASSERT_EQUALS(value.type, MenuValue::kString);
		TS_ASSERT_EQUALS(value.string, "idle.chore");
		TS_ASSERT(movie.sample("plate", 0x1a23907d9f49150bULL, 2, value));
		TS_ASSERT_EQUALS(value.string, "raise.anm");
		TS_ASSERT(movie.sample("plate", 0x1641e320e6ab658dULL, 0, value));
		TS_ASSERT_EQUALS(value.string, "actor.ptable");
		TS_ASSERT(!movie.sample("plate", 0x5838ddbed0b5f83dULL, 0, value));
		TS_ASSERT_EQUALS(value.string, "actor.ptable");
	}

	void testRejectsInvalidMetadataAndRetainsPreviousMovie() {
		Cinematic movie;
		Diagnostic error;
		TS_ASSERT(movie.parse(Writer(kValid).build(), error));
		for (uint fault = kBadVersion; fault <= kBadEmbedded; ++fault) {
			const auto bad = Writer((Fault)fault).build();
			TSM_ASSERT(Common::String::format("Fault %u", fault).c_str(), !movie.parse(bad, error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT_EQUALS(error.resource, bad.filename);
		}
		ChoreDefinition bad = Writer(kValid).build();
		bad.bytes.push_back(0);
		TS_ASSERT(!movie.parse(bad, error));
		bad.bytes.pop_back();
		while (!bad.bytes.empty()) {
			bad.bytes.pop_back();
			TS_ASSERT(!movie.parse(bad, error));
		}
		Common::String name;
		TS_ASSERT(movie.activeCamera(4, name));
		TS_ASSERT_EQUALS(name, "side");
	}
};
