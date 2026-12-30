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
#include "telltale/animation.h"
#include "telltale/scene_inline.h"
#include "telltale/preferences.h"

class TelltaleAnimationTestSuite : public CxxTest::TestSuite {
	using Buffer = Telltale::ByteBuffer;

	static void symbol(Buffer &b, const char *name) {
		uint64 h = Telltale::Preferences::hash(name, strlen(name));
		TelltaleFixtures::word(b, (uint32)h);
		TelltaleFixtures::word(b, (uint32)(h >> 32));
	}

	struct Bits {
		Buffer data;
		uint pos = 0;

		void put(uint value, uint count) {
			for (uint i = 0; i < count; ++i, ++pos) {
				if (!(pos % 8))
					data.push_back(0);
				data.back() |= ((value >> i) & 1) << (pos % 8);
			}
		}
	};

	static void track(Buffer &b, bool rotation, bool twoKeys = false) {
		Bits v;
		v.put(twoKeys ? 2 : 31, 10);
		v.put(rotation ? 3 : 1, 3); // width of the X bit count
		v.put(0, 6); // no Y or Z
		if (rotation)
			v.put(3, 3); // W
		v.put(0, 4);
		v.put(rotation ? 6 : 5, 4); // unit range
		v.put(4, 3); // five-bit run lengths
		v.put(1, 3); // linear
		if (rotation) {
			// Start at identity, rotate to (.6, 0, 0, .8) and hold.
			v.put(0, 7);
			v.put(1, 5);
			v.put(0, 1);
			v.put(4, 3);
			v.put(4, 3);
			v.put(1, 5);
			v.put(12, 4);
			v.put(6, 4);
			if (!twoKeys) {
				v.put(0, 7);
				v.put(29, 5);
			}
		} else {
			// X starts at one. Two zero accelerations give two and three.
			v.put(0, 1);
			v.put(1, 1);
			v.put(1, 5);
			v.put(1, 1);
			v.put(1, 1);
			v.put(0, 1);
			v.put(2, 5);
			v.put(0, 2);
			v.put(28, 5);
		}
		b.push_back(v.data.size());
		b.push_back(v.data);
		if (twoKeys) {
			b.push_back(2);
			b.push_back(8);
			b.push_back(0xa0);
		} else {
			TelltaleFixtures::word(b, 3 | (0x07e020 << 8));
		}
	}

	static Buffer clip(bool single, bool twoKeys = false) {
		using namespace TelltaleFixtures;
		Buffer b((const byte *)"ERTM", 4);
		word(b, 3);
		symbol(b, "Animation"); word(b, 0x05c681be);
		symbol(b, "Flags"); word(b, 0x1d4adba7);
		symbol(b, "Symbol"); word(b, 0x8472f3d3);
		word(b, 1); word(b, 0); symbol(b, "wind.anm");
		scalar(b, twoKeys ? 1.0f / 30 : 1);
		word(b, 0); word(b, 2); word(b, 2);
		symbol(b, "CompressedQuaternionKeys2"); word(b, 1);
		symbol(b, "tip"); word(b, 0x03000000); track(b, true, twoKeys);
		symbol(b, single ? "SingleVector3Value" : "CompressedVector3Keys2"); word(b, 1);
		symbol(b, "tip"); word(b, 0x03000200);
		if (single)
			word(b, (1u << 30) | (1023u << 20) | (341u << 10));
		else
			track(b, false);
		WRITE_LE_UINT32(b.data() + 64, b.size() - 64);
		return b;
	}

	static uint64 tip() {
		return Telltale::Preferences::hash("tip", 3);
	}

	static Buffer sparseVector(uint32 step, uint bits = 1) {
		Buffer b = clip(false);
		b.resize(b.size() - 5);
		// Keep the first three translations. Switch to an explicit time step
		// after two samples at the default rate.
		b[139] = 6;
		b[140] = 3;
		Bits t;
		t.put(4, 3);
		t.put(1, 3);
		t.put(0, 4);
		t.put(7, 3);
		t.put(1, 1);
		t.put(0, 4);
		t.put(2, 2);
		t.put(0, 1);
		t.put(bits, 4);
		t.put(1, 2);
		t.put(step, 32);
		t.put((1u << bits) - 1, bits);
		b.push_back(t.data.size());
		b.push_back(t.data);
		WRITE_LE_UINT32(b.data() + 64, b.size() - 64);
		return b;
	}

	static Buffer tinySteps(uint32 first, uint32 scale, uint code, bool second) {
		Buffer b = clip(false);
		b.resize(139);
		// Four X values 1, 2, 3, 4 with one unit of change each.
		Bits v;
		v.put(4, 10);
		v.put(1, 3);
		v.put(0, 6);
		v.put(0, 4);
		v.put(5, 4);
		v.put(2, 3);
		v.put(1, 3);
		v.put(0, 1);
		v.put(1, 1);
		v.put(4, 3);
		v.put(15, 4);
		b.push_back(v.data.size());
		b.push_back(v.data);

		// Start at zero, advance by two tiny intervals and end at one second.
		Bits t;
		t.put(2, 3);
		t.put(1, 3);
		t.put(0, 4);
		t.put(7, 3);
		t.put(1, 1);
		t.put(0, 2);
		t.put(1, 2);
		auto step = [&t](bool difference, uint32 range, uint value) {
			t.put(difference, 1);
			t.put(2, 2);
			t.put(1, 2);
			t.put(range, 32);
			t.put(value, 2);
		};
		step(false, first, 3);
		step(second, scale, code);
		step(false, 0x3f800000, 3);
		b.push_back(t.data.size());
		b.push_back(t.data);
		WRITE_LE_UINT32(b.data() + 64, b.size() - 64);
		return b;
	}

	static void scalar(Buffer &b, float value) {
		byte raw[4];
		WRITE_LE_FLOAT32(raw, value);
		b.push_back(Buffer(raw, 4));
	}

	static void rotationDescriptors(Buffer &b, bool shared = false) {
		using namespace TelltaleFixtures;
		symbol(b, "KeyframedValue<Quaternion>"); word(b, 0x54b491b4);
		word(b, 0xe7bda403); word(b, 0x918069be); word(b, 0x303ea0ee);
		if (!shared) {
			word(b, 0x8b7cac53); word(b, 0x88e2a404); word(b, 0x09fcf001);
		}
		word(b, 0xacdcdefe); word(b, 0x9c5798c4); word(b, 0xe249caa5);
	}

	static void translationDescriptors(Buffer &b) {
		using namespace TelltaleFixtures;
		symbol(b, "KeyframedValue<Vector3>"); word(b, 0x6765f631);
		word(b, 0x6ef9f5a9); word(b, 0xcb17ba9e); word(b, 0x303ea0ee);
		word(b, 0xf0b327af); word(b, 0x6e9b3398); word(b, 0x57e3ea67);
	}

