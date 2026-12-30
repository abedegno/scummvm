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
#include "telltale/cinematic_sound.h"
#include "telltale/menu_timeline.h"

class TelltaleMenuTimelineTestSuite : public CxxTest::TestSuite {
	using ByteBuffer = Telltale::ByteBuffer;
	using ChoreDefinition = Telltale::ChoreDefinition;
	using CinematicCue = Telltale::CinematicCue;
	using Diagnostic = Telltale::Diagnostic;
	using MenuTimeline = Telltale::MenuTimeline;
	using MenuValue = Telltale::MenuValue;

	enum Fault {
		kValid, kBadVersion, kBadGroup, kBadLength, kBadTag, kBadTangent, kInvalidTime,
		kUnsorted, kNaN, kMismatchedPose, kBadRotation, kDuplicateTarget, kWrongTarget,
		kBadIndex, kWrongCount, kBadName, kBadSound, kBadTail, kWrongProperty,
		kInvertedLimits, kOutOfRange, kNoCamera, kUnexpectedStep, kBadDuration,
		kPanHigh, kPanLow, kPitchHigh, kPitchLow, kContributionHigh, kContributionLow,
		kForgedPanRange, kMiddleTie, kEndTie, kReversedRamp, kStartTie,
		kBadSignFlag, kBadSignMode, kBadIntensity, kBadPacked, kBadScaleProperty, kBadSubScene,
		kUnequalDuplicate, kEarlyDuplicate, kInvalidAudioStart, kNonzeroGain, kLongPacked,
		kUnplaced, kCurvedTime, kBadTimeBounds, kRepeatedHandle
	};

	struct Writer {
		ByteBuffer data;
		uint sizeAt = 0;
		Fault fault;

		explicit Writer(Fault f) : fault(f) {}

		void word(uint32 value, uint repeat = 1) {
			for (uint i = 0; i < repeat; ++i)
				TelltaleFixtures::word(data, value);
		}

		void scalar(float value) {
			byte buf[4];
			WRITE_LE_FLOAT32(buf, value);
			data.push_back(ByteBuffer(buf, 4));
		}

		void hash(uint64 value) {
			word((uint32)value);
			word(value >> 32);
		}

		void type(uint64 id, uint32 n) {
			hash(id);
			word(n);
		}

		void tags(const char *text) {
			data.push_back(ByteBuffer((const byte *)text, strlen(text)));
		}

		void name(const char *text) {
			word(strlen(text));
			tags(text);
		}

		void header(bool close, bool withSound, const char *member = nullptr, bool transition = false) {
			const bool submenu = member && !transition;
			tags("ERTM");
			word(transition ? 18 : submenu ? 23 : 30);
			type(0x72b05ee52ab65857ULL, 0xe7dd4b2e);
			type(0xcd75dc4f6b9f15d2ULL, 0x4a2ac9d7);
			type(0x84283cb979d71641ULL, 0x1d4adba7);
			type(0x004f023463d89fb0ULL, 0x8472f3d3);
			type(0x3ee075753b1f4572ULL, 0x64e7e218);
			type(0x774cfa08ca715d06ULL, 0x05c681be);
			type(0x6b070125830ef084ULL, 0x34f09fe2);
			type(0x6c1b0ba38a23328dULL, 0x303ea0ee);
			type(0x88e2a4048b7cac53ULL, 0x09fcf001);
			type(0xe2eb8a63e2065e7eULL, 0x07e47823);
			if (!transition) {
				type(0x1019453eb19c1abdULL, 0x54b491b4);
				type(0x918069bee7bda403ULL, 0x303ea0ee);
				type(0x9c5798c4acdcdefeULL, 0xe249caa5);
				type(0xf6f394af6e4003adULL, 0x6765f631);
				type(0xcb17ba9e6ef9f5a9ULL, 0x303ea0ee);
				type(0x6e9b3398f0b327afULL, 0x57e3ea67);
			}
			if (member)
				type(0x2e6fe36f92e0e957ULL, 0xb25d00a7);
			if (!transition) {
				type(0xd713bf2f0eef6fe0ULL, 0x34f09fe2);
				type(0x954b47e44a5ffa6eULL, 0x303ea0ee);
				type(0x5c7125ac81ed2bf7ULL, 0x07e47823);
			}
			if (!submenu) {
				type(0xcd9b448f1003e791ULL, 0x87b9d52b);
				type(0xca874e09192e2598ULL, 0x303ea0ee);
				type(0xc16762f7763d62abULL, 0xbda12e25);
				type(0x0a5030be2c2b62c7ULL, 0xe4710e29);
			}
			if (!member) {
				type(0x2e6fe36f92e0e957ULL, 0xb25d00a7);
				type(0x13701cc75d2e8f76ULL, 0x522ca8df);
				type(0xe7d7c131b05a9d80ULL, 0x303ea0ee);
				type(0xcc644d410f58e65cULL, 0x9d3958b5);
			}
			type(0xe98036e69062c8f4ULL, 0xb6ddbd8b);
			type(0x0d5642485492311fULL, 0xf87b5377);
			type(0x849bd029b8fb3c04ULL, 0x973dc2c4);
			if (fault == kBadVersion)
				data.back() ^= 1;
			name(member ? member : close ? "ui_menu_close.chore" : "ui_menu_open.chore");
			tags("0");
			scalar(fault == kBadDuration ? -1 : 3);
			if (member) {
				word(transition || close ? 8 : 9);
				word(transition ? 6 : 7);
			} else {
				word(fault == kWrongCount ? 0xffffffff : withSound ? 7 : 6);
				word(5);
			}
			word(1);
			word(0, 2);
			word(8);
			word(0);
			tags("01");
			const bool logicScene = (close && !member) || fault == kBadSubScene;
			name(transition ? "default.scene" : logicScene ? "logic.scene" : "ui_menu_base.scene");
			tags("0");
			word(0);
			hash(0x87148a6c74762518ULL);
		}

