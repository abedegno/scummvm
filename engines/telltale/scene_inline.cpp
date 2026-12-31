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


#include "common/endian.h"
#include "telltale/scene_inline.h"
#include "telltale/scenes.h"
#include "telltale/fonts.h"
#include "telltale/preferences.h"
#include "telltale/property_sets.h"
#include "telltale/ttarch.h"

namespace Telltale {
namespace {

// Bound the serialized bytes, group headers and aggregate property work.
const uint32 kMaxBytes = 64 * 1024;
const uint32 kMaxGroups = 32;
const uint32 kMaxEntries = 256;
const uint32 kMaxStringBytes = 4096;

enum GroupType : uint64 {
	kChoreHandle = 0x6643af6dcccc81a9ULL,
	kPropertySetHandle = 0x387e6b9ca558ac8dULL,
	kSkeletonHandle = 0x823db9f90b846250ULL,
	kSoundArray = 0xf70a9218630d4ff4ULL,
	kMeshReference = 0x73e09e0f84717f0aULL,
	kDialogReference = 0xabd836b706872262ULL,
	kWalkBoxesReference = 0x471a8a4511f0cca6ULL,
	kSoundReference = 0xdf2c74713a04dda7ULL,
	kNavMode = 0x0fdc0365eabbd69eULL,
	kOpaqueRenderableB = 0xe89ebe3cd9fbd25aULL,
	kString = 0xcd9c6e605f5af4b4ULL,
	kColor = 0xc16762f7763d62abULL,
	kBool = 0x9004c5587575d6c0ULL,
	kFloatPair = 0xf0205400d4c83ebcULL,
	kFloat = 0xbae4cbd77f139a91ULL,
	kInt = 0x99d7c52ea7f0f97dULL,
	kLightType = 0xe00cb3bd8bd8ace7ULL,
	kStringMap = 0x4f1b64d81fc60325ULL,
	kStringSet = 0x2fd428e74998c3f7ULL,
	kSymbol = 0x004f023463d89fb0ULL,
	kChoreReference = 0xa5b4e0529a022754ULL,
	kFontReference = 0x3f9231d57f64f520ULL,
	kTextGroup = 0x4dc6f34a18fb8b3eULL,
	kVector = 0x394c43af4ff52c94ULL,
	kQuaternion = 0x62c9e560c8dcec67ULL
};

const uint64 kTextLayerKey = 0x81d6b04c23c84729ULL;
const uint64 kLayerKey = 0xbbf9e1833857e778ULL;
const uint64 kAxisScaleKey = 0x8535a38d15763109ULL;
const uint64 kFieldOfViewKey = 0x284a26cda9e45d2dULL;
const uint64 kConstantAlphaKey = 0xf8407c48dbd6b349ULL;
const uint64 kLightColorKey = 0x2718db2f25907aeeULL;
const uint64 kTextColorKey = 0xa055586a6075983cULL;
const uint64 kButtonCommandKey = 0xe0807bc4a75fe034ULL;
const uint64 kTextureOverridesKey = 0xb8a89c5795211d06ULL;
const uint64 kMaterialGroupKey = 0x75b067212f5922a9ULL;
const uint64 kLightGroupKey = 0x430f07ce012c7fdaULL;
const uint64 kIdleChoreKey = 0x1a23907d9f49150bULL;
const uint64 kParentNameKey = 0x42bf5bf71e37a541ULL;
const uint64 kRenderGlobalScaleKey = 0x5da54d14fd6ff2e8ULL;
const uint64 kTextScaleKey = 0x074371d413e23c00ULL;
const uint64 kTextDialogKey = 0x650149090b257367ULL;
const uint64 kPositionKey = 0xa1fb3b4404d8c439ULL;
const uint64 kQuaternionKey = 0x53f29be330d2d613ULL;
const uint64 kFloatPairKey = 0xaad764a73fc0210aULL;
const uint64 kFontReferenceKey = 0x090cae1bfd36f6d1ULL;
const uint64 kFirstTextKey = 0x438c7970f5adbcb5ULL;
const uint64 kSecondTextKey = 0x4e9d04b11a2be74dULL;
const uint64 kSymbolKey = 0x990221055fe50803ULL;
const uint64 kInitiallyVisibleKey = 0x2aa2de83fb51649cULL;

bool fail(Diagnostic &error, const char *code, const char *detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

class InlineCursor {
public:
	explicit InlineCursor(const ByteBuffer &bytes) : _bytes(bytes) {}

	uint32 remaining() const { return _bytes.size() - _offset; }

	const byte *take(uint32 size) {
		if (size > remaining())
			return nullptr;
		const byte *value = _bytes.data() + _offset;
		_offset += size;
		return value;
	}

	bool word(uint32 &value) {
		const byte *data = take(4);
		if (!data)
			return false;
		value = READ_LE_UINT32(data);
		return true;
	}

	bool hash(uint64 &value) {
		const byte *data = take(8);
		if (!data)
			return false;
		value = READ_LE_UINT64(data);
		return true;
	}

	bool component(float &value) {
		const byte *data = take(4);
		// An all-ones IEEE-754 exponent denotes infinity or NaN.
		if (!data || (READ_LE_UINT32(data) & 0x7f800000) == 0x7f800000)
			return false;
		value = READ_LE_FLOAT32(data);
		return true;
	}

	bool boundedString(Common::String &output) {
		uint32 length;
		if (!word(length) || length > kMaxStringBytes)
			return false;
		const byte *value = take(length);
		if (!value || memchr(value, 0, length))
			return false;
		output = Common::String((const char *)value, length);
		return true;
	}

private:
	const ByteBuffer &_bytes;
	uint32 _offset = 0;
};

uint32 minimumValueSize(uint64 type, bool extended) {
	switch (type) {
	case kChoreHandle:
	case kPropertySetHandle:
	case kSkeletonHandle:
	case kSoundArray:
	case kMeshReference:
	case kDialogReference:
	case kWalkBoxesReference:
	case kSoundReference:
	case kNavMode:
	case kOpaqueRenderableB: return extended ? 4 : 0;
	case kString: return 4;
	case kBool: return 1;
	case kFloat:
	case kInt:
	case kTextGroup:
	case kLightType:
	case kStringMap:
	case kStringSet: return 4;
	case kFloatPair:
	case kSymbol: return 8;
	case kChoreReference: return extended ? 8 : 15;
	case kFontReference: return 10; // Length word and at least one character before .font.
	case kVector: return 12;
	case kColor:
	case kQuaternion: return 16;
	default: return 0;
	}
}

bool assetName(const Common::String &name, const char *suffix) {
	if (name.size() <= strlen(suffix) || name.size() > 255 || name[0] == '.' ||
	    !name.hasSuffixIgnoreCase(suffix))
		return false;
	for (const char c : name) {
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		      (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return true;
}

bool soundName(const Common::String &name) {
	return assetName(name, ".wav") || assetName(name, ".mid");
}

bool readContainer(InlineCursor &cursor, uint64 type, uint64 key, bool extended, PropertyValue &value) {
	uint32 count;
	if (!cursor.word(count) || count > kMaxEntries ||
	    count > cursor.remaining() / (type == kStringMap ? 8 : 4))
		return false;
	if (type == kStringSet)
		value.type = PropertyValue::kStringSet;
	else if (type == kSoundArray)
		value.type = PropertyValue::kSoundArray;
	else
		value.type = key == kTextureOverridesKey ? PropertyValue::kTextureOverrides : PropertyValue::kStringMap;
	for (uint32 i = 0; i < count; ++i) {
		Common::String first, second;
		if (!cursor.boundedString(first) || (type == kStringMap && !cursor.boundedString(second)))
			return false;
		if (value.type == PropertyValue::kSoundArray) {
			if (!soundName(first))
				return false;
			value.strings.push_back(first);
		} else if (value.type == PropertyValue::kTextureOverrides) {
			if (extended) {
				// Some scene records explicitly remove a texture binding.
				if (!assetName(first, ".d3dtx") || (!second.empty() && !assetName(second, ".d3dtx")))
					return false;
			} else if (!Internal::isAsciiResourceName(first) || !Internal::isAsciiResourceName(second) ||
			           !first.hasSuffixIgnoreCase(".d3dtx") || !second.hasSuffixIgnoreCase(".d3dtx")) {
				return false;
			}
			for (const auto &pair : value.textureOverrides) {
				if (pair.source.equalsIgnoreCase(first))
					return false;
			}
			value.textureOverrides.push_back({first, second});
		} else {
			auto &names = type == kStringMap ? value.keys : value.strings;
			if (Common::find(names.begin(), names.end(), first) != names.end())
				return false;
			names.push_back(first);
			if (type == kStringMap)
				value.strings.push_back(second);
		}
	}
	return true;
}

bool readEntry(InlineCursor &cursor, uint64 type, uint64 key, bool extended, PropertyValue &value) {
	using V = PropertyValue;
	switch (type) {
	case kString:
		value.type = V::kString;
		return cursor.boundedString(value.string) &&
		       (key != kParentNameKey || value.string.empty() || Internal::isFlatResourceName(value.string));
	case kChoreReference:
		value.type = V::kAnimOrChore;
		if (!cursor.boundedString(value.string) || !cursor.boundedString(value.secondary))
			return false;
		if (!extended)
			return value.string.empty() && value.secondary.size() > 6 && value.secondary.hasSuffix(".chore") &&
			       Internal::isFlatResourceName(value.secondary);
		// An empty pair explicitly clears an inherited animation.
		if (!value.string.empty())
			return value.secondary.empty() && assetName(value.string, ".anm");
		return value.secondary.empty() || assetName(value.secondary, ".chore");
	case kFontReference:
		value.type = V::kFontHandle;
		return key == kFontReferenceKey && cursor.boundedString(value.string) && FontReader::validName(value.string);
	case kChoreHandle:
		value.type = V::kChoreHandle;
		return cursor.boundedString(value.string) && assetName(value.string, ".chore");
	case kPropertySetHandle:
		value.type = V::kPropertySetHandle;
		return cursor.boundedString(value.string) && (value.string.empty() || assetName(value.string, ".prop"));
	case kSkeletonHandle:
		value.type = V::kSkeletonHandle;
		return cursor.boundedString(value.string) && assetName(value.string, ".skl");
	case kMeshReference:
		value.type = V::kD3DMeshHandle;
		return cursor.boundedString(value.string) && assetName(value.string, ".d3dmesh");
	case kDialogReference:
		value.type = V::kDialogResourceHandle;
		return cursor.boundedString(value.string) && assetName(value.string, ".dlg");
	case kWalkBoxesReference:
		value.type = V::kWalkBoxesHandle;
		return cursor.boundedString(value.string) && assetName(value.string, ".wbox");
	case kSoundReference:
		value.type = V::kSoundHandle;
		return cursor.boundedString(value.string) && soundName(value.string);
	case kTextGroup:
	case kInt:
	case kLightType:
	case kNavMode:
	case kOpaqueRenderableB: {
		uint32 integer;
		if (!cursor.word(integer))
			return false;
		value.integer = (int32)integer;
		if (type == kTextGroup) {
			value.type = V::kTextAlignment;
			return (key == kFirstTextKey || key == kSecondTextKey) &&
			       (integer == 1 || integer == 2 || integer == 4 || integer == 8);
		}
		value.type = type == kInt ? V::kInt : type == kLightType ? V::kLightType :
		             type == kNavMode ? V::kNavMode : V::kOpaqueRenderableB;
		return true;
	}
	case kColor:
	case kVector:
	case kQuaternion:
	case kFloatPair:
	case kFloat: {
		if (type == kFloatPair && key != kFloatPairKey)
			return false;
		value.type = type == kColor ? V::kColor : type == kVector ? V::kVector3 :
		             type == kQuaternion ? V::kQuaternion : type == kFloatPair ? V::kRange : V::kFloat;
		const uint count = type == kFloat ? 1 : type == kFloatPair ? 2 : type == kVector ? 3 : 4;
		for (uint i = 0; i < count; ++i) {
			if (!cursor.component(value.components[i]))
				return false;
		}
		return true;
	}
	case kStringMap:
	case kStringSet:
	case kSoundArray:
		return readContainer(cursor, type, key, extended, value);
	case kBool: {
		const byte *flag = cursor.take(1);
		if (!flag || (*flag != '0' && *flag != '1'))
			return false;
		value.type = V::kBool;
		value.integer = *flag == '1';
		return true;
	}
	case kSymbol:
		value.type = V::kSymbol;
		return cursor.hash(value.symbol);
	default:
		return false;
	}
}

void applyEntry(uint64 key, const PropertyValue &value, SceneInlineTransform &transform) {
	const float *v = value.components;
	switch (key) {
	case kButtonCommandKey:
		transform.hasButtonCommand = true;
		transform.buttonCommand = value.string;
		break;
	case kTextDialogKey:
		transform.textKey = value.string;
		break;
	case kParentNameKey:
		transform.parentName = value.string;
		break;
	case kIdleChoreKey:
		transform.idleChore = value.secondary;
		break;
	case kFontReferenceKey:
		transform.textFont = value.string;
		break;
	case kFirstTextKey:
		transform.textAlignment = value.integer;
		break;
	case kSecondTextKey:
		transform.verticalAlignment = value.integer;
		break;
	case kLightColorKey:
	case kTextColorKey: {
		SceneColor &color = key == kLightColorKey ? transform.lightColor : transform.textColor;
		color.r = v[0];
		color.g = v[1];
		color.b = v[2];
		color.a = v[3];
		if (key == kTextColorKey)
			transform.hasTextColor = true;
		break;
	}
	case kRenderGlobalScaleKey:
		transform.hasGlobalScale = true;
		transform.renderGlobalScale = v[0];
		break;
	case kTextScaleKey:
		transform.hasTextScale = true;
		transform.textScale = v[0];
		break;
	case kFieldOfViewKey:
		transform.fieldOfView = v[0];
		break;
	case kConstantAlphaKey:
		transform.alpha = v[0];
		break;
	case kTextLayerKey:
		transform.hasTextLayer = true;
		transform.textLayer = value.integer;
		break;
	case kLayerKey:
		transform.hasLayer = true;
		transform.layer = value.integer;
		break;
	case kTextureOverridesKey:
		transform.textureOverrides.clear();
		for (const auto &pair : value.textureOverrides)
			transform.textureOverrides.push_back({pair.source, pair.replacement});
		break;
	case kMaterialGroupKey:
		transform.materialGroups.clear();
		for (uint i = 0; i < value.keys.size(); ++i)
			transform.materialGroups.push_back({value.keys[i], value.strings[i]});
		break;
	case kLightGroupKey:
		transform.lightGroups = value.strings;
		break;
	case kSymbolKey:
		transform.symbol = value.symbol;
		break;
	case kPositionKey:
	case kAxisScaleKey: {
		SceneInlineVector &vector = key == kPositionKey ? transform.position : transform.axisScale;
		vector.x = v[0];
		vector.y = v[1];
		vector.z = v[2];
		if (key == kAxisScaleKey)
			transform.hasAxisScale = true;
		break;
	}
	case kQuaternionKey:
		transform.quaternion.x = v[0];
		transform.quaternion.y = v[1];
		transform.quaternion.z = v[2];
		transform.quaternion.w = v[3];
		break;
	}
}

bool wrongTransformType(uint64 key, uint64 type) {
	return ((key == kParentNameKey || key == kTextDialogKey || key == kButtonCommandKey) && type != kString) ||
	       ((key == kTextScaleKey || key == kConstantAlphaKey || key == kFieldOfViewKey) && type != kFloat) ||
	       ((key == kLightColorKey || key == kTextColorKey) && type != kColor) ||
	       (key == kIdleChoreKey && type != kChoreReference) ||
	       ((key == kFirstTextKey || key == kSecondTextKey) && type != kTextGroup) ||
	       ((key == kMaterialGroupKey || key == kTextureOverridesKey) && type != kStringMap) ||
	       (key == kLightGroupKey && type != kStringSet) ||
	       (key == kAxisScaleKey && type != kVector) ||
	       ((key == kLayerKey || key == kTextLayerKey) && type != kInt) ||
	       (key == kFontReferenceKey && type != kFontReference) ||
	       (key == kRenderGlobalScaleKey && type != kFloat) ||
	       (key == kPositionKey && type != kVector) ||
	       (key == kQuaternionKey && type != kQuaternion) ||
	       (key == kInitiallyVisibleKey && type != kBool) ||
	       (key == kSymbolKey && type != kSymbol);
}

struct InlineState {
	bool extended = false;
	PropertySet *properties = nullptr;
	SceneInlineTransform transform;
	Common::Array<uint64> keys, types;
	bool initiallyHidden = false;
	uint32 bytes = 0;
};

bool readLayer(const ByteBuffer &bytes, InlineState &state, Diagnostic &error) {
	if (bytes.size() > kMaxBytes - state.bytes)
		return fail(error, "scene_inline_size", "Inline block exceeds read limit");
	state.bytes += bytes.size();

	InlineCursor cursor(bytes);
	uint32 groups;
	if (!cursor.word(groups) || !groups || groups > kMaxGroups || groups > cursor.remaining() / 12)
		return fail(error, "scene_inline_count", "Invalid inline group count");

	const uint firstKey = state.keys.size();
	Common::Array<uint64> seenTypes;
	for (uint32 group = 0; group < groups; ++group) {
		uint64 type;
		uint32 count;
		if (!cursor.hash(type) || !cursor.word(count))
			return fail(error, "scene_inline_count", "Truncated inline group header");
		if (Common::find(seenTypes.begin(), seenTypes.end(), type) != seenTypes.end())
			return fail(error, "scene_inline_duplicate_group", "Duplicate inline group");
		seenTypes.push_back(type);
		const uint32 minSize = minimumValueSize(type, state.extended);
		if (!minSize) {
			error.code = "scene_inline_type";
			error.detail = Common::String::format("Unsupported inline group 0x%08x%08x",
			                                     (uint32)(type >> 32), (uint32)type);
			return false;
		}
		if ((type == kChoreReference && (!count || count > (state.extended ? 3u : 1u))) ||
		    ((type == kFloatPair || type == kFontReference) && count != 1) ||
		    (type == kTextGroup && (count < 1 || count > 2)) ||
		    count > kMaxEntries - state.keys.size() ||
		    count > cursor.remaining() / (8 + minSize))
			return fail(error, "scene_inline_count", "Invalid inline entry count");

		for (uint32 entry = 0; entry < count; ++entry) {
			uint64 key;
			if (!cursor.hash(key))
				return fail(error, "scene_inline_value", "Truncated inline property key");
			if (wrongTransformType(key, type))
				return fail(error, "scene_inline_transform", "Unexpected inline transform property type");
			for (uint i = 0; i < state.keys.size(); ++i) {
				if (state.keys[i] != key)
					continue;
				if (i >= firstKey)
					return fail(error, "scene_inline_duplicate_key", "Duplicate inline property key");
				if (state.types[i] != type)
					return fail(error, "scene_inline_transform", "Changed inline property type");
			}
			PropertyValue value;
			if (!readEntry(cursor, type, key, state.extended, value))
				return fail(error, "scene_inline_value", "Invalid or truncated inline property value");
			if (key == kInitiallyVisibleKey)
				state.initiallyHidden = !value.integer;
			applyEntry(key, value, state.transform);
			if (state.properties)
				state.properties->entries[key] = Common::move(value);
			state.keys.push_back(key);
			state.types.push_back(type);
		}
	}

	if (cursor.remaining())
		return fail(error, "scene_inline_trailing", "Unexpected bytes after inline groups");
	return true;
}

bool readFields(const ByteBuffer &bytes, const SceneAgent *agent, InlineState &state, Diagnostic &error) {
	error.clear();
	state.extended = agent != nullptr;
	if (agent) {
		if (agent->inheritedInline.size() >= 16)
			return fail(error, "scene_inline_count", "Too many inherited inline records");
		for (const auto &layer : agent->inheritedInline) {
			if (!readLayer(layer, state, error))
				return false;
		}
	}
	if (!readLayer(bytes, state, error))
		return false;
	const auto &seenKeys = state.keys;
	const bool hasPosition = Common::find(seenKeys.begin(), seenKeys.end(), kPositionKey) != seenKeys.end();
	const bool hasQuaternion = Common::find(seenKeys.begin(), seenKeys.end(), kQuaternionKey) != seenKeys.end();
	const bool hasSymbol = Common::find(seenKeys.begin(), seenKeys.end(), kSymbolKey) != seenKeys.end();
	if (!hasPosition && !hasQuaternion && !hasSymbol && state.initiallyHidden &&
	    (!agent || !agent->attachmentJoint)) {
		// Hidden scene helpers may carry only visibility/material overrides; give them a safe identity pose.
		state.transform.quaternion.w = 1;
		return true;
	}
	if (!hasPosition || !hasQuaternion || !hasSymbol)
		return fail(error, "scene_inline_transform", "Missing observed inline transform property");

	return true;
}

bool readTransform(const ByteBuffer &bytes, const SceneAgent *agent, SceneInlineTransform &result,
                   Diagnostic &error, PropertySet *properties = nullptr) {
	InlineState state;
	state.properties = properties;
	if (!readFields(bytes, agent, state, error))
		return false;

	auto &staged = state.transform;
	const bool hasParentName = Common::find(state.keys.begin(), state.keys.end(), kParentNameKey) != state.keys.end();
	const uint64 parent = staged.parentName.empty() ? 0 : Preferences::hash(staged.parentName.c_str(), staged.parentName.size());
	if (agent && agent->attachmentJoint) {
		if (!parent || !agent->hasAttachment(parent, staged.symbol))
			return fail(error, "scene_inline_parent", "Invalid skeleton attachment");
		// The transform carries the parent link. Keep the original symbol in the property set.
		staged.symbol = parent;
	} else if (hasParentName && staged.symbol != parent && !(agent && agent->hasMissingExternalParent())) {
		return fail(error, "scene_inline_parent", "Inline parent name and symbol disagree");
	}

	result = Common::move(staged);
	return true;
}

} // End of anonymous namespace

bool SceneInlineReader::attachmentCandidate(const SceneAgent &agent, SceneInlineTransform &candidate) {
	Diagnostic error;
	InlineState state;
	if (!readFields(agent.inlineBytes, &agent, state, error))
		return false;
	const auto &name = state.transform.parentName;
	if (!state.transform.symbol || name.empty() || Preferences::hash(name.c_str(), name.size()) == state.transform.symbol)
		return false;
	candidate = Common::move(state.transform);
	return true;
}

bool SceneInlineReader::parse(const SceneAgent &agent, SceneInlineTransform &result, Diagnostic &error) {
	if (!agent.created)
		return readTransform(agent.inlineBytes, &agent, result, error);
	// Script-created actors have no serialized transform. Their current pose
	// is stored in the scheduler, relative to this identity transform.
	error.clear();
	result = SceneInlineTransform();
	result.quaternion.w = 1;
	return true;
}

bool SceneInlineReader::parse(const ByteBuffer &bytes, SceneInlineTransform &result, Diagnostic &error) {
	return readTransform(bytes, nullptr, result, error);
}

bool SceneInlineReader::overrides(const SceneAgent &agent, PropertySet &result, Diagnostic &error) {
	error.clear();
	PropertySet staged;
	const auto &bytes = agent.inlineBytes;
	if (!agent.created && (!agent.inheritedInline.empty() ||
	    (!bytes.empty() && !(bytes.size() == 4 && READ_LE_UINT32(bytes.data()) == 0)))) {
		SceneInlineTransform transform;
		if (!readTransform(bytes, &agent, transform, error, &staged))
			return false;
	}
	result = Common::move(staged);
	return true;
}

} // End of namespace Telltale