	static Buffer mixed(uint32 single, bool rootTranslation = false, bool rootRotation = true, bool allPacked = false, bool fixedRotations = false) {
		using namespace TelltaleFixtures;
		Buffer b = clip(true);
		b.resize(44);
		WRITE_LE_UINT32(b.data() + 4, rootTranslation ? 10 : 7);
		rotationDescriptors(b);
		if (rootTranslation)
			translationDescriptors(b);
		word(b, 1); word(b, 0); symbol(b, "motion.anm");
		scalar(b, 1);
		const uint count = 4 + rootRotation + rootTranslation;
		word(b, 0); word(b, count); word(b, count - allPacked - fixedRotations);
		if (!fixedRotations) {
			symbol(b, "CompressedQuaternionKeys2"); word(b, 1 + allPacked);
			symbol(b, "tip"); word(b, 0x03000000); track(b, true);
		}
		if (allPacked) {
			symbol(b, "shaft"); word(b, 0x03000000); track(b, true);
		}
		symbol(b, "CompressedVector3Keys2"); word(b, 1);
		symbol(b, "shaft"); word(b, 0x03000200); track(b, false);
		if (rootRotation) {
			symbol(b, "KeyframedValue<Quaternion>"); word(b, 1);
			word(b, 0x28ec8012); word(b, 0x7dc5f261); word(b, 0x04000000);
			for (uint i = 0; i < 2; ++i) {
				word(b, 0); word(b, 0); word(b, 0); scalar(b, 1);
			}
			word(b, 2);
			for (uint i = 0; i < 2; ++i) {
				scalar(b, i);
				b.push_back('1'); word(b, 2);
				word(b, 0); scalar(b, i ? 0.6f : 0); word(b, 0); scalar(b, i ? 0.8f : 1);
			}
		}
		if (rootTranslation) {
			symbol(b, "KeyframedValue<Vector3>"); word(b, 1);
			word(b, 0x28ec8012); word(b, 0x7dc5f261); word(b, 0x04000000);
			for (uint i = 0; i < 6; ++i)
				word(b, 0);
			word(b, 1); scalar(b, 0); b.push_back('1'); word(b, 2);
			word(b, 0); word(b, 0); scalar(b, 1.25f);
		}
		if (!allPacked) {
			symbol(b, "SingleQuaternionValue"); word(b, 1 + fixedRotations);
			if (fixedRotations) {
				symbol(b, "tip"); word(b, 0x03000000); word(b, 0);
			}
			symbol(b, "shaft"); word(b, 0x03000000); word(b, single);
		}
		symbol(b, "SingleVector3Value"); word(b, 1);
		symbol(b, "tip"); word(b, 0x03000200); word(b, 0);
		const uint start = rootTranslation ? 148 : 112;
		WRITE_LE_UINT32(b.data() + start, b.size() - start);
		return b;
	}

	static Buffer transform(bool constantJoints = false) {
		using namespace TelltaleFixtures;
		Buffer b = clip(true);
		b.resize(44);
		WRITE_LE_UINT32(b.data() + 4, 10);
		rotationDescriptors(b);
		translationDescriptors(b);
		word(b, 1); word(b, 0); symbol(b, "motion.anm");
		scalar(b, 10);
		word(b, 0); word(b, constantJoints ? 5 : 2); word(b, constantJoints ? 4 : 2);
		for (bool rotation : {true, false}) {
			symbol(b, rotation ? "KeyframedValue<Quaternion>" : "KeyframedValue<Vector3>");
			word(b, constantJoints && rotation ? 2 : 1);
			word(b, 0x66da9111); word(b, 0xe4697428); word(b, 0x04000000);
			for (uint i = 0; i < 2; ++i) {
				word(b, 0); word(b, 0); word(b, 0);
				if (rotation)
					scalar(b, 1);
			}
			word(b, rotation ? 2 : 3);
			for (uint i = 0; i < (rotation ? 2u : 3u); ++i) {
				scalar(b, !i ? 0 : rotation || i == 2 ? 10 : 2);
				const bool step = !rotation && i == 1;
				b.push_back(step ? '0' : '1');
				word(b, step ? 1 : 2);
				scalar(b, rotation ? 0 : i * 4);
				word(b, 0);
				scalar(b, rotation && i ? 0.6f : 0);
				if (rotation)
					scalar(b, i ? 0.8f : 1);
			}
			if (rotation && constantJoints) {
				word(b, 0x28ec8012); word(b, 0x7dc5f261); word(b, 0x04000000);
				for (uint i = 0; i < 2; ++i) {
					word(b, 0); word(b, 0); word(b, 0); scalar(b, 1);
				}
				word(b, 1); word(b, 0); b.push_back('1'); word(b, 2);
				word(b, 0); word(b, 0); word(b, 0); scalar(b, 1);
			}
		}
		if (constantJoints) {
			symbol(b, "SingleQuaternionValue"); word(b, 1);
			symbol(b, "tip"); word(b, 0x03000000); word(b, 0);
			symbol(b, "SingleVector3Value"); word(b, 1);
			symbol(b, "tip"); word(b, 0x03000200); word(b, 0);
		}
		WRITE_LE_UINT32(b.data() + 148, b.size() - 148);
		return b;
	}

	static Buffer withProperty(bool visible, uint &start, bool direct = false) {
		using namespace TelltaleFixtures;
		const bool skeletal = visible && !direct;
		const Buffer src = skeletal ? mixed(0, true) : transform();
		Buffer b(src.data(), 44);
		WRITE_LE_UINT32(b.data() + 4, 13);
		const char *type = visible ? "KeyframedValue<bool>" : "KeyframedValue<float>";
		symbol(b, type); word(b, 0x34f09fe2);
		word(b, visible ? 0x4a5ffa6e : 0x8a23328d); word(b, visible ? 0x954b47e4 : 0x6c1b0ba3); word(b, 0x303ea0ee);
		word(b, 0x8b7cac53); word(b, 0x88e2a404); word(b, 0x09fcf001);
		word(b, visible ? 0x81ed2bf7 : 0xe2065e7e); word(b, visible ? 0x5c7125ac : 0xe2eb8a63); word(b, 0x07e47823);
		rotationDescriptors(b, true);
		translationDescriptors(b);
		// Insert the property between the compressed and direct channels.
		const uint at = 160 + (skeletal ? 24 + 15 + 24 + 12 : 0);
		b.push_back(Buffer(src.data() + 128, at - 128));
		WRITE_LE_UINT32(b.data() + 188, skeletal ? 7 : 3);
		WRITE_LE_UINT32(b.data() + 192, skeletal ? 7 : 3);
		start = b.size();
		symbol(b, type); word(b, 1);
		if (visible) {
			word(b, 0xcb9e790e); word(b, 0x9c3c5c9d); word(b, 0x05000020);
			b.push_back('1'); b.push_back('1');
		} else {
			symbol(b, "Field of View"); word(b, 0x05000020);
			scalar(b, 0); scalar(b, 1);
		}
		word(b, 3);
		for (uint i = 0; i < 3; ++i) {
			scalar(b, i * (skeletal ? 0.5f : 5));
			b.push_back('1'); word(b, visible || i == 1 ? 1 : 2);
			if (visible)
				b.push_back(i ? '1' : '0');
			else
				scalar(b, 45 + 10 * i);
		}
		b.push_back(Buffer(src.data() + at, src.size() - at));
		WRITE_LE_UINT32(b.data() + 184, b.size() - 184);
		return b;
	}