		void resource(const char *text, uint groups, bool blocking = false) {
			word(1);
			name(text);
			scalar(2);
			word(100000);
			word(blocking ? 16 : 8);
			word(0, 2);
			word(1);
			word(0);
			type(1234, 0);
			sizeAt = data.size();
			word(0);
			word(groups, 2);
		}

		void endResource(bool sound = false, float start = 0.5f, float end = 1) {
			const bool placed = sound && fault != kUnplaced;
			word(placed ? 1 : 0);
			WRITE_LE_UINT32(data.data() + sizeAt, fault == kBadLength ? 0xffffffff : data.size() - sizeAt - 4);
			if (placed) {
				scalar(start);
				scalar(end);
				tags("0");
				scalar(1);
			}
			tags(sound ? "00101100" : "00110100");
			word(1);
			word(4);
			word(0);
			word(8);
			word(0, 3);
		}

		void key(float time, uint mode) {
			scalar(time);
			tags("1");
			word(mode);
		}

		void transform(bool three, bool sign = false, bool close = false) {
			const char *camera = fault == kNoCamera ? "other blocking" : "cam_menu blocking";
			resource(sign ? "ui_menu_sign_parent blocking" : three ? "ui_menu_parent blocking" : camera, 3, true);
			type(0x6b070125830ef084ULL, 1);
			type(0x9bd341586e7fb5f6ULL, 0x02000000);
			scalar(0);
			scalar(1);
			word(1);
			key(-1, 1);
			scalar(1);
			for (bool rotation : {true, false}) {
				type(rotation ? 0x1019453eb19c1abdULL : 0xf6f394af6e4003adULL, 1);
				type(0xe469742866da9111ULL, 0x04000100);
				for (int i = 0; i < 2; ++i) {
					word(0, 3);
					if (rotation)
						scalar(1);
				}
				if (sign) {
					const uint openModes[] = {1, 2, 4, 3, 3, 4};
					const uint closeModes[] = {4, 2, 1};
					word(close ? 3 : 6);
					for (uint i = 0; i < (close ? 3U : 6U); ++i) {
						const uint mode = close ? closeModes[i] : openModes[i];
						scalar(i * 0.5f);
						tags(mode == 1 && fault != kBadSignFlag ? "0" : "1");
						word(mode == 1 && fault == kBadSignMode ? 2 : mode);
						if (rotation) {
							const int y = close ? 0 : i == 2 ? 1 : i == 3 ? -1 : 0;
							scalar(0);
							scalar(y);
							scalar(0);
							scalar(y ? 0 : 1);
						} else {
							scalar(2 * i);
							word(0, 2);
						}
					}
					continue;
				}
				word(three ? 3 : 2);
				for (uint i = 0; i < (three ? 3u : 2u); ++i) {
					float t = i == 0 ? 0 : i + 1;
					if (i == 1 && !rotation && fault == kMismatchedPose)
						t = 1;
					key(t, fault == kUnexpectedStep ? 1 : three ? 2 + i : 4);
					if (rotation) {
						word(0, 3);
						scalar(fault == kBadRotation ? 0 : 1);
					} else {
						scalar(three ? (i == 0 ? 0 : i == 1 ? 2 : 10) : 8 * i);
						scalar(-3);
						scalar(1);
					}
				}
			}
			endResource();
		}

		void control(uint64 property, uint flags, float low, float high, uint count) {
			type(property, flags);
			scalar(low);
			scalar(high);
			word(count);
		}

