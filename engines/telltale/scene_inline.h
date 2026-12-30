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


#ifndef TELLTALE_SCENE_INLINE_H
#define TELLTALE_SCENE_INLINE_H

#include "telltale/diagnostic.h"

namespace Telltale {

struct SceneInlineVector {
	float x = 0;
	float y = 0;
	float z = 0;
};

struct SceneInlineQuaternion {
	float x = 0;
	float y = 0;
	float z = 0;
	float w = 0;
};

struct SceneColor {
	float r = 1, g = 1, b = 1, a = 1;
};

struct MaterialGroup {
	Common::String texture, group;
};

struct MaterialOverride {
	Common::String source, replacement;
};

struct SceneInlineTransform {
	SceneInlineVector position;
	SceneInlineQuaternion quaternion;
	int32 layer = 0, textLayer = 0;
	bool hasTextLayer = false;
	bool hasLayer = false;
	bool hasGlobalScale = false;
	bool hasAxisScale = false;
	bool hasTextScale = false;
	bool hasTextColor = false;
	float fieldOfView = 0;
	float alpha = -1;
	float renderGlobalScale = 1.0f;
	SceneInlineVector axisScale;
	SceneColor textColor, lightColor;
	Common::Array<MaterialGroup> materialGroups;
	Common::Array<MaterialOverride> textureOverrides;
	Common::String buttonCommand;
	bool hasButtonCommand = false;
	Common::Array<Common::String> lightGroups;
	Common::String idleChore;
	uint32 textAlignment = 0, verticalAlignment = 0;
	float textScale = 1.0f;
	Common::String textKey;
	Common::String textFont;
	// Empty when the record has no authored parent name.
	Common::String parentName;
	uint64 symbol = 0;
};

struct SceneAgent;
struct PropertySet;

class SceneInlineReader {
public:
	// Reads a complete observed inline block. Failure leaves result unchanged.
	static bool parse(const SceneAgent &agent, SceneInlineTransform &result, Diagnostic &error);
	static bool parse(const ByteBuffer &bytes, SceneInlineTransform &result, Diagnostic &error);
	// Merged inline values only. The caller supplies the external property sets.
	static bool overrides(const SceneAgent &agent, PropertySet &result, Diagnostic &error);

private:
	friend class SceneReader;
	static bool attachmentCandidate(const SceneAgent &agent, SceneInlineTransform &candidate);
};

} // End of namespace Telltale
#endif