	static Buffer neutralFace() {
		using namespace TelltaleFixtures;
		Buffer b = clip(true);
		b.resize(44);
		WRITE_LE_UINT32(b.data() + 4, 8);
		word(b, 0xbecede15); word(b, 0xda3d01bd); word(b, 0x7ef6455f);
		word(b, 0xe8ef60ab); word(b, 0x5ba42d3d); word(b, 0x303ea0ee);
		word(b, 0x8b7cac53); word(b, 0x88e2a404); word(b, 0x09fcf001);
		word(b, 0xac024c7e); word(b, 0x7c3b4835); word(b, 0xa66d764e);
		word(b, 0x1ac4a74f); word(b, 0x345ed475); word(b, 0x87d3508d);
		word(b, 1); word(b, 0); symbol(b, "face.anm"); scalar(b, 1);
		word(b, 0); word(b, 3); word(b, 3);
		word(b, 0xbecede15); word(b, 0xda3d01bd); word(b, 1);
		word(b, 0xd0b5f83d); word(b, 0x5838ddbe); word(b, 0x05000020);
		for (uint i = 0; i < 3; ++i) {
			if (i == 2) {
				word(b, 1); scalar(b, 0); b.push_back('1'); word(b, 1);
			}
			symbol(b, "Neutral"); word(b, 0); word(b, 0); word(b, 0); scalar(b, 1);
		}
		symbol(b, "SingleQuaternionValue"); word(b, 1);
		symbol(b, "tip"); word(b, 0x03000000); word(b, 0);
		symbol(b, "SingleVector3Value"); word(b, 1);
		symbol(b, "tip"); word(b, 0x03000200); word(b, 0);
		WRITE_LE_UINT32(b.data() + 124, b.size() - 124);
		return b;
	}

public:
	static Buffer wideVector(uint index, uint32 scale = 0) {
		Buffer b = clip(false);
		b.resize(139);
		Bits v;
		v.put(31, 10);
		v.put(5, 3);
		v.put(0, 6);
		v.put(0, 4);
		v.put(index, 4);
		v.put(4, 3);
		v.put(1, 3);
		v.put(0, 1); v.put(17, 5); v.put(1, 5);
		if (index == 15)
			v.put(scale, 32);
		v.put(131071, 17);
		v.put(0, 1); v.put(0, 5); v.put(30, 5);
		b.push_back(v.data.size());
		b.push_back(v.data);
		TelltaleFixtures::word(b, 3 | (0x07e020 << 8));
		WRITE_LE_UINT32(b.data() + 64, b.size() - 64);
		return b;
	}

	void testStandaloneVisibilityNeedsNoTransformTracks() {
		uint start;
		const auto src = withProperty(true, start, true);
		// Visibility descriptors and the one property group, no pose groups.
		Buffer data(src.data(), 92);
		data.push_back(Buffer(src.data() + 164, 32));
		data.push_back(Buffer(src.data() + start, 60));
		WRITE_LE_UINT32(data.data() + 4, 7);
		WRITE_LE_UINT32(data.data() + 112, data.size() - 112);
		WRITE_LE_UINT32(data.data() + 116, 1);
		WRITE_LE_UINT32(data.data() + 120, 1);
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		bool visible = true;
		TS_ASSERT(animation.sampleVisibility(data, 0, visible));
		TS_ASSERT(!visible);
		TS_ASSERT(animation.sampleVisibility(data, 6, visible));
		TS_ASSERT(visible);
		for (uint offset : {44u, 116u, 136u, 144u, 158u}) {
			Buffer bad = data;
			bad[offset] ^= 1;
			TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		}
	}