		void sound(bool transition = false) {
			const float start = transition ? (fault == kInvalidAudioStart ? -0.01f : -0.000001f) : 0.5f;
			const float end = transition ? 4 : 1;
			word(1);
			name("effect.wav");
			scalar(end - start);
			word(1);
			word(0, 2);
			name("effect.wav");
			word(1);
			word(0);
			type(456, 0);
			sizeAt = data.size();
			word(0);
			word(4);
			word(1);
			type(0x6b070125830ef084ULL, 4);

			// Time uses normalized values even when the clip lasts less than a second.
			const float upper = fault == kBadTimeBounds ? 5 : transition ? 1 : 0.5f;
			control(0x4bd6a30fa6dcd355ULL, 0x01000000, 0, upper, fault == kUnplaced ? 0 : 2);
			if (fault != kUnplaced) {
				key(start, fault == kCurvedTime ? 4 : 2);
				scalar(0);
				key(end, fault == kCurvedTime ? 4 : 2);
				scalar(1);
			}
			control(0x9bd341586e7fb5f6ULL, 0x02000000, 0, 1, fault == kUnplaced ? 0 : transition ? 3 : 4);
			if (fault != kUnplaced) {
				key(start, 2);
				scalar(0);
				key(fault == kStartTie ? 0.5f : fault == kReversedRamp ? 0.4f : 0.6f, 2);
				scalar(fault == kContributionHigh ? 4 : fault == kContributionLow ? -1 : 1);
				if (!transition) {
					key(fault == kMiddleTie ? 0.6f : fault == kEndTie ? 1 : 0.9f, 2);
					scalar(1);
				}
				key(1, 2);
				scalar(fault == kNonzeroGain ? 1 : 0);
			}
			control(0xd4ea83fdb828a5beULL, 0x21000000, -1, fault == kForgedPanRange ? 2 : 1, 1);
			key(0, 2);
			scalar(fault == kPanHigh || fault == kForgedPanRange ? 2 : fault == kPanLow ? -2 : -1);
			control(0xa3795043d4771e81ULL, 0x22000000, 0, 2, 1);
			key(0, 2);
			scalar(fault == kPitchHigh ? 3 : fault == kPitchLow ? -5 : 2);
			endResource(true, start, end);
		}

		void target(const char *text, uint first, uint second = 0, uint third = 0) {
			name(text);
			word(0);
			word(third ? 3 : second ? 2 : 1);
			word(first);
			if (second)
				word(fault == kBadIndex ? 7 : second);
			if (third)
				word(third);
			tags("0");
			word(0, 8);
			scalar(1);
			tags("10");
			word(0, 4);
		}

		void scale(const char *text, bool single, bool candle = false) {
			resource(text, 1);
			type(single ? 0x5f92f79d3fdcac13ULL : 0xf8e76ec13e469046ULL, 1);
			type(candle != (fault == kBadScaleProperty) ? 0x8535a38d15763109ULL : 0x9808c3612c17497cULL, 0x05000020);
			if (single) {
				word(fault == kBadPacked ? 0xffffffff : 0x3ffffc00);
			} else {
				// Two linear first differences at unit scale, with one bit per axis.
				data.push_back(fault == kBadPacked ? 7 : 6);
				word(2 | 1 << 10 | 1 << 13 | 1 << 16 | 5 << 23 | 1 << 27 | 1 << 30);
				data.push_back(7 << 2 | 2 << 5 | 1 << 7);
				data.push_back(3 | 2 << 2);
				data.push_back(4);
				const uint timeRange = fault == kLongPacked ? 6 : 0;
				const uint deltas = fault == kLongPacked ? 255 : 8 | 11 << 4;
				word(3 | 1 << 3 | timeRange << 10 | 1 << 13 | 4 << 14 | 2 << 17 | deltas << 19);
			}
			endResource();
		}

		void intensity(uint count) {
			type(0x6b070125830ef084ULL, 1);
			control(0x9bf739c3aa0cb52dULL, 0x05000020, 0, 1, count);
			for (uint i = 0; i < count; ++i) {
				key(i * 0.125f, 2);
				scalar(fault == kBadIntensity ? 2 : i % 2);
			}
			endResource();
		}

		ChoreDefinition submenu(bool close) {
			const char *member = close ? "ui_menu_submenuClose.chore" : "ui_menu_submenuOpen.chore";
			header(close, true, member);
			transform(false);
			transform(false, true, close);
			sound();
			if (!close)
				sound();
			resource("light_menu_backbutton", 1);
			intensity(2);
			scale("ui_menu_buttonBack", close);
			const char *actors[] = {"ui_menu_content_foreground", "ui_menu_monkeylogo", "ui_menu_episodetitle"};
			for (const char *actor : actors) {
				resource(actor, 2);
				type(0xd713bf2f0eef6fe0ULL, 1);
				type(0x9c3c5c9dcb9e790eULL, 0x05000020);
				tags("11");
				word(2);
				key(0, 1);
				tags(close ? "0" : "1");
				key(1, 1);
				tags(close ? "1" : "0");
				type(0x6b070125830ef084ULL, 1);
				control(0xf8407c48dbd6b349ULL, 0x05000020, 0, 1, 2);
				key(0, 4);
				scalar(!close);
				key(1, 4);
				scalar(close);
				endResource();
			}
			target("cam_menu", 0);
			target("ui_menu_sign_parent", 1, 2, close ? 0 : 3);
			const uint first = close ? 3 : 4;
			target("light_menu_backbutton", first);
			target("ui_menu_buttonBack", first + 1);
			for (uint i = 0; i < ARRAYSIZE(actors); ++i)
				target(actors[i], first + 2 + i);
			return ChoreDefinition{member, data};
		}

