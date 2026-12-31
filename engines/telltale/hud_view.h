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

#ifndef TELLTALE_HUD_VIEW_H
#define TELLTALE_HUD_VIEW_H

#include "common/ptr.h"
#include "telltale/agent_pose.h"
#include "telltale/world_mesh.h"
#include "telltale/world_raster.h"

namespace Telltale {

class ScriptScheduler;
class WorldView;

// The store stays mounted while the scripts change text and reveal materials.
// The inventory scene is composited between the two HUD passes.
class HudView {
public:
	bool load(const ResourceStore &store, const ScriptScheduler &scheduler, Diagnostic &error);
	bool draw(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error);
	bool drawTitles(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error);
	bool drawOverlay(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error);
	bool drawMenu(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error);
	bool hasVisibleScene(const ScriptScheduler &scheduler, const Common::String &name = Common::String()) const;
	bool modal() const { return _modal; }
	uint32 drawnSubtitle() const { return _drawnSubtitle; }
	Common::String pick(int x, int y) const;
	Common::String triggerAt(int x, int y) const;

private:
	friend struct HudViewTestAccess;
	static float lineSpacing(float leading, bool externallyPinned);
	struct Layer {
		uint agent;
		int32 order;
		bool text;
	};
	struct Scene {
		Common::String name;
		uint index = 0;
		int32 priority = 0;
		int camera = -1;
		Common::SharedPtr<WorldView> models;
		Common::Array<Common::String> names;
		Common::Array<PropertySet> defaults;
		Common::Array<Layer> layers;
		Common::HashMap<Common::String, uint, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> lights;

		const PropertySet &properties(const ScriptScheduler &scheduler, uint index) const;
	};
	struct Mask {
		Common::String file, texture;
		Math::Vector3d position, axis;
		float focal = 0;
		Common::Rect bounds;
		ByteBuffer pixels, shade;
		Math::Vector3d tint;

		bool project(const WorldMesh &mesh, const Common::String &material, const RGBAImage &image,
		             const Math::Vector3d &origin, const Math::Vector3d &scale, float projection);
		void subtract(Graphics::Surface &frame, const Math::Vector3d &light, float alpha);
	};
	struct Face {
		RGBAImage image;
		uint height = 0;
		Common::Rect glyphs[256];
	};
	struct Hit {
		Common::String name;
		bool trigger = false;
		float focal = 0;
		AgentPose camera;
		Math::Vector3d low, high;
	};

	bool refresh(const ScriptScheduler &scheduler, Diagnostic &error);
	bool readScene(const ScriptScheduler &scheduler, Scene &scene, Diagnostic &error);
	enum Pass { kTitles, kOverlay, kMenu };
	bool render(const ScriptScheduler &scheduler, Graphics::Surface &frame, Pass pass, Diagnostic &error);
	bool drawScene(const ScriptScheduler &scheduler, Graphics::Surface &frame, const Scene &scene, Diagnostic &error);
	bool drawMesh(const ScriptScheduler &scheduler, Graphics::Surface &frame, const Scene &scene, uint agent,
	              const AgentPose &pose, float focal, Diagnostic &error);
	bool drawText(const ScriptScheduler &scheduler, Graphics::Surface &frame, const Scene &scene, uint agent,
	              const Math::Vector3d &position, float focal, bool externalParent, Diagnostic &error);
	bool decode(const TextureDefinition &file, RGBAImage &image, Diagnostic &error);
	const Face *face(const Common::String &name, Diagnostic &error);
	const RGBAImage *texture(const Common::String &name, Diagnostic &error);
	Common::String hitTest(int x, int y, bool trigger) const;

	const ResourceStore *_store = nullptr;
	uint _bytes = 0;
	uint32 _drawnSubtitle = 0;
	bool _modal = false;
	Common::Array<Scene> _scenes;
	Common::Array<Hit> _hits;
	Common::Array<WorldPoint> _vertices;
	Common::HashMap<uint, Mask> _masks;
	Common::HashMap<Common::String, WorldMesh, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _meshes;
	Common::HashMap<Common::String, RGBAImage, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _images;
	Common::HashMap<Common::String, Face, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _fonts;
	Common::HashMap<Common::String, Common::String> _labels;
	WorldRaster _raster;
};

} // End of namespace Telltale

#endif