	void testDirectJointKeysRequireTheUncompressedAnimationHeader() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer data = transform();
		// Direct rotation and position on a named joint, in bone space.
		for (uint offset : {172u, 282u}) {
			WRITE_LE_UINT64(data.data() + offset, tip());
			WRITE_LE_UINT32(data.data() + offset + 8, offset == 172 ? 0x03000000 : 0x03000200);
		}
		TS_ASSERT(!animation.parse(data, "motion.anm", error));
		WRITE_LE_UINT32(data.data() + 132, 1);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(animation.sample(data, tip(), 5, p, q));
		TS_ASSERT_EQUALS(p.x, 4);
		TS_ASSERT_DELTA(q.z, .31622777f, .00001f);
		for (uint offset : {132u, 172u, 180u, 282u, 290u}) {
			Buffer bad = data;
			bad[offset] ^= 1;
			TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		}
	}

	void testRootMotionCanDrivePropsWithFixedJointRotationsAndSharedScaleGroup() {
		using namespace TelltaleFixtures;
		const Buffer src = mixed(0, true, true, false, true);
		const uint position = src.size() - 16;
		Buffer data(src.data(), position);
		// A scale and a bone position share the SingleVector3Value group.
		WRITE_LE_UINT32(data.data() + position - 4, 2);
		symbol(data, "Render Axis Scale"); word(data, 0x05000020); word(data, 0x3fffffff);
		data.push_back(Buffer(src.data() + position, 16));
		WRITE_LE_UINT32(data.data() + 148, data.size() - 148);
		WRITE_LE_UINT32(data.data() + 152, 7);
		WRITE_LE_UINT32(data.data() + position + 24, 0x03000000);
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		TS_ASSERT(animation.parse(src, "motion.anm", error));
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		Telltale::SceneInlineVector p;
		TS_ASSERT(animation.sampleAxisScale(data, 0, p));
		TS_ASSERT_EQUALS(p.x, 1);
		TS_ASSERT_EQUALS(animation.channels().size(), 2u);
		TS_ASSERT(animation.sampleRootTranslation(data, 0, p));
		TS_ASSERT_EQUALS(p.z, 1.25f);
		for (uint offset : {position, position + 8, position + 24}) {
			Buffer bad = data;
			bad[offset] ^= 1;
			TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		}
	}

	void testSteppedPackedRotationAndExtendedQuaternionRange() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		Buffer data = clip(true);
		// The two-bit tangent starts at bit 33 of the rotation stream.
		data[105] &= ~2;
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		TS_ASSERT(animation.sample(data, tip(), 1.f / 60, p, q));
		TS_ASSERT_EQUALS(q.w, 1);
		TS_ASSERT(animation.sample(data, tip(), 1.f / 30, p, q));
		TS_ASSERT_DELTA(q.x, .6f, .00001f);
		data[105] |= 4;
		TS_ASSERT(!animation.parse(data, "wind.anm", error));
		// The first X delta is 1/7 of the extended six-unit range.
		Bits keys;
		keys.put(31, 10); keys.put(3, 3); keys.put(0, 6); keys.put(3, 3);
		keys.put(3, 4); keys.put(13, 4); keys.put(4, 3); keys.put(1, 3);
		keys.put(0, 1); keys.put(4, 3); keys.put(0, 3); keys.put(1, 5);
		keys.put(1, 3); keys.put(15, 4);
		keys.put(0, 7); keys.put(30, 5);
		data = clip(true);
		Buffer packed(data.data(), 100);
		packed.push_back(keys.data.size());
		packed.push_back(keys.data);
		packed.push_back(Buffer(data.data() + 101 + data[100], data.size() - 101 - data[100]));
		WRITE_LE_UINT32(packed.data() + 64, packed.size() - 64);
		TS_ASSERT(animation.parse(packed, "wind.anm", error));
		TS_ASSERT(animation.sample(packed, tip(), 0, p, q));
		TS_ASSERT_DELTA(q.x, 6.f / sqrtf(85.f), .00001f);
	}

	void testWideVectorComponentsAndExplicitRunScales() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		for (uint index : {7u, 11u, 15u}) {
			Buffer data = wideVector(index, 0x41480000);
			TS_ASSERT(animation.parse(data, "wind.anm", error));
			Telltale::SceneInlineVector position;
			Telltale::SceneInlineQuaternion rotation;
			TS_ASSERT(animation.sample(data, tip(), 1, position, rotation));
			TS_ASSERT_EQUALS(position.x, index == 7 ? 2.0f : index == 11 ? 5.0f : 12.5f);
		}
		for (uint32 scale : {0u, 1u, 0x7fc00000u, 0xbf800000u, 0x7f800000u})
			TS_ASSERT(!animation.parse(wideVector(15, scale), "wind.anm", error));
	}

	void testSecondDifferencesCanCrossTheQuaternionSignBoundary() {
		Buffer src = clip(true);
		Buffer data(src.data(), 100);
		Bits q;
		q.put(31, 10);
		q.put(0, 9); q.put(1, 3);
		q.put(0, 4); q.put(15, 4);
		q.put(4, 3); q.put(1, 3);
		// W first changes by -2, then by another -4 in the second difference.
		q.put(0, 1); q.put(1, 1); q.put(1, 5); q.put(0x40000000, 32); q.put(0, 1);
		q.put(1, 1); q.put(1, 1); q.put(1, 5); q.put(0x40800000, 32); q.put(0, 1);
		q.put(0, 1); q.put(0, 1); q.put(29, 5);
		data.push_back(q.data.size());
		data.push_back(q.data);
		data.push_back(Buffer(src.data() + 111, src.size() - 111));
		WRITE_LE_UINT32(data.data() + 64, data.size() - 64);
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		Telltale::SceneInlineVector position;
		Telltale::SceneInlineQuaternion rotation;
		TS_ASSERT(animation.sample(data, tip(), 1, position, rotation));
		TS_ASSERT_DELTA(rotation.w, -1, 0.00001f);
	}

	void testSparseTimeAllowsRoundingAtFractionalFrames() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer data = transform();
		const float stamp = 2.6666665077209473f;
		for (uint at : {144u, 245u, 364u})
			WRITE_LE_FLOAT32(data.data() + at, stamp);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		TS_ASSERT_EQUALS(animation.frames(), 81u);
		WRITE_LE_FLOAT32(data.data() + 364, stamp - 0.001f);
		TS_ASSERT(!animation.parse(data, "motion.anm", error));
	}

	void testTwoKeysUseTwoByteTimingStream() {
		const Buffer data = clip(true, true);
		Telltale::Diagnostic error;
		Telltale::AnimationClip animation;
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		if (animation.channels().empty())
			return;
		Telltale::SceneInlineVector position;
		Telltale::SceneInlineQuaternion rotation;
		TS_ASSERT(animation.sample(data, tip(), 0, position, rotation));
		TS_ASSERT_DELTA(rotation.w, 1, 0.00001f);
		TS_ASSERT(animation.sample(data, tip(), 1.0f / 30, position, rotation));
		TS_ASSERT_DELTA(rotation.x, 0.6f, 0.00001f);
		TS_ASSERT_DELTA(rotation.w, 0.8f, 0.00001f);

		const auto &channel = animation.channels().front();
		const uint time = channel.rotation + channel.rotationBytes - 2;
		for (uint bit = 0; bit < 16; ++bit) {
			Buffer bad = data;
			bad[time + bit / 8] ^= 1 << (bit % 8);
			TS_ASSERT(!animation.parse(bad, "wind.anm", error));
		}
		Buffer padded = data;
		padded[time - 1] = 3;
		padded.insert_at(time + 2, 0);
		WRITE_LE_UINT32(padded.data() + 64, padded.size() - 64);
		TS_ASSERT(!animation.parse(padded, "wind.anm", error));
	}

	void testZeroDurationPoseRequiresOnlyConstantChannels() {
		using namespace TelltaleFixtures;
		Buffer data = clip(true);
		data.resize(60);
		scalar(data, 0);
		word(data, 0); word(data, 2); word(data, 2);
		symbol(data, "SingleQuaternionValue"); word(data, 1);
		symbol(data, "tip"); word(data, 0x03000000); word(data, 0);
		symbol(data, "SingleVector3Value"); word(data, 1);
		symbol(data, "tip"); word(data, 0x03000200); word(data, 0);
		WRITE_LE_UINT32(data.data() + 64, data.size() - 64);
		Telltale::AnimationClip clipData;
		Telltale::Diagnostic error;
		Common::Array<Telltale::AnimationPose> poses;
		TS_ASSERT(clipData.parse(data, "wind.anm", error));
		TS_ASSERT_EQUALS(clipData.frames(), 1u);
		TS_ASSERT(clipData.sampleAll(data, 2, poses));
		TS_ASSERT_EQUALS(poses.size(), 1u);
		WRITE_LE_FLOAT32(data.data() + 60, 0.001f);
		TS_ASSERT(!clipData.parse(data, "wind.anm", error));
		data = clip(true);
		WRITE_LE_FLOAT32(data.data() + 60, 0);
		TS_ASSERT(!clipData.parse(data, "wind.anm", error));
	}

	void testAuxiliaryBooleanPairDoesNotHideActor() {
		using namespace TelltaleFixtures;
		uint start;
		Buffer src = withProperty(true, start);
		Buffer data(src.data(), start + 8);
		word(data, 2);
		for (uint i = 0; i < 2; ++i) {
			symbol(data, i ? "auxiliary b" : "auxiliary a"); word(data, 0x17000000);
			data.push_back('1'); data.push_back('1');
			word(data, 1); scalar(data, 0); data.push_back('1'); word(data, 1);
			data.push_back(i ? '0' : '1');
		}
		data.push_back(Buffer(src.data() + start + 60, src.size() - start - 60));
		WRITE_LE_UINT32(data.data() + 184, data.size() - 184);
		WRITE_LE_UINT32(data.data() + 188, 8);
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		bool visible = true;
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		TS_ASSERT(!animation.sampleVisibility(data, 0, visible));
		TS_ASSERT(visible);
		Buffer bad = data;
		bad[start + 67] = 'x';
		TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		bad = data;
		bad[start + 51] = 5;
		TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		bad = data;
		memcpy(bad.data() + start + 40, data.data() + start + 12, 8);
		TS_ASSERT(!animation.parse(bad, "motion.anm", error));
	}

	void testRenamedArchiveMemberStillRequiresAValidHeader() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer data = clip(true);
		TS_ASSERT(!animation.parse(data, "renamed.anm", error));
		TS_ASSERT(animation.parse(data, "renamed.anm", error, Telltale::AnimationClip::kArchiveName));
		WRITE_LE_UINT64(data.data() + 52, 0);
		TS_ASSERT(!animation.parse(data, "renamed.anm", error, Telltale::AnimationClip::kArchiveName));
	}

	void testTimedEmptyPropClipDoesNotRetainThePreviousPose() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer data = clip(true);
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		data.resize(76);
		WRITE_LE_UINT32(data.data() + 64, 12);
		WRITE_LE_UINT64(data.data() + 68, 0);
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		Common::Array<Telltale::AnimationPose> poses;
		poses.emplace_back();
		TS_ASSERT(animation.sampleAll(data, 0.1f, poses));
		TS_ASSERT(poses.empty());
		data[68] = 1;
		TS_ASSERT(!animation.parse(data, "wind.anm", error));
	}

	void testPropVisibilityAndIndependentAxisScale() {
		using namespace TelltaleFixtures;
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		uint start;
		const Buffer plain = withProperty(true, start, true);
		TS_ASSERT(animation.parse(plain, "motion.anm", error));
		bool visible = true;
		TS_ASSERT(animation.sampleVisibility(plain, 0, visible));
		TS_ASSERT(!visible);
		TS_ASSERT(animation.sampleVisibility(plain, 6, visible));
		TS_ASSERT(visible);

		Buffer single = plain;
		symbol(single, "SingleVector3Value"); word(single, 1);
		symbol(single, "Render Axis Scale"); word(single, 0x05000020);
		word(single, 0x3fffffff);
		WRITE_LE_UINT32(single.data() + 184, single.size() - 184);
		WRITE_LE_UINT32(single.data() + 188, 4);
		WRITE_LE_UINT32(single.data() + 192, 4);
		TS_ASSERT(animation.parse(single, "motion.anm", error));
		Telltale::SceneInlineVector scale;
		TS_ASSERT(animation.sampleAxisScale(single, 4, scale));
		TS_ASSERT_EQUALS(scale.x, 1);
		TS_ASSERT_EQUALS(animation.channels().size(), 1u);
		single[single.size() - 16] ^= 1;
		TS_ASSERT(!animation.parse(single, "motion.anm", error));

		Buffer packed(plain.data(), start);
		symbol(packed, "CompressedVector3Keys2"); word(packed, 1);
		symbol(packed, "Render Axis Scale"); word(packed, 0x05000020);
		Bits values;
		values.put(301, 10);
		values.put(1, 3); values.put(0, 6);
		values.put(0, 4); values.put(5, 4); values.put(7, 3);
		values.put(5, 3); // tangents per run
		for (uint i = 0; i < 4; ++i) {
			values.put(0, 1); values.put(i < 2, 1);
			values.put(i == 3 ? 255 : i == 2 ? 44 : 1, 8);
			values.put(i ? 1 : 0, 2); // hold the first key
			if (i < 2)
				values.put(1, 1);
		}
		packed.push_back(values.data.size());
		packed.push_back(values.data);
		packed.push_back(4);
		word(packed, 0x2038u | 46u << 14 | 1u << 22 | 255u << 23);
		packed.push_back(Buffer(plain.data() + start, plain.size() - start));
		WRITE_LE_UINT32(packed.data() + 184, packed.size() - 184);
		WRITE_LE_UINT32(packed.data() + 188, 4);
		WRITE_LE_UINT32(packed.data() + 192, 4);
		TS_ASSERT(animation.parse(packed, "motion.anm", error));
		TS_ASSERT(animation.sampleAxisScale(packed, 1.0f / 60, scale));
		TS_ASSERT_EQUALS(scale.x, 1);
		TS_ASSERT(animation.sampleAxisScale(packed, 1.0f / 30, scale));
		TS_ASSERT_EQUALS(scale.x, 2);
	}

	void testIndependentVisibilityAndFieldOfViewSamples() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		uint start;
		Buffer actor = withProperty(true, start);
		const auto camera = withProperty(false, start);
		bool visible = true;
		float fov = 73;
		TS_ASSERT(animation.parse(actor, "motion.anm", error));
		TS_ASSERT(animation.sampleVisibility(actor, 0.49f, visible));
		TS_ASSERT(!visible);
		TS_ASSERT(animation.sampleVisibility(actor, 0.5f, visible));
		TS_ASSERT(visible);
		TS_ASSERT(!animation.sampleFieldOfView(actor, 0, fov));
		TS_ASSERT_EQUALS(fov, 73);
		actor.back() ^= 1;
		TS_ASSERT(!animation.sampleVisibility(actor, 0, visible));
		TS_ASSERT(visible);
		TS_ASSERT(animation.parse(camera, "motion.anm", error));
		TS_ASSERT(!animation.sampleVisibility(camera, 0, visible));
		TS_ASSERT(animation.sampleFieldOfView(camera, 2.5f, fov));
		TS_ASSERT_EQUALS(fov, 50);
		TS_ASSERT(animation.sampleFieldOfView(camera, 7.5f, fov));
		TS_ASSERT_EQUALS(fov, 55);
		TS_ASSERT(animation.sampleFieldOfView(camera, 15, fov));
		TS_ASSERT_EQUALS(fov, 65);
		const auto neutral = neutralFace();
		TS_ASSERT(animation.parse(neutral, "face.anm", error));
		TS_ASSERT(!animation.sampleFieldOfView(neutral, 1, fov));
		TS_ASSERT(!animation.sampleVisibility(neutral, 1, visible));
		TS_ASSERT_EQUALS(fov, 65);
		TS_ASSERT(visible);
	}

	void testPropertyProfileRequiresMatchingChannelsAndDescriptors() {
		Telltale::AnimationClip clip;
		Telltale::Diagnostic error;
		for (bool visible : {true, false}) {
			uint start;
			const auto data = withProperty(visible, start);
			TS_ASSERT(clip.parse(data, "motion.anm", error));
			TS_ASSERT_EQUALS(clip.channels().size(), visible ? 2u : 1u);
			const uint key = start + (visible ? 30 : 36);
			for (uint n : {44u, 52u, 56u, 68u, 80u, 92u, 160u, start, start + 8, start + 12,
			               start + 20, start + 24, key - 4, key, key + 4, key + 5}) {
				Buffer bad = data;
				bad[n] ^= 1;
				TS_ASSERT(!clip.parse(bad, "motion.anm", error));
			}
			Buffer bad = data;
			if (visible)
				bad[key + 9] = '2';
			else
				WRITE_LE_FLOAT32(bad.data() + key + 9, 180);
			TS_ASSERT(!clip.parse(bad, "motion.anm", error));
			Common::Array<Telltale::AnimationPose> poses;
			TS_ASSERT(clip.sampleAll(data, 0.5f, poses));
		}
	}

	void testNeutralFacePropertyRequiresTheCompleteDefaultRecord() {
		Telltale::AnimationClip clip;
		Telltale::Diagnostic error;
		const auto data = neutralFace();
		TS_ASSERT(clip.parse(data, "face.anm", error));
		TS_ASSERT_EQUALS(clip.channels().size(), 1u);
		for (uint i = 136; i < 245; ++i) {
			Buffer bad = data;
			bad[i] ^= 1;
			TS_ASSERT(!clip.parse(bad, "face.anm", error));
		}
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(clip.sample(data, tip(), 0, p, q));
		TS_ASSERT_EQUALS(q.w, 1);
	}

	void testOnlyMeasuredAnimationNamesAcceptAlternateSymbols() {
		static const struct {
			const char *member;
			const char *header;
		} names[] = {
			{"LeChuckDemon_headGesture_bob.anm", "LeChuck_headGesture_bob.anm"},
			{"LeChuckDemon_headGesture_lookDown.anm", "LeChuck_headGesture_lookDown.anm"},
			{"LeChuckDemon_headGesture_lookLeft.anm", "LeChuck_headGesture_lookLeft.anm"},
			{"LeChuckDemon_headGesture_lookRight.anm", "LeChuck_headGesture_lookRight.anm"},
			{"LeChuckDemon_headGesture_lookUp.anm", "LeChuck_headGesture_lookUp.anm"},
			{"sk14_idle_LeChuckDemon.ANM", "sk14_idle_LeChuck.anm"},
			{"sk14_LeChuckDemon_fedUp.anm", "sk14_LeChuck_fedUp.anm"}
		};
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		for (uint i = 0; i < ARRAYSIZE(names); ++i) {
			Buffer data = clip(true);
			const auto &name = names[i];
			WRITE_LE_UINT64(data.data() + 52, Telltale::Preferences::hash(name.member, strlen(name.member)));
			TS_ASSERT(animation.parse(data, name.member, error));
			TS_ASSERT(!animation.parse(data, name.header, error));
			WRITE_LE_UINT64(data.data() + 52, Telltale::Preferences::hash(name.header, strlen(name.header)));
			TS_ASSERT(animation.parse(data, name.member, error));
			TS_ASSERT(!animation.parse(data, names[(i + 1) % ARRAYSIZE(names)].member, error));
			data.back() |= 0xc0;
			TS_ASSERT(!animation.parse(data, name.member, error));
		}
		Buffer data = clip(true);
		const char *other = "LeChuck_headGesture_nod.anm";
		WRITE_LE_UINT64(data.data() + 52, Telltale::Preferences::hash(other, strlen(other)));
		TS_ASSERT(!animation.parse(data, "LeChuckDemon_headGesture_nod.anm", error));
		const char *left = "sk14_move_LeChuckDemonTurnLeft90.anm";
		const char *right = "sk14_move_LeChuckDemonTurnRight90.anm";
		WRITE_LE_UINT64(data.data() + 52, 0x814f6db67db56425ULL);
		TS_ASSERT(animation.parse(data, left, error));
		TS_ASSERT(!animation.parse(data, right, error));
		WRITE_LE_UINT64(data.data() + 52, 0x4b33b690872706a1ULL);
		TS_ASSERT(animation.parse(data, right, error));
		TS_ASSERT(!animation.parse(data, left, error));
	}

	void testIdentityCanRetainAnAxisOnTheOctantBoundary() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		for (uint32 code : {(510u * 510) << 14, ((500u * 500 + 1000) << 14) | 1u, ((510u * 510 + 1020) << 14) | 1u}) {
			const auto bytes = mixed(code);
			TS_ASSERT(animation.parse(bytes, "motion.anm", error));
			Telltale::SceneInlineVector p;
			Telltale::SceneInlineQuaternion q;
			TS_ASSERT(animation.sample(bytes, Telltale::Preferences::hash("shaft", 5), 0.25f, p, q));
			TS_ASSERT_EQUALS(q.x, 0);
			TS_ASSERT_EQUALS(q.y, 0);
			TS_ASSERT_EQUALS(q.z, 0);
			TS_ASSERT_EQUALS(q.w, 1);
		}
		TS_ASSERT(!animation.parse(mixed((510u * 510 + 2) << 14), "motion.anm", error));
		TS_ASSERT(!animation.parse(mixed((511u * 511) << 14), "motion.anm", error));
	}

	void testMovingJointsCanHaveConstantRotationsUnderAnimatedRoot() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		auto bytes = mixed(0, false, true, false, true);
		TS_ASSERT(animation.parse(bytes, "motion.anm", error));
		Common::Array<Telltale::AnimationPose> poses;
		TS_ASSERT(animation.sampleAll(bytes, 1, poses));
		TS_ASSERT_EQUALS(poses.size(), 2u);
		if (poses.size() == 2) {
			TS_ASSERT_EQUALS(poses[0].position.x, 3);
			TS_ASSERT_EQUALS(poses[0].rotation.w, 1);
			TS_ASSERT_EQUALS(poses[1].position.x, -1);
		}
		// An unmatched constant vector is still invalid.
		WRITE_LE_UINT64(bytes.data() + bytes.size() - 16, 77);
		TS_ASSERT(!animation.parse(bytes, "motion.anm", error));
	}

	void testAllRotationsPackedWithMixedTranslations() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const auto bytes = mixed(0, true, true, true);
		TS_ASSERT(animation.parse(bytes, "motion.anm", error));
		Common::Array<Telltale::AnimationPose> poses;
		TS_ASSERT(animation.sampleAll(bytes, 1, poses));
		TS_ASSERT_EQUALS(poses.size(), 2u);
		if (poses.size() == 2) {
			TS_ASSERT_EQUALS(poses[0].position.x, -1);
			TS_ASSERT_EQUALS(poses[1].position.x, 3);
		}
	}

	void testSingleVectorEscapeUsesThreeLiteralComponents() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer b = clip(true);
		WRITE_LE_UINT32(b.data() + b.size() - 4, 0xffffffff);
		scalar(b, 3); scalar(b, -37.5f); scalar(b, 0);
		WRITE_LE_UINT32(b.data() + 64, b.size() - 64);
		TS_ASSERT(animation.parse(b, "wind.anm", error));
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(animation.sample(b, tip(), 1, p, q));
		TS_ASSERT_EQUALS(p.x, 3);
		TS_ASSERT_EQUALS(p.y, -37.5f);
		TS_ASSERT_EQUALS(p.z, 0);
		for (uint n = b.size() - 12; n < b.size(); ++n) {
			Buffer cut(b.data(), n);
			WRITE_LE_UINT32(cut.data() + 64, n - 64);
			TS_ASSERT(!animation.parse(cut, "wind.anm", error));
		}
		b[b.size() - 16] ^= 1;
		TS_ASSERT(!animation.parse(b, "wind.anm", error));
		b[b.size() - 16] ^= 1;
		WRITE_LE_UINT32(b.data() + b.size() - 8, 0x7f800000);
		TS_ASSERT(!animation.parse(b, "wind.anm", error));
	}

	void testLongPackedTrackUsesSplitUniformTimeRuns() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const auto shortClip = clip(true);
		Buffer b(shortClip.data(), 100);
		WRITE_LE_FLOAT32(b.data() + 60, 475.0f / 30);
		Bits v, t;
		v.put(476, 10); v.put(0, 20); v.put(7, 3); v.put(1, 3);
		t.put(0, 3); t.put(7, 3); t.put(0, 7);
		for (uint run : {221u, 255u}) {
			v.put(0, 1); v.put(run, 8);
			t.put(1, 1); t.put(run, 8);
		}
		b.push_back(v.data.size()); b.push_back(v.data);
		b.push_back(t.data.size());
		const uint offset = b.size();
		b.push_back(t.data);
		b.push_back(Buffer(shortClip.data() + shortClip.size() - 28, 28));
		WRITE_LE_UINT32(b.data() + 64, b.size() - 64);
		TS_ASSERT(animation.parse(b, "wind.anm", error));
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(animation.sample(b, tip(), 15.8f, p, q));
		TS_ASSERT_EQUALS(q.w, 1);
		for (uint i = 0; i < 4; ++i) {
			b[offset + i] ^= 0x10;
			TS_ASSERT(!animation.parse(b, "wind.anm", error));
			b[offset + i] ^= 0x10;
		}
	}

	void testActorMotionWithAConstantJointAndRootRotation() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer data = transform(true);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		Common::Array<Telltale::AnimationPose> poses;
		TS_ASSERT(animation.sampleAll(data, 10, poses));
		TS_ASSERT_EQUALS(poses.size(), 2u);
		if (poses.size() == 2) {
			TS_ASSERT_EQUALS(poses[0].position.x, 8);
			TS_ASSERT_EQUALS(poses[1].rotation.w, 1);
		}
		WRITE_LE_UINT64(data.data() + data.size() - 16, 77);
		TS_ASSERT(!animation.parse(data, "motion.anm", error));
	}

	void testRootTranslationRequiresTheControlGroup() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const Buffer data = mixed(0, true);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		TS_ASSERT(!animation.parse(mixed(0, true, false), "motion.anm", error));
		Telltale::SceneInlineVector p;
		TS_ASSERT(animation.sampleRootTranslation(data, 0.75f, p));
		TS_ASSERT_DELTA(p.z, 1.25f, 0.00001f);
	}

	void testSampleAllKeepsJointOrderAndPreviousResultOnFailure() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Buffer data = mixed(1024u << 3);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		Common::Array<Telltale::AnimationPose> poses;
		TS_ASSERT(animation.sampleAll(data, 1, poses));
		TS_ASSERT_EQUALS(poses.size(), 2u);
		if (poses.size() != 2)
			return;
		TS_ASSERT_EQUALS(poses[0].joint, tip());
		TS_ASSERT_DELTA(poses[0].rotation.x, 0.6f, 0.00001f);
		TS_ASSERT_EQUALS(poses[1].joint, Telltale::Preferences::hash("shaft", 5));
		TS_ASSERT_DELTA(poses[1].rotation.w, 0.74975568f, 0.00001f);
		TS_ASSERT_DELTA(poses[1].position.x, 3, 0.00001f);
		data.back() ^= 4;
		TS_ASSERT(!animation.sampleAll(data, 0, poses));
		TS_ASSERT_EQUALS(poses.size(), 2u);
		TS_ASSERT(!poses.empty() && poses.back().position.x == 3);
	}

	void testRootRotationIsIndependentOfJointChannels() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const Buffer data = mixed(0);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		Telltale::SceneInlineQuaternion q;
		Telltale::SceneInlineVector p;
		p.x = 7;
		TS_ASSERT(animation.sampleRootRotation(data, 0.5f, q));
		TS_ASSERT_DELTA(q.y, 0.31622777f, 0.00001f);
		TS_ASSERT(!animation.sampleRootTranslation(data, 0, p));
		TS_ASSERT_EQUALS(p.x, 7);
		const Buffer plain = clip(false);
		TS_ASSERT(animation.parse(plain, "wind.anm", error));
		TS_ASSERT(!animation.sampleRootRotation(plain, 0, q));
		TS_ASSERT_DELTA(q.y, 0.31622777f, 0.00001f);
	}

	void testJointPairingAcrossGroupsAndPackedAxis() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const uint64 shaft = Telltale::Preferences::hash("shaft", 5);
		// Negative X and Z, half-turn, 45 degrees in both axis angles.
		const uint32 code = 5u | (2047u << 3) | ((255u * 255 + 255) << 14);
		const Buffer data = mixed(code);
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		TS_ASSERT_EQUALS(animation.channels().size(), 2u);
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(animation.sample(data, shaft, 1, p, q));
		TS_ASSERT_DELTA(p.x, 3, 0.00001f);
		TS_ASSERT_DELTA(q.x, -0.5f, 0.00001f);
		TS_ASSERT_DELTA(q.y, 0.70710678f, 0.00001f);
		TS_ASSERT_DELTA(q.z, -0.5f, 0.00001f);
		TS_ASSERT_DELTA(q.w, 0, 0.00001f);
		TS_ASSERT(animation.sample(data, tip(), 1, p, q));
		TS_ASSERT_EQUALS(p.x, -1);
		TS_ASSERT_DELTA(q.x, 0.6f, 0.00001f);
		for (uint32 bad : {1u, 0xffffffffu})
			TS_ASSERT(!animation.parse(mixed(bad), "motion.anm", error));
		TS_ASSERT(animation.sample(data, shaft, 0, p, q));
		TS_ASSERT_EQUALS(p.x, 1);
		const Buffer identity = mixed(0);
		TS_ASSERT(animation.parse(identity, "motion.anm", error));
		TS_ASSERT(animation.sample(identity, shaft, 0, p, q));
		TS_ASSERT_EQUALS(q.w, 1);
	}

	void testCompressedKeysUseTheirOwnTimeStream() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const Buffer data = sparseVector(0x3f777777); // 29 / 30
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(animation.sample(data, tip(), 31.0f / 60, p, q));
		TS_ASSERT_DELTA(p.x, 2.5f, 0.00001f);
		TS_ASSERT_DELTA(q.w, 0.8f, 0.00001f);
		for (uint bits : {11u, 12u})
			TS_ASSERT(animation.parse(sparseVector(0x3f777777, bits), "wind.anm", error));
		TS_ASSERT(!animation.parse(sparseVector(0x3f777777, 13), "wind.anm", error));
		for (uint32 step : {0u, 1u, 0x7fc00000u, 0x7f800000u, 0x3f000000u, 0xbf777777u})
			TS_ASSERT(!animation.parse(sparseVector(step), "wind.anm", error));
	}

	void testCompressedTimeRejectsSubnormalStepsBeforeRounding() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		// Scale divided by three must be at least the smallest normal float.
		TS_ASSERT(animation.parse(tinySteps(0x00800000, 0x01400000, 1, false), "wind.anm", error));
		TS_ASSERT(!animation.parse(tinySteps(0x00800000, 0x013fffff, 1, false), "wind.anm", error));
		TS_ASSERT(!animation.parse(tinySteps(0x00800000, 0x00800000, 1, true), "wind.anm", error));
		// Subtracting a third of the scale leaves exactly the minimum step.
		// The next larger scale pushes it just below the boundary.
		TS_ASSERT(animation.parse(tinySteps(0x00aaaaab, 0x00800001, 1, true), "wind.anm", error));
		TS_ASSERT(!animation.parse(tinySteps(0x00aaaaab, 0x00800002, 1, true), "wind.anm", error));
	}

	void testCompressedTimeInterpolatesAcrossTinyIntervals() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		byte bits[4];
		WRITE_LE_UINT32(bits, 0x00c00000); // 1.5 times the smallest normal float
		const float seconds = READ_LE_FLOAT32(bits);
		for (uint32 first : {0x00800000u, 0x00800001u}) {
			// For the second input, rounding the timestamp makes the gap subnormal.
			const Buffer data = tinySteps(first, 0x00800000, 3, false);
			TS_ASSERT(animation.parse(data, "wind.anm", error));
			TS_ASSERT(animation.sample(data, tip(), seconds, p, q));
			TS_ASSERT_DELTA(p.x, 2.5f, 0.000001f);
		}
		// A subnormal second difference adds a third of the minimum step.
		const Buffer data = tinySteps(0x00800000, 0x00800000, 2, true);
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		TS_ASSERT(animation.sample(data, tip(), seconds, p, q));
		TS_ASSERT_DELTA(p.x, 2.375f, 0.000001f);
	}

	void testIndependentSparsePoseKeysAndSteppedTranslation() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const Buffer data = transform();
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		TS_ASSERT_EQUALS(animation.frames(), 301u);
		const uint64 joint = 0xe469742866da9111ULL;
		Telltale::SceneInlineVector p;
		Telltale::SceneInlineQuaternion q;
		TS_ASSERT(animation.sample(data, joint, 1, p, q));
		TS_ASSERT_DELTA(p.x, 2, 0.00001f);
		TS_ASSERT(animation.sample(data, joint, 5, p, q));
		TS_ASSERT_EQUALS(p.x, 4);
		TS_ASSERT_DELTA(q.z, 0.31622777f, 0.00001f);
		TS_ASSERT_DELTA(q.w, 0.94868330f, 0.00001f);
		TS_ASSERT(animation.sample(data, joint, 10, p, q));
		TS_ASSERT_EQUALS(p.x, 8);
		TS_ASSERT_DELTA(q.z, 0.6f, 0.00001f);
	}

	void testMalformedSparsePoseIsRejectedAtomically() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const Buffer data = transform();
		TS_ASSERT(animation.parse(data, "motion.anm", error));
		for (uint i = 0; i < data.size(); ++i) {
			Buffer cut(data.data(), i);
			if (i >= 152)
				WRITE_LE_UINT32(cut.data() + 148, i - 148);
			TS_ASSERT(!animation.parse(cut, "motion.anm", error));
		}
		for (uint i : {44u, 80u, 116u, 136u, 148u, 152u, 156u, 160u, 168u,
		               172u, 180u, 184u, 216u, 220u, 224u, 225u, 270u, 282u,
		               290u, 294u, 318u, 322u, 347u, 348u}) {
			Buffer bad = data;
			bad[i] ^= 1;
			TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		}
		for (uint i : {144u, 245u, 343u, 364u}) {
			Buffer changed = data;
			const float t = READ_LE_FLOAT32(data.data() + i);
			WRITE_LE_FLOAT32(changed.data() + i, t + 0.000001f);
			TS_ASSERT(animation.parse(changed, "motion.anm", error));
			WRITE_LE_FLOAT32(changed.data() + i, t + 0.001f);
			TS_ASSERT(!animation.parse(changed, "motion.anm", error));
		}
		for (uint i : {144u, 229u, 241u, 331u}) {
			Buffer bad = data;
			WRITE_LE_UINT32(bad.data() + i, 0x7fc00000);
			TS_ASSERT(!animation.parse(bad, "motion.anm", error));
		}
		TS_ASSERT_EQUALS(animation.frames(), 301u);
	}

	void testSampleTimedRotationAndTranslation() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Telltale::SceneInlineVector position;
		Telltale::SceneInlineQuaternion rotation;
		const Buffer data = clip(false);
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		TS_ASSERT(animation.sample(data, tip(), 1, position, rotation));
		TS_ASSERT_DELTA(position.x, 3, 0.00001f);
		TS_ASSERT_DELTA(rotation.x, 0.6f, 0.00001f);
		TS_ASSERT_DELTA(rotation.w, 0.8f, 0.00001f);
		TS_ASSERT(animation.sample(data, tip(), -1, position, rotation));
		TS_ASSERT_EQUALS(position.x, 1);
		TS_ASSERT_EQUALS(rotation.x, 0);
		TS_ASSERT_EQUALS(rotation.w, 1);
		TS_ASSERT(animation.sample(data, tip(), 1.0f / 120, position, rotation));
		TS_ASSERT_DELTA(position.x, 1.25f, 0.00001f);
		TS_ASSERT_DELTA(rotation.x, 0.16018224f, 0.00001f);
		TS_ASSERT_DELTA(rotation.w, 0.98708746f, 0.00001f);
		TS_ASSERT_EQUALS(rotation.y, 0);
		TS_ASSERT_EQUALS(rotation.z, 0);
		TS_ASSERT_EQUALS(position.y, 0);
		TS_ASSERT_EQUALS(position.z, 0);
	}

	void testStaticTranslationAndInvalidSamplePreserveOutputs() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		Telltale::SceneInlineVector position;
		Telltale::SceneInlineQuaternion rotation;
		const Buffer data = clip(true);
		TS_ASSERT(!animation.sample(data, tip(), 0, position, rotation));
		TS_ASSERT(animation.parse(data, "wind.anm", error));
		Buffer copy = data;
		TS_ASSERT(animation.sample(copy, tip(), 9, position, rotation));
		TS_ASSERT_DELTA(position.x, -1.5f, 0.00001f);
		TS_ASSERT_DELTA(position.y, -0.5f, 0.00001f);
		TS_ASSERT_DELTA(position.z, 1.5f, 0.00001f);
		TS_ASSERT_DELTA(rotation.x, 0.6f, 0.00001f);
		TS_ASSERT(!animation.sample(data, tip() + 1, 0, position, rotation));
		for (uint32 raw : {0x7f800000u, 0xff800000u, 0x7fc00000u}) {
			float invalid;
			memcpy(&invalid, &raw, sizeof(invalid));
			TS_ASSERT(!animation.sample(data, tip(), invalid, position, rotation));
		}
		copy.back() ^= 1;
		TS_ASSERT(!animation.sample(copy, tip(), 0, position, rotation));
		copy.pop_back();
		TS_ASSERT(!animation.sample(copy, tip(), 0, position, rotation));
		TS_ASSERT_DELTA(position.z, 1.5f, 0.00001f);
		TS_ASSERT_DELTA(rotation.x, 0.6f, 0.00001f);
	}

	void testRejectMalformedKeysBeforePublishingChannels() {
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		const auto valid = clip(false);
		TS_ASSERT(animation.parse(valid, "wind.anm", error));
		for (uint offset : {105u, 110u, 144u, 146u}) {
			Buffer bad = valid;
			bad[offset] ^= 0x80;
			TS_ASSERT(!animation.parse(bad, "wind.anm", error));
		}
		Buffer bad = clip(true);
		bad.back() |= 0xc0;
		TS_ASSERT(!animation.parse(bad, "wind.anm", error));
		TS_ASSERT(!animation.channels().empty() && !animation.channels().front().staticTranslation);
	}

	void testPairingUniformTimeAndStaticTranslation() {
		for (bool single : {true, false}) {
			auto bytes = clip(single);
			Telltale::AnimationClip animation;
			Telltale::Diagnostic error;
			TS_ASSERT(animation.parse(bytes, "Wind.ANM", error));
			TS_ASSERT_EQUALS(animation.duration(), 1.0f);
			TS_ASSERT_EQUALS(animation.frames(), 31u);
			TS_ASSERT_EQUALS(animation.channels().size(), 1u);
			if (animation.channels().size() == 1) {
				const auto &channel = animation.channels().front();
				TS_ASSERT_EQUALS(channel.staticTranslation, single);
				TS_ASSERT_EQUALS(channel.rotationBytes, 15u);
				TS_ASSERT_EQUALS(channel.translationBytes, single ? 4u : 12u);
			}
		}
	}

	void testTruncationAndMalformedChannelsPreserveLoadedClip() {
		const auto valid = clip(false);
		Telltale::AnimationClip animation;
		Telltale::Diagnostic error;
		TS_ASSERT(animation.parse(valid, "wind.anm", error));
		for (uint n = 0; n < valid.size(); ++n) {
			Buffer cut(valid.data(), n);
			if (n >= 68)
				WRITE_LE_UINT32(cut.data() + 64, n - 64);
			TS_ASSERT(!animation.parse(cut, "wind.anm", error));
		}
		for (uint offset : {0u, 4u, 8u, 40u, 44u, 48u, 52u, 63u, 64u, 68u, 72u, 76u,
		                   84u, 88u, 96u, 100u, 101u, 111u, 112u, 115u, 123u, 127u, 135u, 139u, 140u, 150u}) {
			Buffer bad = valid;
			bad[offset] ^= 1;
			TS_ASSERT(!animation.parse(bad, "wind.anm", error));
		}
		TS_ASSERT(!animation.parse(valid, "different.anm", error));
		TS_ASSERT_EQUALS(animation.duration(), 1.0f);
		TS_ASSERT_EQUALS(animation.channels().size(), 1u);
	}
};