		ChoreDefinition transition() {
			const char *member = "ui_menu_submenu_transition.chore";
			header(false, true, member, true);
			for (int i = 0; i < 3; ++i)
				sound(true);
			resource("light_menu_ambient", 2);
			type(0xcd9b448f1003e791ULL, 1);
			type(0x2718db2f25907aeeULL, 0x05000020);
			for (int i = 0; i < 2; ++i) {
				word(0, 3);
				scalar(1);
			}
			word(3);
			for (int i = 0; i < 3; ++i) {
				key(i, 2);
				scalar(i % 2);
				word(0, 2);
				scalar(1);
			}
			intensity(15);
			resource("ui_menu_content_backgroundHilight", 1);
			type(0x6b070125830ef084ULL, 1);
			control(0xf8407c48dbd6b349ULL, 0x05000020, 0, 1, 12);
			for (int i = 0; i < 12; ++i) {
				key(i < 10 ? i * 0.25f : fault == kEarlyDuplicate ? 2.75f : 3, 2);
				scalar(i == 11 && fault == kUnequalDuplicate ? 0 : 1);
			}
			endResource();
			const char *actors[] = {"ui_menu_candleflame01", "ui_menu_candleflame02", "ui_menu_candleflame03"};
			for (const char *actor : actors)
				scale(actor, false, true);
			target("ui_menu_parent", 0, 1, 2);
			target("light_menu_ambient", 3);
			target("ui_menu_content_backgroundHilight", 4);
			for (uint i = 0; i < ARRAYSIZE(actors); ++i)
				target(actors[i], i + 5);
			return ChoreDefinition{member, data};
		}

		ChoreDefinition build(bool close = false, bool withSound = false) {
			header(close, withSound);
			transform(false);
			resource(fault == kNoCamera ? "other" : "cam_menu", 1);
			type(0x6b070125830ef084ULL, fault == kBadGroup ? 42 : 1);
			type(fault == kWrongProperty ? 0x074371d413e23c00ULL : 0x284a26cda9e45d2dULL, 0x05000020);
			scalar(fault == kInvertedLimits ? 80 : 20);
			scalar(fault == kOutOfRange ? 55 : 60);
			word(2);
			key(0, 2);
			if (fault == kNaN)
				word(0x7fc00000);
			else
				scalar(60);
			key(fault == kUnsorted ? 0 : fault == kInvalidTime ? 4 : 2, fault == kBadTangent ? 7 : 4);
			scalar(20);
			endResource();
			transform(true);

			resource("ui_menu_background", 1);
			type(0xd713bf2f0eef6fe0ULL, 1);
			type(0x9c3c5c9dcb9e790eULL, 0x05000020);
			tags("11");
			word(2);
			key(1, 1);
			tags("0");
			key(2, 1);
			tags(fault == kBadTag ? "2" : "1");
			endResource();

			resource("ui_menu_blocker", 1);
			type(0xcd9b448f1003e791ULL, 1);
			type(0x7d913146e3037ec4ULL, 0x05000020);
			for (int i = 0; i < 2; ++i) {
				word(0, 3);
				scalar(1);
			}
			word(2);
			for (uint i = 0; i < 2; ++i) {
				key(i * 2, 2);
				word(0, 3);
				scalar(i);
			}
			endResource();

			resource("logic_sound", 1);
			type(0x13701cc75d2e8f76ULL, 1);
			type(0xa2cdf1ec99eef414ULL, 0x05000020);
			word(0, 2);
			word(fault == kRepeatedHandle ? 6 : 2);
			key(fault == kRepeatedHandle ? 0.125f : 0, 1);
			name(fault == kBadSound ? "../chime.wav" : "chime.wav");
			if (fault == kRepeatedHandle) {
				key(0.375f, 1);
				name("chime.wav");
				key(0.5f, 1);
				name("");
				key(0.625f, 1);
				name("chime.wav");
				key(0.75f, 1);
				name("ping.wav");
			}
			key(1.5f, 1);
			name("");
			endResource();

			if (withSound)
				sound();
			target(fault == kBadName ? "../camera" : fault == kNoCamera ? "other" : "cam_menu", 0, 1);
			target(fault == kDuplicateTarget ? "CAM_MENU" : "ui_menu_parent", 2, withSound ? 6 : 0);
			target("ui_menu_background", 3);
			target("ui_menu_blocker", fault == kWrongTarget ? 3 : 4);
			target("logic_sound", 5);
			if (fault == kBadTail)
				data.back() = 1;
			return ChoreDefinition{close ? "UI_MENU_CLOSE.CHORE" : "UI_MENU_OPEN.CHORE", data};
		}
	};

public:
	void test_submenus_move_the_camera_and_rotate_the_sign() {
		MenuTimeline menu;
		Diagnostic error;
		MenuValue v;
		for (bool close : {false, true}) {
			TS_ASSERT(menu.parse(Writer(kValid).submenu(close), error));
			TS_ASSERT_EQUALS(menu.duration(), 3);
			TS_ASSERT(!menu.sample("cam_menu", 0x284a26cda9e45d2dULL, 0, v));
			TS_ASSERT(menu.sample("cam_menu", 0xa1fb3b4404d8c439ULL, 1, v));
			TS_ASSERT_EQUALS(v.components[0], 4);
			TS_ASSERT(menu.sample("ui_menu_sign_parent", 0xa1fb3b4404d8c439ULL, 0.25f, v));
			TS_ASSERT_EQUALS(v.components[0], close ? 0.75f : 0);
			TS_ASSERT(menu.sample("ui_menu_sign_parent", 0x53f29be330d2d613ULL, 1.25f, v));
			TS_ASSERT_EQUALS(v.components[1], close ? 0 : 1);
			TS_ASSERT(menu.sample("ui_menu_sign_parent", 0x53f29be330d2d613ULL, 1.75f, v));
			TS_ASSERT_DELTA(v.components[1], close ? 0 : -0.70710678f, 0.00001f);
			TS_ASSERT(menu.sample("light_menu_backbutton", 0x9bf739c3aa0cb52dULL, 0.0625f, v));
			TS_ASSERT_EQUALS(v.components[0], 0.5f);
			TS_ASSERT(menu.sample("ui_menu_buttonBack", 0x9808c3612c17497cULL, 2, v));
			TS_ASSERT_EQUALS(v.type, MenuValue::kVector);
			TS_ASSERT_EQUALS(v.components[0], close ? -1 : 0);
			TS_ASSERT_EQUALS(v.components[3], 0);
			TS_ASSERT(menu.sample("ui_menu_content_foreground", 0x9c3c5c9dcb9e790eULL, 1, v));
			TS_ASSERT_EQUALS(v.boolean, close);
			TS_ASSERT(menu.sample("ui_menu_monkeylogo", 0xf8407c48dbd6b349ULL, 0.5f, v));
			TS_ASSERT_EQUALS(v.components[0], 0.5f);
		}
	}

