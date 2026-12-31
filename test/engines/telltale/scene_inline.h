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

#include "common/endian.h"
#include "telltale/scene_inline.h"
#include "telltale/scenes.h"
#include "telltale/property_sets.h"

class TelltaleSceneInlineTestSuite : public CxxTest::TestSuite {
	using Bytes = Telltale::ByteBuffer;
	using Transform = Telltale::SceneInlineTransform;
	using Diagnostic = Telltale::Diagnostic;
	using SceneAgent = Telltale::SceneAgent;
	using Reader = Telltale::SceneInlineReader;
	using PropertySet = Telltale::PropertySet;
	using PropertyValue = Telltale::PropertyValue;
	static const uint64 kFloatPair = 0xf0205400d4c83ebcULL;
	static const uint64 kFloatPairKey = 0xaad764a73fc0210aULL;
	static const uint64 kFontReference = 0x3f9231d57f64f520ULL;
	static const uint64 kFontReferenceKey = 0x090cae1bfd36f6d1ULL;
	static const uint64 kChoreReference = 0xa5b4e0529a022754ULL;

	static void word(Bytes &bytes, uint32 value) {
		byte encoded[4];
		WRITE_LE_UINT32(encoded, value);
		for (byte valueByte : encoded)
			bytes.push_back(valueByte);
	}

	static void hash(Bytes &bytes, uint64 value) {
		word(bytes, value & 0xffffffff);
		word(bytes, value >> 32);
	}

	static void group(Bytes &bytes, uint64 type, uint32 count) {
		hash(bytes, type);
		word(bytes, count);
	}

	static Bytes fixture(uint32 boolCount = 3, uint32 length = 3, uint64 symbol = 0) {
		Bytes bytes;
		word(bytes, 5);
		group(bytes, 0xcd9c6e605f5af4b4ULL, 1);
		hash(bytes, 1);
		word(bytes, length);
		for (uint32 i = 0; i < length; ++i)
			bytes.push_back('a');
		group(bytes, 0x9004c5587575d6c0ULL, boolCount);
		for (uint32 i = 0; i < boolCount; ++i) {
			hash(bytes, 2 + i);
			bytes.push_back(i % 2 ? '0' : '1');
		}
		group(bytes, 0x004f023463d89fb0ULL, 1);
		hash(bytes, 0x990221055fe50803ULL);
		hash(bytes, symbol);
		group(bytes, 0x394c43af4ff52c94ULL, 1);
		hash(bytes, 0xa1fb3b4404d8c439ULL);
		word(bytes, 0xc0200000); // -2.5
		word(bytes, 0x3f000000); // 0.5
		word(bytes, 0x40e00000); // 7
		group(bytes, 0x62c9e560c8dcec67ULL, 1);
		hash(bytes, 0x53f29be330d2d613ULL);
		word(bytes, 0x00000000);
		word(bytes, 0x3f800000);
		word(bytes, 0x80000000);
		word(bytes, 0x00000000);
		return bytes;
	}

	static void reject(const Bytes &bytes, const char *code = nullptr) {
		Transform result;
		result.position.x = 11;
		result.position.y = 12;
		result.position.z = 13;
		result.quaternion.x = 21;
		result.quaternion.y = 22;
		result.quaternion.z = 23;
		result.quaternion.w = 24;
		result.parentName = "previous";
		result.symbol = 31;
		Diagnostic error;
		TS_ASSERT(!Telltale::SceneInlineReader::parse(bytes, result, error));
		if (code) {
			TS_ASSERT_EQUALS(error.code, code);
		} else {
			TS_ASSERT(!error.code.empty());
		}
		TS_ASSERT_EQUALS(result.position.x, 11);
		TS_ASSERT_EQUALS(result.position.y, 12);
		TS_ASSERT_EQUALS(result.position.z, 13);
		TS_ASSERT_EQUALS(result.quaternion.x, 21);
		TS_ASSERT_EQUALS(result.quaternion.y, 22);
		TS_ASSERT_EQUALS(result.quaternion.z, 23);
		TS_ASSERT_EQUALS(result.quaternion.w, 24);
		TS_ASSERT_EQUALS(result.parentName, "previous");
		TS_ASSERT_EQUALS(result.symbol, 31u);
	}

	static Bytes parentFixture(const Common::String &name = "ui_dialog_parent", uint64 symbol = 0x17b0361b1f024da5ULL) {
		Bytes bytes = fixture(3, name.size(), symbol);
		WRITE_LE_UINT64(bytes.data() + 16, 0x42bf5bf71e37a541ULL);
		memcpy(bytes.data() + 28, name.c_str(), name.size());
		WRITE_LE_UINT32(bytes.data(), 6);
		group(bytes, 0xc16762f7763d62abULL, 1);
		hash(bytes, 42);
		for (uint i = 0; i < 4; ++i)
			word(bytes, 0x3f800000);
		return bytes;
	}

	static Bytes extra(uint64 type, const Bytes &payload, uint64 key = 0xabcdef1234ULL) {
		Bytes bytes = parentFixture();
		WRITE_LE_UINT32(bytes.data(), 7);
		group(bytes, type, 1);
		hash(bytes, key);
		for (byte value : payload)
			bytes.push_back(value);
		return bytes;
	}

	static void string(Bytes &bytes, const char *value) {
		uint32 length = strlen(value);
		word(bytes, length);
		for (uint32 i = 0; i < length; ++i)
			bytes.push_back(value[i]);
	}

	static Bytes choreFixture(const Common::String &name = "candlelight.chore", uint32 prefix = 0,
	                         uint32 count = 1, uint64 key = 0xabcdef1234ULL) {
		Bytes bytes = parentFixture();
		WRITE_LE_UINT32(bytes.data(), 7);
		Bytes reference;
		group(reference, kChoreReference, count);
		hash(reference, key);
		word(reference, prefix);
		word(reference, name.size());
		for (uint32 i = 0; i < name.size(); ++i)
			reference.push_back(name[i]);
		// Insert between the symbol and vector groups.
		bytes.insert_at(bytes.size() - (32 + 36 + 36), reference);
		return bytes;
	}

