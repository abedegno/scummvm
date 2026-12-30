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


#ifndef TELLTALE_INVENTORY_VIEW_H
#define TELLTALE_INVENTORY_VIEW_H

#include "telltale/agent_pose.h"
#include "telltale/scene_inline.h"
#include "telltale/world_mesh.h"
#include "telltale/world_raster.h"

namespace Telltale {

class ScriptScheduler;

class InventoryView {
public:
	// The mounted store supplies runtime item textures and must outlive the view.
	bool load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error);
	bool draw(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error);
	Common::String pick(int x, int y) const;
	// The click handler also queries hidden item slots beneath the blockers.
	Common::String hiddenItemAt(int x, int y) const;

private:
	struct Light {
		uint agent = 0;
		Common::String group;
		Math::Vector3d color, tint, position;
		float intensity = 1, gain = 1;
		bool point = false;
	};
	struct Material {
		Common::String texture, group;
		uint64 key = 0;
	};
	struct Layer {
		uint agent = 0;
		Common::String name;
		int mesh = -1;
		int32 order = 0;
		float alpha = 1, scale = 1;
		Math::Vector3d axis = Math::Vector3d(1, 1, 1);
		Common::Array<Material> materials;
		bool background = false;
		SceneColor color;

		bool selectable = false, pickable = false, hiddenSlot = false;
		Math::Vector3d low, high;
		AgentPose localCamera;
	};

	Common::String hitTest(int x, int y, bool hidden) const;
	bool loadAgent(const PropertySet &props, const Common::String &name, uint index, Diagnostic &error);
	bool loadMesh(const PropertySet &props, const Common::String &filename, Layer &layer, Diagnostic &error);
	const RGBAImage *texture(const Common::String &name, Diagnostic &error);
	bool updateLights(const ScriptScheduler &scheduler, const AgentPose &camera, Diagnostic &error);
	bool drawMesh(const ScriptScheduler &scheduler, const Layer &layer, const AgentPose &pose, Diagnostic &error);

	const ResourceStore *_store = nullptr;
	uint _scene = 0, _camera = 0;
	float _fieldOfView = 0, _focal = 0;
	uint _bytes = 0;
	Common::Array<WorldMesh> _meshes;
	Common::Array<Layer> _layers;
	Common::Array<Light> _lights;
	Common::HashMap<Common::String, RGBAImage, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _images;
	Common::Array<WorldPoint> _points;
	WorldRaster _raster;
};

} // End of namespace Telltale

#endif