	void test_transition_uses_ambient_light_and_signed_axis_scale() {
		MenuTimeline menu;
		Diagnostic error;
		MenuValue v;
		TS_ASSERT(menu.parse(Writer(kValid).transition(), error));
		TS_ASSERT(menu.sample("light_menu_ambient", 0x9bf739c3aa0cb52dULL, 1.625f, v));
		TS_ASSERT_EQUALS(v.components[0], 1);
		TS_ASSERT(menu.sample("light_menu_ambient", 0x2718db2f25907aeeULL, 1.5f, v));
		TS_ASSERT_EQUALS(v.type, MenuValue::kColor);
		TS_ASSERT_EQUALS(v.components[0], 0.5f);
		TS_ASSERT(menu.sample("ui_menu_content_backgroundHilight", 0xf8407c48dbd6b349ULL, 3, v));
		TS_ASSERT_EQUALS(v.components[0], 1);
		TS_ASSERT(menu.sample("ui_menu_candleflame02", 0x8535a38d15763109ULL, 1, v));
		TS_ASSERT_EQUALS(v.type, MenuValue::kVector);
		TS_ASSERT_EQUALS(v.components[1], 2);
		TS_ASSERT(menu.sample("ui_menu_candleflame02", 0x8535a38d15763109ULL, 0, v));
		TS_ASSERT_EQUALS(v.components[1], 1);
		ChoreDefinition broken = Writer(kValid).transition();
		broken.bytes.push_back(0);
		TS_ASSERT(!menu.parse(broken, error));
		TS_ASSERT(menu.sample("ui_menu_candleflame02", 0x8535a38d15763109ULL, 1, v));
		TS_ASSERT_EQUALS(v.components[1], 2);
	}

	void test_submenu_exceptions_do_not_weaken_the_other_forms() {
		MenuTimeline menu;
		Diagnostic error;
		TS_ASSERT(menu.parse(Writer(kValid).build(), error));
		for (int i = kBadSignFlag; i <= kBadSubScene; ++i) {
			for (bool close : {false, true}) {
				TSM_ASSERT(Common::String::format("Submenu fault %d", i).c_str(),
				           !menu.parse(Writer((Fault)i).submenu(close), error));
			}
		}
		for (Fault fault : {kUnequalDuplicate, kEarlyDuplicate, kBadPacked, kBadScaleProperty,
		                    kInvalidAudioStart, kNonzeroGain, kLongPacked, kBadIntensity}) {
			TSM_ASSERT(Common::String::format("Transition fault %d", fault).c_str(),
			           !menu.parse(Writer(fault).transition(), error));
		}
		MenuValue v;
		TS_ASSERT(menu.sample("cam_menu", 0x284a26cda9e45d2dULL, 1, v));
		TS_ASSERT_EQUALS(v.components[0], 35);
	}

