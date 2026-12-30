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

#ifndef TELLTALE_MENU_VIEW_H
#define TELLTALE_MENU_VIEW_H

#include "telltale/menu_idle.h"
#include "telltale/idle_clock.h"
#include "telltale/ui_raster.h"

namespace Telltale {

class ScriptScheduler;
struct SceneAgent;
struct PropertySet;

// Resources survive between frames. Poses, animated properties and picking
// rectangles are evaluated together from the current script state.
class MenuView {
public:
	static bool drawLoading(const ResourceStore &store, const Common::String &name, Graphics::Surface &frame, Diagnostic &error);
	bool load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error);
	bool draw(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error);
	Common::String pick(int x, int y, Common::String *under = nullptr) const;
	void drawCursor(Graphics::Surface &frame, int x, int y, bool active) const;
	bool drawItemCursor(const ResourceStore &store, const PropertySet &props, Graphics::Surface &frame,
	                    int x, int y, Diagnostic &error);

private:
	struct Cursor {
		RGBAImage image;
		float size = 0, x = 0, y = 0;
	};
	struct Light {
		Common::String name, group;
		SceneColor color;
	};
	struct Surface {
		uint endIndex = 0;
		RGBAImage image;
	};
	struct Material {
		UIMesh mesh;
		bool overridden = false;
		Common::Array<Surface> surfaces;
	};
	struct Idle {
		Common::String name;
		MenuIdle animation;
		bool texture = false;
	};
	struct Layer {
		Common::String name;
		uint agent = 0;
		int32 order = 0;
		int material = -1;
		int light = -1;
		int idle = -1;
		IdleClock idleClock;
		float alpha = 1;
		float scale = 1;
		SceneInlineVector axis;
		RGBAImage text;
		Common::String font, dialog, label, literal, currentLabel, currentText;
		float width = 0;
		SceneColor color, shadow;
		float textScale = 1, shadowHeight = 0;
		float kerning = 1, leading = 1;
		uint lines = 1;
		uint32 alignment = 2, vertical = 0;
		bool selectable = false, hasExtents = false;
		SceneInlineVector low, high;
		Common::Rect bounds;
	};

	bool loadCursor(const ResourceStore &store, const char *name, Cursor &cursor, Diagnostic &error);
	bool loadAgent(const ResourceStore &store, const SceneAgent &record, uint index,
	               const SceneInlineTransform &local, Diagnostic &error);
	bool loadMesh(const ResourceStore &store, const PropertySet &properties, const SceneInlineTransform &local,
	              Layer &layer, Diagnostic &error);
	bool loadIdle(const ResourceStore &store, const SceneAgent &record, const PropertySet &properties,
	              const SceneInlineTransform &local, Layer &layer, Diagnostic &error);
	bool loadText(const PropertySet &properties, const SceneInlineTransform &local, Layer &layer, Diagnostic &error);
	bool updateText(const ScriptScheduler &scheduler, Layer &layer, Diagnostic &error);

	const ResourceStore *_store = nullptr;
	uint _scene = 0, _camera = 0;
	uint32 _imageBytes = 0;
	float _fieldOfView = 0;
	Cursor _cursors[2];
	Common::String _itemTexture;
	RGBAImage _itemImage;
	Common::Array<Light> _lights;
	Common::Array<Material> _materials;
	Common::Array<Idle> _idles;
	Common::Array<Layer> _layers;
};

} // End of namespace Telltale

#endif