	static Bytes floatPair(uint32 count = 1, uint64 key = kFloatPairKey,
	                       uint32 first = 0x3f800000, uint32 second = 0x40000000) {
		Bytes bytes;
		group(bytes, kFloatPair, count);
		hash(bytes, key);
		word(bytes, first);
		word(bytes, second);
		return bytes;
	}

	static Bytes withFloatPair(const Bytes &pair) {
		Bytes bytes = choreFixture();
		WRITE_LE_UINT32(bytes.data(), 8);
		// Insert after the Chore reference and before the vector group.
		bytes.insert_at(bytes.size() - (32 + 36 + 36), pair);
		return bytes;
	}

	static Bytes fontReference(const Common::String &name = "fixture.font", uint32 count = 1,
	                           uint64 key = kFontReferenceKey) {
		Bytes bytes;
		group(bytes, kFontReference, count);
		hash(bytes, key);
		word(bytes, name.size());
		for (uint i = 0; i < name.size(); ++i)
			bytes.push_back(name[i]);
		return bytes;
	}

	static Bytes withFontReference(const Bytes &reference, bool last = false) {
		Bytes bytes = withFloatPair(floatPair());
		WRITE_LE_UINT32(bytes.data(), 9);
		bytes.insert_at(last ? bytes.size() : bytes.size() - (32 + 36 + 36), reference);
		return bytes;
	}

	static const uint64 kTextGroup = 0x4dc6f34a18fb8b3eULL;
	static const uint64 kFirstTextKey = 0x438c7970f5adbcb5ULL;
	static const uint64 kSecondTextKey = 0x4e9d04b11a2be74dULL;

	static Bytes textGroup(uint32 count = 1, uint64 firstKey = kFirstTextKey, uint32 firstValue = 2,
	                       uint64 secondKey = kSecondTextKey, uint32 secondValue = 8) {
		Bytes bytes;
		group(bytes, kTextGroup, count);
		hash(bytes, firstKey);
		word(bytes, firstValue);
		if (count == 2) {
			hash(bytes, secondKey);
			word(bytes, secondValue);
		}
		return bytes;
	}

	static Bytes withTextGroup(const Bytes &text, bool last = false) {
		Bytes bytes = parentFixture();
		WRITE_LE_UINT32(bytes.data(), 7);
		bytes.insert_at(last ? bytes.size() : bytes.size() - (32 + 36 + 36), text);
		return bytes;
	}