	void test_samples_camera_curves_and_pose_on_rewind() {
		MenuTimeline menu;
		Diagnostic error;
		MenuValue v;
		for (bool close : {false, true}) {
			TS_ASSERT(menu.parse(Writer(kValid).build(close), error));
			TS_ASSERT(error.code.empty());
			TS_ASSERT_EQUALS(menu.duration(), 3);
			TS_ASSERT(menu.sample("CAM_Menu", 0xa1fb3b4404d8c439ULL, 0.5f, v));
			TS_ASSERT_EQUALS(v.type, MenuValue::kVector);
			TS_ASSERT_EQUALS(v.components[0], 1.25f);
			TS_ASSERT_EQUALS(v.components[1], -3);
			TS_ASSERT(menu.sample("cam_menu", 0x53f29be330d2d613ULL, 1, v));
			TS_ASSERT_EQUALS(v.type, MenuValue::kQuaternion);
			TS_ASSERT_EQUALS(v.components[3], 1);
			TS_ASSERT(menu.sample("cam_menu", 0x284a26cda9e45d2dULL, 1, v));
			TS_ASSERT_EQUALS(v.type, MenuValue::kFloat);
			TS_ASSERT_EQUALS(v.components[0], 35);
			TS_ASSERT(menu.sample("ui_menu_parent", 0xa1fb3b4404d8c439ULL, 2.5f, v));
			TS_ASSERT_EQUALS(v.components[0], 6.625f);
			TS_ASSERT(menu.sample("ui_menu_parent", 0xa1fb3b4404d8c439ULL, 1, v));
			TS_ASSERT_EQUALS(v.components[0], 0.625f);
			TS_ASSERT(menu.sample("ui_menu_parent", 0xa1fb3b4404d8c439ULL, 9, v));
			TS_ASSERT_EQUALS(v.components[0], 10);
			TS_ASSERT(menu.sample("ui_menu_parent", 0xa1fb3b4404d8c439ULL, -9, v));
			TS_ASSERT_EQUALS(v.components[0], 0);
		}
	}

	void test_steps_visibility_and_sound_but_interpolates_color() {
		MenuTimeline menu;
		MenuValue v;
		Diagnostic error;
		TS_ASSERT(menu.parse(Writer(kValid).build(), error));
		TS_ASSERT(menu.sample("logic_sound", 0xa2cdf1ec99eef414ULL, 1, v));
		TS_ASSERT_EQUALS(v.type, MenuValue::kString);
		TS_ASSERT_EQUALS(v.string, "chime.wav");
		TS_ASSERT(menu.sample("logic_sound", 0xa2cdf1ec99eef414ULL, 1.5f, v));
		TS_ASSERT(v.string.empty());
		TS_ASSERT(menu.sample("ui_menu_background", 0x9c3c5c9dcb9e790eULL, 1.99f, v));
		TS_ASSERT_EQUALS(v.type, MenuValue::kBool);
		TS_ASSERT(!v.boolean);
		TS_ASSERT(menu.sample("ui_menu_background", 0x9c3c5c9dcb9e790eULL, 2, v));
		TS_ASSERT(v.boolean);
		TS_ASSERT(menu.sample("ui_menu_blocker", 0x7d913146e3037ec4ULL, 0.5f, v));
		TS_ASSERT_EQUALS(v.type, MenuValue::kColor);
		TS_ASSERT_EQUALS(v.components[3], 0.25f);
	}

	void test_limits_sound_controls_and_only_allows_coincident_ramp_start() {
		MenuTimeline menu;
		Diagnostic error;
		TS_ASSERT(menu.parse(Writer(kValid).build(false, true), error));
		TS_ASSERT(menu.parse(Writer(kStartTie).build(false, true), error));
		for (int i = kPanHigh; i <= kReversedRamp; ++i) {
			TSM_ASSERT(Common::String::format("Sound fault %d", i).c_str(),
			           !menu.parse(Writer((Fault)i).build(false, true), error));
			TS_ASSERT(!error.code.empty());
		}
		TS_ASSERT_EQUALS(menu.duration(), 3);
	}

