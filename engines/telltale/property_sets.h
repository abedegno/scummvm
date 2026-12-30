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


#ifndef TELLTALE_PROPERTY_SETS_H
#define TELLTALE_PROPERTY_SETS_H

#include "telltale/resources.h"

namespace Telltale {

struct PropertyValue {
	enum Type {
		kBool, kInt, kFloat, kString, kVector3, kStringArray, kSoundHandle, kColor,
		kChoreHandle, kInputMapperHandle, kWalkBoxesHandle, kTextAlignment, kVector2,
		kFontHandle, kDialogResourceHandle, kTextureHandle, kD3DMeshHandle,
		kOpaqueRenderableA, kOpaqueRenderableB, kEmptyStringMap, kSkeletonHandle,
		kTextureOverrides, kAnimOrChore, kNavMode, kLightType, kRange, kStringSet,
		kStringMap, kPropertySetHandle, kPhonemeTableHandle, kSoundArray, kChoreArray,
		kNavTriple, kLipData, kSymbol, kQuaternion, kRect, kChoicePresentation,
		kLookAtLimits, kTypeCount
	} type = kBool;

	struct TextureOverride {
		Common::String source;
		Common::String replacement;
	};

	int32 integer = 0;
	uint64 symbol = 0;
	int32 rect[4] = {};
	float components[4] = {};
	Common::String string, secondary;
	Common::Array<Common::String> keys, strings;
	Common::Array<TextureOverride> textureOverrides;
	Common::Array<float> limits;
};

struct PropertySet {
	Common::Array<Common::String> parents;
	Common::Array<Common::String> sources;
	Common::HashMap<uint64, PropertyValue> entries;
};

class PropertySetReader {
public:
	static bool parse(const ByteBuffer &, PropertySet &, Diagnostic &);
	static bool load(const ResourceStore &, const Common::String &, PropertySet &, Diagnostic &);
};

} // End of namespace Telltale
#endif