	static Bytes agentFields() {
		Bytes bytes;
		word(bytes, 8);
		group(bytes, kChoreReference, 3);
		hash(bytes, 0x1a23907d9f49150bULL);
		string(bytes, "idle.anm");
		string(bytes, "");
		hash(bytes, 0x5204a0ae17d2876dULL);
		string(bytes, "");
		string(bytes, "walk.chore");
		hash(bytes, 0x482c83bb3274072aULL);
		string(bytes, "");
		string(bytes, "");
		group(bytes, 0xabd836b706872262ULL, 1);
		hash(bytes, 0x44c71260290ab4baULL);
		string(bytes, "sample.dlg");
		group(bytes, 0xdf2c74713a04dda7ULL, 2);
		hash(bytes, 0x8edd8da816ea4617ULL);
		string(bytes, "ambient.wav");
		hash(bytes, 0xb02da256ab1f48daULL);
		string(bytes, "music.mid");
		group(bytes, 0x471a8a4511f0cca6ULL, 1);
		hash(bytes, 0xcd44104758afdc7fULL);
		string(bytes, "ground.wbox");
		group(bytes, 0x73e09e0f84717f0aULL, 1);
		hash(bytes, 0x7adb4e5a5b3636aaULL);
		string(bytes, "shape.d3dmesh");
		group(bytes, 0x0fdc0365eabbd69eULL, 1);
		hash(bytes, 0xeb9185900628a086ULL);
		word(bytes, 2);
		group(bytes, 0xe89ebe3cd9fbd25aULL, 1);
		hash(bytes, 0x9a15f8547aaabf08ULL);
		word(bytes, 0);
		group(bytes, 0x9004c5587575d6c0ULL, 1);
		hash(bytes, 2);
		bytes.push_back('0');
		return bytes;
	}

public:
	void test_agent_extends_raw_reader_and_checks_each_layer() {
		SceneAgent agent;
		agent.inheritedInline.push_back(choreFixture("idle.chore", 0, 1, 0x1a23907d9f49150bULL));
		agent.inlineBytes = agentFields();
		reject(agent.inlineBytes, "scene_inline_count");
		Transform result;
		Diagnostic error;
		TS_ASSERT(Reader::parse(agent, result, error));
		TS_ASSERT(result.idleChore.empty());
		TS_ASSERT_EQUALS(result.position.x, -2.5f);
		agent.inheritedInline[0].push_back(0);
		TS_ASSERT(!Reader::parse(agent, result, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_trailing");
		agent.inheritedInline[0] = fixture();
		WRITE_LE_UINT64(agent.inlineBytes.data() + 16, 1);
		TS_ASSERT(!Reader::parse(agent, result, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_transform");
		agent.inheritedInline[0].resize(65536);
		TS_ASSERT(!Reader::parse(agent, result, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_trailing");
	}

	void test_agent_overrides_preserve_original_types_and_replace_by_key() {
		SceneAgent agent;
		agent.inheritedInline.push_back(parentFixture());
		agent.inlineBytes = agentFields();
		PropertySet properties;
		Diagnostic error;
		if (!Reader::overrides(agent, properties, error)) {
			TS_FAIL(error.code.c_str());
			return;
		}
		auto &values = properties.entries;
		TS_ASSERT_EQUALS(values.size(), 18u);
		TS_ASSERT_EQUALS(values[2].type, PropertyValue::kBool);
		TS_ASSERT_EQUALS(values[2].integer, 0);
		TS_ASSERT_EQUALS(values[4].integer, 1);
		TS_ASSERT_EQUALS(values[42].type, PropertyValue::kColor);
		TS_ASSERT_EQUALS(values[42].components[3], 1.0f);
		TS_ASSERT_EQUALS(values[0x990221055fe50803ULL].type, PropertyValue::kSymbol);
		TS_ASSERT_EQUALS(values[0x990221055fe50803ULL].symbol, 0x17b0361b1f024da5ULL);
		TS_ASSERT_EQUALS(values[0x53f29be330d2d613ULL].type, PropertyValue::kQuaternion);
		TS_ASSERT_EQUALS(values[0x53f29be330d2d613ULL].components[1], 1.0f);
		TS_ASSERT_EQUALS(values[0x1a23907d9f49150bULL].type, PropertyValue::kAnimOrChore);
		TS_ASSERT_EQUALS(values[0x1a23907d9f49150bULL].string, "idle.anm");
		TS_ASSERT_EQUALS(values[0x5204a0ae17d2876dULL].secondary, "walk.chore");
		TS_ASSERT_EQUALS(values[0x482c83bb3274072aULL].type, PropertyValue::kAnimOrChore);
		TS_ASSERT_EQUALS(values[0x44c71260290ab4baULL].type, PropertyValue::kDialogResourceHandle);
		TS_ASSERT_EQUALS(values[0x44c71260290ab4baULL].string, "sample.dlg");
		TS_ASSERT_EQUALS(values[0x8edd8da816ea4617ULL].type, PropertyValue::kSoundHandle);
		TS_ASSERT_EQUALS(values[0xb02da256ab1f48daULL].string, "music.mid");
		TS_ASSERT_EQUALS(values[0xcd44104758afdc7fULL].type, PropertyValue::kWalkBoxesHandle);
		TS_ASSERT_EQUALS(values[0x7adb4e5a5b3636aaULL].type, PropertyValue::kD3DMeshHandle);
		TS_ASSERT_EQUALS(values[0xeb9185900628a086ULL].type, PropertyValue::kNavMode);
		TS_ASSERT_EQUALS(values[0xeb9185900628a086ULL].integer, 2);
		TS_ASSERT_EQUALS(values[0x9a15f8547aaabf08ULL].type, PropertyValue::kOpaqueRenderableB);

		agent.inlineBytes.back() = 'x';
		TS_ASSERT(!Reader::overrides(agent, properties, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_value");
		TS_ASSERT_EQUALS(values.size(), 18u);
		TS_ASSERT_EQUALS(values[2].integer, 0);
	}

	void test_agent_overrides_empty_created_and_malformed_are_distinct() {
		SceneAgent agent;
		PropertySet properties;
		Diagnostic error;
		properties.parents.push_back("old.prop");
		TS_ASSERT(Reader::overrides(agent, properties, error));
		TS_ASSERT(properties.parents.empty());
		properties.sources.push_back("source.prop");
		word(agent.inlineBytes, 0);
		TS_ASSERT(Reader::overrides(agent, properties, error));
		TS_ASSERT(properties.sources.empty());
		agent.inlineBytes.push_back(0);
		TS_ASSERT(!Reader::overrides(agent, properties, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_count");
		agent.created = true;
		properties.entries[1].integer = 3;
		TS_ASSERT(Reader::overrides(agent, properties, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT(properties.entries.empty());
	}

	void test_invalid_agent_handles_fail_transactionally() {
		Diagnostic error;
		PropertySet properties;
		properties.sources.push_back("before.prop");
		SceneAgent agent;
		for (const char *bad : {"../bad.dlg", "file.wav", ".dlg", "bad:field.dlg"}) {
			Bytes payload;
			string(payload, bad);
			agent.inlineBytes = extra(0xabd836b706872262ULL, payload, 0x44c71260290ab4baULL);
			TS_ASSERT(!Reader::overrides(agent, properties, error));
			TS_ASSERT_EQUALS(error.code, "scene_inline_value");
			TS_ASSERT_EQUALS(properties.sources.size(), 1u);
		}
		Bytes pair;
		string(pair, "name.anm");
		string(pair, "name.chore");
		agent.inlineBytes = extra(kChoreReference, pair, 0x1a23907d9f49150bULL);
		TS_ASSERT(!Reader::overrides(agent, properties, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_value");
	}

	void test_agent_allows_empty_texture_replacement_but_rejects_invalid_source() {
		Bytes payload;
		word(payload, 1);
		string(payload, "mask.d3dtx");
		string(payload, "");
		SceneAgent agent;
		agent.inlineBytes = extra(0x4f1b64d81fc60325ULL, payload, 0xb8a89c5795211d06ULL);
		reject(agent.inlineBytes, "scene_inline_value");
		PropertySet overrides;
		Diagnostic error;
		TS_ASSERT(Reader::overrides(agent, overrides, error));
		const auto &textures = overrides.entries[0xb8a89c5795211d06ULL].textureOverrides;
		TS_ASSERT_EQUALS(textures.size(), 1u);
		if (!textures.empty()) {
			TS_ASSERT_EQUALS(textures[0].source, "mask.d3dtx");
			TS_ASSERT(textures[0].replacement.empty());
		}
		payload[8] = '/';
		agent.inlineBytes = extra(0x4f1b64d81fc60325ULL, payload, 0xb8a89c5795211d06ULL);
		TS_ASSERT(!Reader::overrides(agent, overrides, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_value");
	}

	void test_joint_symbol_requires_a_verified_parent() {
		Transform result;
		Diagnostic error;
		SceneAgent agent;
		agent.inlineBytes = parentFixture("ui_dialog_parent", 7);
		TS_ASSERT(!Reader::parse(agent, result, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
		agent.attachmentJoint = 7;
		TS_ASSERT(!Reader::parse(agent, result, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
		agent.inlineBytes = parentFixture("", 7);
		TS_ASSERT(!Reader::parse(agent, result, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_parent");
	}

	void test_agent_resource_handles_and_sound_list() {
		SceneAgent agent;
		agent.inheritedInline.push_back(fixture());
		auto &bytes = agent.inlineBytes;
		word(bytes, 4);
		group(bytes, 0x6643af6dcccc81a9ULL, 1);
		hash(bytes, 0x3f97dd806b55bdc5ULL);
		string(bytes, "enter.chore");
		group(bytes, 0x387e6b9ca558ac8dULL, 2);
		hash(bytes, 0xd9036a73a22f8563ULL);
		string(bytes, "gravel.prop");
		hash(bytes, 0x8334b10b895f9c71ULL);
		string(bytes, "");
		group(bytes, 0x823db9f90b846250ULL, 1);
		hash(bytes, 0xdc650330e90184d5ULL);
		string(bytes, "figure.skl");
		group(bytes, 0xf70a9218630d4ff4ULL, 1);
		hash(bytes, 0xc4a82f085b98f554ULL);
		const uint countOffset = bytes.size();
		word(bytes, 2);
		string(bytes, "left.wav");
		string(bytes, "right.wav");
		reject(bytes, "scene_inline_type");
		Diagnostic error;
		PropertySet overrides;
		TS_ASSERT(Reader::overrides(agent, overrides, error));
		auto &values = overrides.entries;
		TS_ASSERT_EQUALS(values[0x3f97dd806b55bdc5ULL].type, PropertyValue::kChoreHandle);
		TS_ASSERT_EQUALS(values[0x3f97dd806b55bdc5ULL].string, "enter.chore");
		TS_ASSERT_EQUALS(values[0xd9036a73a22f8563ULL].type, PropertyValue::kPropertySetHandle);
		TS_ASSERT_EQUALS(values[0xd9036a73a22f8563ULL].string, "gravel.prop");
		TS_ASSERT_EQUALS(values[0x8334b10b895f9c71ULL].type, PropertyValue::kPropertySetHandle);
		TS_ASSERT(values[0x8334b10b895f9c71ULL].string.empty());
		TS_ASSERT_EQUALS(values[0xdc650330e90184d5ULL].type, PropertyValue::kSkeletonHandle);
		TS_ASSERT_EQUALS(values[0xdc650330e90184d5ULL].string, "figure.skl");
		const auto &list = values[0xc4a82f085b98f554ULL];
		TS_ASSERT_EQUALS(list.type, PropertyValue::kSoundArray);
		TS_ASSERT_EQUALS(list.strings.size(), 2u);
		if (list.strings.size() == 2) {
			TS_ASSERT_EQUALS(list.strings[0], "left.wav");
			TS_ASSERT_EQUALS(list.strings[1], "right.wav");
		}
		bytes.back() = 'x';
		TS_ASSERT(!Reader::overrides(agent, overrides, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_value");
		bytes.back() = 'v';
		WRITE_LE_UINT32(bytes.data() + countOffset, 257);
		TS_ASSERT(!Reader::overrides(agent, overrides, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_value");
	}

	void test_agent_checks_aggregate_budgets_before_exposing_overrides() {
		SceneAgent agent;
		PropertySet properties;
		Diagnostic error;
		agent.inheritedInline.push_back(fixture());
		agent.inlineBytes.resize(65536);
		TS_ASSERT(!Reader::overrides(agent, properties, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_size");
		agent.inlineBytes = fixture(249);
		TS_ASSERT(!Reader::overrides(agent, properties, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_count");
		agent.inlineBytes = fixture();
		agent.inheritedInline.resize(16);
		TS_ASSERT(!Reader::overrides(agent, properties, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_count");
		TS_ASSERT(properties.entries.empty());
	}

	void test_agent_replaces_collections_and_keeps_typed_range() {
		Bytes base = withFloatPair(floatPair());
		WRITE_LE_UINT32(base.data(), 10);
		group(base, 0x2fd428e74998c3f7ULL, 1);
		hash(base, 0x430f07ce012c7fdaULL);
		word(base, 1);
		string(base, "lamp");
		group(base, 0x4f1b64d81fc60325ULL, 1);
		hash(base, 0x75b067212f5922a9ULL);
		word(base, 1);
		string(base, "old.d3dtx");
		string(base, "old");
		SceneAgent agent;
		agent.inheritedInline.push_back(base);
		auto &layer = agent.inlineBytes;
		word(layer, 2);
		group(layer, 0x2fd428e74998c3f7ULL, 1);
		hash(layer, 0x430f07ce012c7fdaULL);
		word(layer, 0);
		group(layer, 0x4f1b64d81fc60325ULL, 1);
		hash(layer, 0x75b067212f5922a9ULL);
		word(layer, 1);
		string(layer, "new.d3dtx");
		string(layer, "new");
		Diagnostic error;
		Transform transform;
		PropertySet properties;
		TS_ASSERT(Reader::parse(agent, transform, error));
		TS_ASSERT(transform.lightGroups.empty());
		TS_ASSERT_EQUALS(transform.materialGroups.size(), 1u);
		if (!transform.materialGroups.empty())
			TS_ASSERT_EQUALS(transform.materialGroups[0].texture, "new.d3dtx");
		TS_ASSERT(Reader::overrides(agent, properties, error));
		const auto &range = properties.entries[(uint64)kFloatPairKey];
		TS_ASSERT_EQUALS(range.type, PropertyValue::kRange);
		TS_ASSERT_EQUALS(range.components[1], 2.0f);
		const auto &material = properties.entries[0x75b067212f5922a9ULL];
		TS_ASSERT_EQUALS(material.type, PropertyValue::kStringMap);
		TS_ASSERT_EQUALS(material.keys.size(), 1u);
		TS_ASSERT_EQUALS(material.strings.size(), 1u);
		if (material.keys.size() == 1 && material.strings.size() == 1) {
			TS_ASSERT_EQUALS(material.keys[0], "new.d3dtx");
			TS_ASSERT_EQUALS(material.strings[0], "new");
		}
		TS_ASSERT_EQUALS(properties.entries[0x430f07ce012c7fdaULL].type, PropertyValue::kStringSet);
		TS_ASSERT(properties.entries[0x430f07ce012c7fdaULL].strings.empty());
	}

	void test_render_layer_light_alpha_and_scale_overrides() {
		Bytes bytes = fixture();
		WRITE_LE_UINT32(bytes.data(), 10);
		group(bytes, 0x99d7c52ea7f0f97dULL, 1);
		hash(bytes, 0xbbf9e1833857e778ULL);
		word(bytes, 0xfffffff9);
		group(bytes, 0xc16762f7763d62abULL, 1);
		hash(bytes, 0x2718db2f25907aeeULL);
		for (uint i = 0; i < 4; ++i)
			word(bytes, 0x3f000000);
		group(bytes, 0xbae4cbd77f139a91ULL, 2);
		hash(bytes, 0xf8407c48dbd6b349ULL);
		word(bytes, 0x3e800000);
		hash(bytes, 0x5da54d14fd6ff2e8ULL);
		word(bytes, 0x3f800000);
		group(bytes, 0x4f1b64d81fc60325ULL, 1);
		hash(bytes, 0x75b067212f5922a9ULL);
		word(bytes, 1);
		string(bytes, "sample.d3dtx");
		string(bytes, "sample group");
		group(bytes, 0x2fd428e74998c3f7ULL, 1);
		hash(bytes, 0x430f07ce012c7fdaULL);
		word(bytes, 1);
		string(bytes, "sample group");
		Transform value;
		Diagnostic error;
		TS_ASSERT(Telltale::SceneInlineReader::parse(bytes, value, error));
		TS_ASSERT_EQUALS(value.layer, -7);
		TS_ASSERT_EQUALS(value.lightColor.r, 0.5f);
		TS_ASSERT_EQUALS(value.alpha, 0.25f);
		TS_ASSERT(value.hasGlobalScale);
		TS_ASSERT_EQUALS(value.lightGroups.size(), 1u);
		TS_ASSERT_EQUALS(value.materialGroups.size(), 1u);
		if (!value.materialGroups.empty() && !value.lightGroups.empty()) {
			TS_ASSERT_EQUALS(value.materialGroups.front().texture, "sample.d3dtx");
			TS_ASSERT_EQUALS(value.materialGroups.front().group, value.lightGroups.front());
		}
		bytes.back() = 0;
		reject(bytes, "scene_inline_value");
	}
	void test_validates_inline_text_group_and_reads_surrounding_transforms() {
		const Bytes groups[] = {textGroup(), textGroup(1, kSecondTextKey, 4),
		                        textGroup(2, kSecondTextKey, 1, kFirstTextKey, 8)};
		for (const Bytes &text : groups) {
			Transform result;
			Diagnostic error;
			TS_ASSERT(Telltale::SceneInlineReader::parse(withTextGroup(text), result, error));
			TS_ASSERT(error.code.empty());
			TS_ASSERT_EQUALS(result.parentName, "ui_dialog_parent");
			TS_ASSERT_EQUALS(result.symbol, 0x17b0361b1f024da5ULL);
			TS_ASSERT_EQUALS(result.position.x, -2.5f);
			TS_ASSERT_EQUALS(result.position.y, 0.5f);
			TS_ASSERT_EQUALS(result.position.z, 7.0f);
			TS_ASSERT_EQUALS(result.quaternion.x, 0.0f);
			TS_ASSERT_EQUALS(result.quaternion.y, 1.0f);
			TS_ASSERT_EQUALS(result.quaternion.z, 0.0f);
			TS_ASSERT_EQUALS(result.quaternion.w, 0.0f);
		}
	}

	void test_rejects_invalid_inline_text_group_entries() {
		reject(withTextGroup(textGroup(0)), "scene_inline_count");
		Bytes oversized = textGroup(2);
		WRITE_LE_UINT32(oversized.data() + 8, 3);
		hash(oversized, 43);
		word(oversized, 1);
		reject(withTextGroup(oversized), "scene_inline_count");
		reject(withTextGroup(textGroup(1, 43)), "scene_inline_value");
		reject(withTextGroup(textGroup(1, kFirstTextKey, 0)), "scene_inline_value");
		reject(withTextGroup(textGroup(2, kFirstTextKey, 2, 43)), "scene_inline_value");
		reject(withTextGroup(textGroup(2, kFirstTextKey, 2, kSecondTextKey, 3)), "scene_inline_value");
	}

	void test_rejects_duplicate_inline_text_group_and_keys() {
		reject(withTextGroup(textGroup(2, kFirstTextKey, 2, kFirstTextKey)), "scene_inline_duplicate_key");
		Bytes bytes = withTextGroup(textGroup(), true);
		WRITE_LE_UINT32(bytes.data(), 8);
		bytes.insert_at(bytes.size(), textGroup(1, kSecondTextKey));
		reject(bytes, "scene_inline_duplicate_group");
	}

	void test_rejects_short_and_trailing_inline_text_group_data() {
		for (uint32 count = 1; count <= 2; ++count) {
			const Bytes groupBytes = textGroup(count);
			for (uint32 missing = 1; missing <= 4; ++missing) {
				Bytes truncated = groupBytes;
				truncated.resize(truncated.size() - missing);
				reject(withTextGroup(truncated, true), "scene_inline_count");
			}
		}
		Bytes trailing = withTextGroup(textGroup(2), true);
		trailing.push_back(0);
		reject(trailing, "scene_inline_trailing");
	}

	void test_legal_text_properties() {
		Bytes bytes = fixture();
		WRITE_LE_UINT32(bytes.data(), 6);
		WRITE_LE_UINT64(bytes.data() + 16, 0x650149090b257367ULL);
		group(bytes, 0xbae4cbd77f139a91ULL, 1);
		hash(bytes, 0x074371d413e23c00ULL);
		word(bytes, 0x3f400000);
		Transform result;
		Diagnostic error;
		TS_ASSERT(Telltale::SceneInlineReader::parse(bytes, result, error));
		TS_ASSERT_EQUALS(result.textKey, "aaa");
		TS_ASSERT_EQUALS(result.textScale, 0.75f);
		bytes[28] = 0;
		reject(bytes, "scene_inline_value");
	}

	void test_validates_font_reference_and_reads_surrounding_transforms() {
		Transform result;
		Diagnostic error;
		TS_ASSERT(Telltale::SceneInlineReader::parse(withFontReference(fontReference()), result, error));
		TS_ASSERT_EQUALS(result.textFont, "fixture.font");
		TS_ASSERT(Telltale::SceneInlineReader::parse(withFontReference(fontReference("Test.FoNt")), result, error));
		TS_ASSERT_EQUALS(result.textFont, "Test.FoNt");
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(result.parentName, "ui_dialog_parent");
		TS_ASSERT_EQUALS(result.symbol, 0x17b0361b1f024da5ULL);
		TS_ASSERT_EQUALS(result.position.x, -2.5f);
		TS_ASSERT_EQUALS(result.position.y, 0.5f);
		TS_ASSERT_EQUALS(result.position.z, 7.0f);
		TS_ASSERT_EQUALS(result.quaternion.y, 1.0f);
	}

	void test_rejects_unobserved_font_reference_count_and_key() {
		reject(withFontReference(fontReference("fixture.font", 0)), "scene_inline_count");
		reject(withFontReference(fontReference("fixture.font", 2)), "scene_inline_count");
		reject(withFontReference(fontReference("fixture.font", 1, 123)), "scene_inline_value");
	}

	void test_rejects_malformed_font_reference_names_transactionally() {
		reject(withFontReference(fontReference("")), "scene_inline_value");
		reject(withFontReference(fontReference(".font")), "scene_inline_value");
		reject(withFontReference(fontReference("\x80.font")), "scene_inline_value");
		reject(withFontReference(fontReference("dir/fixture.font")), "scene_inline_value");
		reject(withFontReference(fontReference("dir\\fixture.font")), "scene_inline_value");
		reject(withFontReference(fontReference("fixture.chore")), "scene_inline_value");
		reject(withFontReference(fontReference(Common::String("a\0b.font", 8))), "scene_inline_value");
		Common::String oversized;
		for (uint i = 0; i < 4092; ++i)
			oversized += 'a';
		reject(withFontReference(fontReference(oversized + ".font")), "scene_inline_value");
	}

	void test_rejects_truncated_font_reference_length_and_payload() {
		const Bytes complete = fontReference();
		for (uint length = 20; length < complete.size(); ++length) {
			Bytes reference = complete;
			reference.resize(length);
			reject(withFontReference(reference, true), length < 30 ? "scene_inline_count" : "scene_inline_value");
		}
	}

	void test_rejects_font_reference_duplicates_and_trailing_bytes() {
		Bytes bytes = withFontReference(fontReference());
		WRITE_LE_UINT32(bytes.data(), 10);
		group(bytes, kFontReference, 0);
		reject(bytes, "scene_inline_duplicate_group");

		bytes = withFontReference(fontReference());
		// Reuse the Font key in the preceding string group.
		WRITE_LE_UINT64(bytes.data() + 16, kFontReferenceKey);
		reject(bytes, "scene_inline_transform");

		bytes = withFontReference(fontReference());
		bytes.push_back(0);
		reject(bytes, "scene_inline_trailing");
	}

	void test_render_scale_defaults_and_rejects_invalid_data() {
		Telltale::SceneInlineTransform result;
		Telltale::Diagnostic error;
		Bytes scale;
		group(scale, 0xbae4cbd77f139a91ULL, 1);
		hash(scale, 0x5da54d14fd6ff2e8ULL);
		word(scale, 0x3f400000);
		TS_ASSERT(Telltale::SceneInlineReader::parse(withFloatPair(scale), result, error));
		TS_ASSERT_EQUALS(result.renderGlobalScale, 0.75f);
		WRITE_LE_UINT32(scale.data() + scale.size() - 4, 0x7fc00000);
		TS_ASSERT(!Telltale::SceneInlineReader::parse(withFloatPair(scale), result, error));
		TS_ASSERT_EQUALS(result.renderGlobalScale, 0.75f);
		TS_ASSERT(Telltale::SceneInlineReader::parse(choreFixture(), result, error));
		TS_ASSERT_EQUALS(result.renderGlobalScale, 1.0f);
	}

	void test_validates_float_pair_and_reads_surrounding_transforms() {
		Transform result;
		Diagnostic error;
		TS_ASSERT(Telltale::SceneInlineReader::parse(withFloatPair(floatPair()), result, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(result.parentName, "ui_dialog_parent");
		TS_ASSERT_EQUALS(result.symbol, 0x17b0361b1f024da5ULL);
		TS_ASSERT_EQUALS(result.position.x, -2.5f);
		TS_ASSERT_EQUALS(result.position.y, 0.5f);
		TS_ASSERT_EQUALS(result.position.z, 7.0f);
		TS_ASSERT_EQUALS(result.quaternion.y, 1.0f);
	}

	void test_rejects_unobserved_float_pair_count_and_key() {
		reject(withFloatPair(floatPair(0)), "scene_inline_count");
		reject(withFloatPair(floatPair(2)), "scene_inline_count");
		reject(withFloatPair(floatPair(1, 123)), "scene_inline_value");
	}

	void test_rejects_nonfinite_float_pair_components() {
		reject(withFloatPair(floatPair(1, kFloatPairKey, 0x7fc00000)), "scene_inline_value");
		reject(withFloatPair(floatPair(1, kFloatPairKey, 0x3f800000, 0xff800000)), "scene_inline_value");
	}

	void test_rejects_short_float_pair_payload() {
		const Bytes complete = floatPair();
		for (uint length = 20; length < complete.size(); ++length) {
			Bytes pair = complete;
			pair.resize(length);
			Bytes bytes = choreFixture();
			WRITE_LE_UINT32(bytes.data(), 8);
			bytes.insert_at(bytes.size(), pair);
			reject(bytes, "scene_inline_count");
		}
	}

	void test_rejects_float_pair_duplicates_and_trailing_bytes() {
		Bytes bytes = withFloatPair(floatPair());
		WRITE_LE_UINT32(bytes.data(), 9);
		group(bytes, kFloatPair, 0);
		reject(bytes, "scene_inline_duplicate_group");
		bytes = withFloatPair(floatPair(1, 2));
		reject(bytes, "scene_inline_duplicate_key");
		bytes = withFloatPair(floatPair());
		bytes.push_back(0);
		reject(bytes, "scene_inline_trailing");
	}

	void test_validates_chore_reference_and_reads_surrounding_transforms() {
		Transform result;
		Diagnostic error;
		TS_ASSERT(Telltale::SceneInlineReader::parse(choreFixture(), result, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(result.parentName, "ui_dialog_parent");
		TS_ASSERT_EQUALS(result.symbol, 0x17b0361b1f024da5ULL);
		TS_ASSERT_EQUALS(result.position.x, -2.5f);
		TS_ASSERT_EQUALS(result.position.y, 0.5f);
		TS_ASSERT_EQUALS(result.position.z, 7.0f);
		TS_ASSERT_EQUALS(result.quaternion.y, 1.0f);
	}

	void test_rejects_invalid_chore_references_transactionally() {
		reject(choreFixture("candlelight.chore", 1), "scene_inline_value");
		reject(choreFixture(""), "scene_inline_value");
		reject(choreFixture("dir/candlelight.chore"), "scene_inline_value");
		reject(choreFixture("candlelight.scene"), "scene_inline_value");
		reject(choreFixture(".chore"), "scene_inline_value");
		reject(choreFixture(Common::String("a\0b.chore", 9)), "scene_inline_value");
		Common::String oversized;
		for (uint i = 0; i < 4091; ++i)
			oversized += 'a';
		reject(choreFixture(oversized + ".chore"), "scene_inline_value");
	}

	void test_rejects_chore_reference_count_duplicates_and_trailing_bytes() {
		reject(choreFixture("candlelight.chore", 0, 0), "scene_inline_count");
		reject(choreFixture("candlelight.chore", 0, 2), "scene_inline_count");
		reject(choreFixture("candlelight.chore", 0, 1, 2), "scene_inline_duplicate_key");
		Bytes bytes = choreFixture();
		WRITE_LE_UINT32(bytes.data(), 8);
		group(bytes, kChoreReference, 0);
		reject(bytes, "scene_inline_duplicate_group");
		bytes = choreFixture();
		bytes.push_back(0);
		reject(bytes, "scene_inline_trailing");
	}

	void test_rejects_truncated_chore_reference_block() {
		Bytes payload;
		word(payload, 0);
		string(payload, "candlelight.chore");
		const Bytes complete = extra(kChoreReference, payload);
		for (uint length = parentFixture().size(); length < complete.size(); ++length) {
			Bytes truncated = complete;
			truncated.resize(length);
			reject(truncated);
		}
	}

	void test_consumes_observed_scalar_and_container_groups() {
		const uint64 types[] = {0xbae4cbd77f139a91ULL, 0x99d7c52ea7f0f97dULL,
			0xe00cb3bd8bd8ace7ULL, 0x4f1b64d81fc60325ULL, 0x2fd428e74998c3f7ULL};
		for (uint i = 0; i < ARRAYSIZE(types); ++i) {
			Bytes payload;
			if (i < 3) {
				word(payload, i == 0 ? 0x3f000000 : 2);
			} else if (i == 3) {
				word(payload, 1);
				string(payload, "key");
				string(payload, "value");
			} else {
				word(payload, 1);
				string(payload, "member");
			}
			Transform result;
			Diagnostic error;
			TS_ASSERT(Telltale::SceneInlineReader::parse(extra(types[i], payload), result, error));
			TS_ASSERT_EQUALS(result.parentName, "ui_dialog_parent");
		}
	}

	void test_rejects_malformed_extra_groups_transactionally() {
		Bytes payload;
		word(payload, 0x7f800000);
		reject(extra(0xbae4cbd77f139a91ULL, payload), "scene_inline_value");
		payload.clear();
		word(payload, 257);
		reject(extra(0x4f1b64d81fc60325ULL, payload), "scene_inline_value");
		reject(extra(0x2fd428e74998c3f7ULL, payload), "scene_inline_value");
		payload.clear();
		word(payload, 1);
		word(payload, 4097);
		reject(extra(0x2fd428e74998c3f7ULL, payload), "scene_inline_value");
		payload.clear();
		word(payload, 1);
		string(payload, "key");
		word(payload, 3); // Missing map value bytes.
		reject(extra(0x4f1b64d81fc60325ULL, payload), "scene_inline_value");
		payload.clear();
		word(payload, 2);
		Bytes bytes = extra(0xe00cb3bd8bd8ace7ULL, payload);
		reject(extra(0xe00cb3bd8bd8ace7ULL, payload, 42), "scene_inline_duplicate_key");
		WRITE_LE_UINT32(bytes.data(), 8);
		group(bytes, 0xe00cb3bd8bd8ace7ULL, 0); // Duplicate group with no duplicate key.
		reject(bytes, "scene_inline_duplicate_group");
	}
	void test_reads_parent_and_color() {
		Transform result;
		Diagnostic error;
		TS_ASSERT(Telltale::SceneInlineReader::parse(parentFixture(), result, error));
		TS_ASSERT_EQUALS(result.parentName, "ui_dialog_parent");
		TS_ASSERT_EQUALS(result.symbol, 0x17b0361b1f024da5ULL);
		TS_ASSERT_EQUALS(result.position.x, -2.5f);
		TS_ASSERT(Telltale::SceneInlineReader::parse(parentFixture("UI_dialog_choice1", 0xe578c7d8a64a5b99ULL), result, error));
		TS_ASSERT_EQUALS(result.parentName, "UI_dialog_choice1");
		TS_ASSERT(Telltale::SceneInlineReader::parse(parentFixture("", 0), result, error));
		TS_ASSERT(result.parentName.empty());
	}

	void test_rejects_malformed_parent_and_color() {
		reject(parentFixture("ui/dialog_parent"), "scene_inline_value");
		reject(parentFixture(Common::String("a\0b", 3)), "scene_inline_value");
		reject(parentFixture("ui_dialog_parent", 7), "scene_inline_parent");
		reject(parentFixture("", 7), "scene_inline_parent");
		Bytes bytes = parentFixture();
		WRITE_LE_UINT64(bytes.data() + bytes.size() - 24, 2);
		reject(bytes, "scene_inline_duplicate_key");
		bytes = parentFixture();
		WRITE_LE_UINT32(bytes.data() + bytes.size() - 28, 257);
		reject(bytes, "scene_inline_count");
		for (uint i = 0; i < 4; ++i) {
			bytes = parentFixture();
			WRITE_LE_UINT32(bytes.data() + bytes.size() - 16 + i * 4, 0x7f800000);
			reject(bytes, "scene_inline_value");
		}
		bytes = parentFixture();
		bytes.pop_back();
		reject(bytes, "scene_inline_count");
	}
	void test_decodes_six_authored_shapes_for_five_observed_types() {
		const uint32 boolCounts[] = {3, 3, 3, 4, 4, 3};
		const uint32 nameLengths[] = {0, 0, 21, 0, 0, 16};
		const uint64 symbols[] = {0, 0, 0x12345678abcdefffULL, 0, 0, 0xfedc000000000001ULL};
		for (uint i = 0; i < ARRAYSIZE(boolCounts); ++i) {
			Transform result;
			Diagnostic error;
			error.code = "previous_error";
			TS_ASSERT(Telltale::SceneInlineReader::parse(fixture(boolCounts[i], nameLengths[i], symbols[i]), result, error));
			TS_ASSERT(error.code.empty());
			TS_ASSERT_EQUALS(result.position.x, -2.5f);
			TS_ASSERT_EQUALS(result.position.y, 0.5f);
			TS_ASSERT_EQUALS(result.position.z, 7.0f);
			TS_ASSERT_EQUALS(result.quaternion.x, 0.0f);
			TS_ASSERT_EQUALS(result.quaternion.y, 1.0f);
			TS_ASSERT_EQUALS(result.quaternion.z, 0.0f);
			TS_ASSERT_EQUALS(result.quaternion.w, 0.0f);
			TS_ASSERT_EQUALS(result.symbol, symbols[i]);
		}
	}

	void test_rejects_every_truncated_prefix() {
		const Bytes complete = fixture();
		for (uint length = 0; length < complete.size(); ++length) {
			Bytes bytes = complete;
			bytes.resize(length);
			reject(bytes);
		}
	}

	void test_rejects_malformed_counts_and_string_length() {
		Bytes bytes = fixture();
		WRITE_LE_UINT32(bytes.data(), 6); // Missing group.
		reject(bytes);
		bytes = fixture();
		WRITE_LE_UINT32(bytes.data() + 12, 2); // Missing String entry.
		reject(bytes);
		bytes = fixture();
		WRITE_LE_UINT32(bytes.data() + 24, 300); // Truncated String value.
		reject(bytes);
	}

	void test_requires_position_key_and_vector_type() {
		Bytes bytes = fixture();
		WRITE_LE_UINT64(bytes.data() + bytes.size() - 56, 0xabcdef);
		reject(bytes, "scene_inline_transform");
		bytes = fixture();
		WRITE_LE_UINT64(bytes.data() + 16, 0xa1fb3b4404d8c439ULL);
		reject(bytes, "scene_inline_transform");
	}

	void test_accepts_only_explicitly_hidden_transformless_agents() {
		Bytes hidden;
		word(hidden, 1);
		group(hidden, 0x9004c5587575d6c0ULL, 1);
		hash(hidden, 0x2aa2de83fb51649cULL);
		hidden.push_back('0');
		Transform transform;
		Diagnostic error;
		TS_ASSERT(Reader::parse(hidden, transform, error));
		TS_ASSERT(error.code.empty());
		TS_ASSERT_EQUALS(transform.quaternion.w, 1.0f);
		SceneAgent hiddenAgent;
		hiddenAgent.inlineBytes = hidden;
		PropertySet properties;
		TS_ASSERT(Reader::overrides(hiddenAgent, properties, error));
		const auto initiallyVisible = properties.entries.find(0x2aa2de83fb51649cULL);
		TS_ASSERT(initiallyVisible != properties.entries.end());
		if (initiallyVisible != properties.entries.end()) {
			TS_ASSERT_EQUALS(initiallyVisible->_value.type, PropertyValue::kBool);
			TS_ASSERT_EQUALS(initiallyVisible->_value.integer, 0);
		}

		Bytes visible = hidden;
		visible.back() = '1';
		reject(visible, "scene_inline_transform");

		Bytes partial = hidden;
		partial.clear();
		word(partial, 2);
		group(partial, 0x9004c5587575d6c0ULL, 1);
		hash(partial, 0x2aa2de83fb51649cULL);
		partial.push_back('0');
		group(partial, 0x394c43af4ff52c94ULL, 1);
		hash(partial, 0xa1fb3b4404d8c439ULL);
		word(partial, 0);
		word(partial, 0);
		word(partial, 0);
		reject(partial, "scene_inline_transform");

		Bytes unqualified;
		word(unqualified, 1);
		group(unqualified, 0x9004c5587575d6c0ULL, 1);
		hash(unqualified, 0xabcdef0123456789ULL);
		unqualified.push_back('0');
		reject(unqualified, "scene_inline_transform");

		SceneAgent attached;
		attached.inlineBytes = hidden;
		attached.attachmentJoint = 1;
		TS_ASSERT(!Reader::parse(attached, transform, error));
		TS_ASSERT_EQUALS(error.code, "scene_inline_transform");
	}

	void test_rejects_duplicate_keys_across_types() {
		Bytes bytes = fixture();
		WRITE_LE_UINT64(bytes.data() + 43, 1); // First bool repeats the String key.
		reject(bytes, "scene_inline_duplicate_key");
	}

	void test_rejects_binary_bool() {
		Bytes bytes = fixture();
		bytes[51] = 1;
		reject(bytes, "scene_inline_value");
	}

	void test_rejects_nonfinite_vector_and_quaternion() {
		Bytes bytes = fixture();
		WRITE_LE_UINT32(bytes.data() + bytes.size() - 48, 0x7f800000);
		reject(bytes, "scene_inline_value");
		bytes = fixture();
		WRITE_LE_UINT32(bytes.data() + bytes.size() - 4, 0x7fc00000);
		reject(bytes, "scene_inline_value");
	}

	void test_rejects_unknown_type_after_transform_and_trailing_bytes() {
		Bytes bytes = fixture();
		bytes.push_back(0);
		reject(bytes, "scene_inline_trailing");
		bytes = fixture();
		WRITE_LE_UINT32(bytes.data(), 6);
		group(bytes, 0x12345678, 1);
		hash(bytes, 0x0102);
		bytes.push_back('0');
		reject(bytes, "scene_inline_type");
	}

	void test_enforces_reader_limits() {
		Bytes bytes = fixture();
		bytes.resize(65537);
		reject(bytes, "scene_inline_size");

		bytes = fixture();
		WRITE_LE_UINT32(bytes.data(), 33);
		bytes.resize(1024);
		reject(bytes, "scene_inline_count");

		bytes = fixture(256);
		reject(bytes, "scene_inline_count");

		reject(fixture(3, 4097), "scene_inline_value");
	}
};