	void test_sound_handle_changes_include_skipped_resets_and_retriggers_once() {
		MenuTimeline menu;
		Diagnostic error;
		TS_ASSERT(menu.parse(Writer(kRepeatedHandle).build(), error));
		const uint64 play = 0xa2cdf1ec99eef414ULL;
		Common::Array<MenuValue> changes;
		menu.collectChanges("Logic_Sound", play, -1, 0, changes);
		TS_ASSERT(changes.size() == 1 && changes[0].string == "chime.wav");
		menu.collectChanges("logic_sound", play, 0, 0.375f, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", play, 0.375f, 0.625f, changes);
		TS_ASSERT(changes.size() == 2 && changes[0].string.empty() && changes[1].string == "chime.wav");
		menu.collectChanges("logic_sound", play, 0.625f, 0.625f, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", play, 0.625f, 1.5f, changes);
		TS_ASSERT(changes.size() == 2 && changes[0].string == "ping.wav" && changes[1].string.empty());
		menu.collectChanges("logic_sound", play, 1.5f, 8, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", play, -1, menu.duration(), changes);
		const char *expected[] = {"chime.wav", "", "chime.wav", "ping.wav", ""};
		TS_ASSERT_EQUALS(changes.size(), ARRAYSIZE(expected));
		for (uint i = 0; i < changes.size() && i < ARRAYSIZE(expected); ++i) {
			TS_ASSERT_EQUALS(changes[i].type, MenuValue::kString);
			TS_ASSERT_EQUALS(changes[i].string, expected[i]);
		}
	}

	void test_sound_handle_changes_ignore_invalid_ranges_and_unrelated_tracks() {
		MenuTimeline menu;
		Diagnostic error;
		const uint64 play = 0xa2cdf1ec99eef414ULL;
		Common::Array<MenuValue> changes(1);
		menu.collectChanges("logic_sound", play, -1, 3, changes);
		TS_ASSERT(changes.empty());
		TS_ASSERT(menu.parse(Writer(kValid).build(), error));
		menu.collectChanges("logic_sound", play, -1, 0, changes);
		TS_ASSERT(changes.size() == 1 && changes[0].string == "chime.wav");
		menu.collectChanges("logic_sound", play, 0, 1, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", play, 2, 1, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", play, -1, -0.25f, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", play, -0.25f, 2, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges(Common::String("logic_sound\0x", 13), play, -1, 3, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("logic_sound", 0, -1, 3, changes);
		TS_ASSERT(changes.empty());
		menu.collectChanges("cam_menu", 0x284a26cda9e45d2dULL, -1, 3, changes);
		TS_ASSERT(changes.empty());
		for (uint bits : {0x7fc00000u, 0x7f800000u, 0xff800000u}) {
			byte buf[4];
			WRITE_LE_UINT32(buf, bits);
			menu.collectChanges("logic_sound", play, READ_LE_FLOAT32(buf), 2, changes);
			TS_ASSERT(changes.empty());
			menu.collectChanges("logic_sound", play, -1, READ_LE_FLOAT32(buf), changes);
			TS_ASSERT(changes.empty());
		}
	}

	void test_placed_effects_sample_source_time_and_keep_play_handles_separate() {
		MenuTimeline menu;
		Diagnostic error;
		Common::Array<CinematicCue> cues;
		TS_ASSERT(menu.parse(Writer(kValid).build(false, true), error));
		TS_ASSERT(menu.sampleSounds(0.25f, cues) && cues.empty());
		TS_ASSERT(menu.sampleSounds(0.5f, cues) && cues.size() == 1);
		if (cues.size() != 1)
			return;
		TS_ASSERT_EQUALS(cues[0].member, "effect.aud");
		TS_ASSERT_EQUALS(cues[0].type, CinematicCue::kSFX);
		TS_ASSERT_EQUALS(cues[0].target, "ui_menu_parent");
		TS_ASSERT_EQUALS(cues[0].resource, 6U);
		TS_ASSERT_EQUALS(cues[0].start, 0.5f);
		TS_ASSERT_EQUALS(cues[0].end, 1);
		TS_ASSERT_EQUALS(cues[0].gain, 0);
		TS_ASSERT_EQUALS(cues[0].elapsed, 0);
		TS_ASSERT_EQUALS(cues[0].pan, -1);
		TS_ASSERT_EQUALS(cues[0].pitch, 2);
		const uint32 id = cues[0].id;
		TS_ASSERT(id != 0);
		TS_ASSERT(menu.sampleSounds(1, cues) && cues.empty());
		TS_ASSERT(menu.sampleSounds(0.55f, cues) && cues.size() == 1 && cues[0].id == id);
		if (cues.size() != 1)
			return;
		TS_ASSERT_DELTA(cues[0].elapsed, 0.05f, 0.000001f);
		TS_ASSERT_DELTA(cues[0].gain, 0.5f, 0.000001f);
		TS_ASSERT(menu.parse(Writer(kCurvedTime).build(false, true), error));
		TS_ASSERT(menu.sampleSounds(0.625f, cues) && cues.size() == 1 && cues[0].elapsed == 0.078125f);
		TS_ASSERT(menu.parse(Writer(kStartTie).build(false, true), error));
		TS_ASSERT(menu.sampleSounds(0.5f, cues) && cues.size() == 1 && cues[0].gain == 1);
		TS_ASSERT(menu.parse(Writer(kUnplaced).build(false, true), error));
		TS_ASSERT(menu.sampleSounds(0.75f, cues) && cues.empty());
		MenuValue handle;
		TS_ASSERT(menu.sample("logic_sound", 0xa2cdf1ec99eef414ULL, 0.75f, handle));
		TS_ASSERT_EQUALS(handle.string, "chime.wav");
	}

	void test_sound_occurrences_span_both_transition_boundaries() {
		MenuTimeline menu;
		Diagnostic error;
		Common::Array<CinematicCue> cues;
		TS_ASSERT(menu.parse(Writer(kValid).transition(), error));
		TS_ASSERT(menu.sampleSounds(-0.0000005f, cues) && cues.empty());
		TS_ASSERT(menu.sampleSounds(-0.0f, cues) && cues.size() == 3);
		if (cues.size() != 3)
			return;
		const Common::Array<CinematicCue> first = cues;
		TS_ASSERT(menu.sampleSounds(menu.duration(), cues) && cues.empty());
		TS_ASSERT(menu.sampleSounds(2, cues) && cues.size() == 3);
		for (uint i = 0; i < cues.size() && i < first.size(); ++i) {
			TS_ASSERT_EQUALS(first[i].start, -0.000001f);
			TS_ASSERT_EQUALS(first[i].end, 4);
			TS_ASSERT_DELTA(first[i].elapsed, 0.000001f, 0.00000001f);
			TS_ASSERT_EQUALS(cues[i].resource, i);
			TS_ASSERT_EQUALS(cues[i].gain, 0);
			TS_ASSERT_DELTA(cues[i].elapsed, 2.000001f, 0.0000005f);
			TS_ASSERT_EQUALS(cues[i].id, first[i].id);
			for (uint j = 0; j < i; ++j)
				TS_ASSERT_DIFFERS(cues[i].id, cues[j].id);
		}
		byte buf[4];
		WRITE_LE_UINT32(buf, 0x80000001U);
		TS_ASSERT(menu.sampleSounds(READ_LE_FLOAT32(buf), cues) && cues.empty());
	}

	void test_invalid_sound_queries_and_failed_reload_preserve_previous_results() {
		MenuTimeline menu;
		Diagnostic error;
		Common::Array<CinematicCue> cues(1);
		cues[0].id = 99;
		TS_ASSERT(!menu.sampleSounds(0, cues));
		TS_ASSERT(menu.parse(Writer(kValid).submenu(false), error));
		for (uint bits : {0x7fc00000u, 0x7f800000u, 0xff800000u}) {
			byte buf[4];
			WRITE_LE_UINT32(buf, bits);
			TS_ASSERT(!menu.sampleSounds(READ_LE_FLOAT32(buf), cues));
			TS_ASSERT(cues.size() == 1 && cues[0].id == 99);
		}
		TS_ASSERT(!menu.parse(Writer(kBadTimeBounds).build(false, true), error));
		TS_ASSERT(!menu.parse(Writer(kBadTail).build(false, true), error));
		TS_ASSERT(menu.sampleSounds(0.75f, cues) && cues.size() == 2 && cues[1].target == "ui_menu_sign_parent");
		TS_ASSERT(menu.parse(Writer(kValid).submenu(true), error));
		TS_ASSERT(menu.sampleSounds(0.75f, cues) && cues.size() == 1);
		TS_ASSERT(menu.parse(Writer(kValid).build(true), error));
		TS_ASSERT(menu.sampleSounds(0.75f, cues) && cues.empty());
	}

	void test_failed_load_and_bad_queries_do_not_change_results() {
		MenuTimeline menu;
		Diagnostic error;
		MenuValue v;
		const uint64 fov = 0x284a26cda9e45d2dULL;
		TS_ASSERT(!menu.sample("cam_menu", fov, 0, v));
		TS_ASSERT(menu.parse(Writer(kValid).build(), error));
		TS_ASSERT(menu.sample("cam_menu", fov, 0, v));
		TS_ASSERT(!menu.sample("cam_menu", 0, 0, v));
		TS_ASSERT(!menu.sample("missing", fov, 0, v));
		TS_ASSERT(!menu.sample(Common::String("cam_menu\0suffix", 15), fov, 0, v));
		for (uint bits : {0x7fc00000u, 0x7f800000u, 0xff800000u}) {
			byte buf[4];
			WRITE_LE_UINT32(buf, bits);
			TS_ASSERT(!menu.sample("cam_menu", fov, READ_LE_FLOAT32(buf), v));
		}
		TS_ASSERT_EQUALS(v.components[0], 60);
		for (int i = kBadVersion; i <= kBadDuration; ++i) {
			TSM_ASSERT(Common::String::format("Fault %d", i).c_str(), !menu.parse(Writer((Fault)i).build(), error));
			TS_ASSERT(!error.code.empty());
			TS_ASSERT(!error.resource.empty());
		}
		TS_ASSERT_EQUALS(menu.duration(), 3);
		TS_ASSERT(menu.sample("cam_menu", fov, 1, v));
		TS_ASSERT_EQUALS(v.components[0], 35);
	}

	void test_rejects_wrong_member_truncation_and_trailing_bytes() {
		MenuTimeline menu;
		Diagnostic error;
		ChoreDefinition good = Writer(kValid).build();
		ChoreDefinition bad = good;
		for (const char *name : {"", "ui_menu_close.chore", "../ui_menu_open.chore", "other.chore"}) {
			bad.filename = name;
			TS_ASSERT(!menu.parse(bad, error));
		}
		bad = good;
		bad.bytes.push_back(0);
		TS_ASSERT(!menu.parse(bad, error));
		for (uint n = 0; n < good.bytes.size(); ++n) {
			bad.bytes.resize(n);
			if (n)
				bad.bytes[n - 1] = good.bytes[n - 1];
			TS_ASSERT(!menu.parse(bad, error));
		}
		TS_ASSERT_EQUALS(menu.duration(), 0);
	}
};
