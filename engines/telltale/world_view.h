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


#ifndef TELLTALE_WORLD_VIEW_H
#define TELLTALE_WORLD_VIEW_H

#include "telltale/agent_pose.h"
#include "telltale/scene_inline.h"
#include "telltale/world_motion.h"
#include "telltale/world_light.h"
#include "telltale/world_raster.h"
#include "telltale/world_shadow.h"

namespace Telltale {

class ScriptScheduler;
class Cinematic;

class WorldView {
public:
	bool load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error);
	bool draw(const ResourceStore &store, const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error,
	          WorldRenderer *accelerator = nullptr);
	Common::String pick(int x, int y) const;

private:
	friend struct WorldMotionTestAccess;
	struct Actor {
		Common::String name;
		uint agent = 0;
		uint mesh = 0, baseMesh = 0;
		int32 layer = 0, baseLayer = 0;
		float alpha = 1, scale = 1;
		Math::Vector3d axis = Math::Vector3d(1, 1, 1);
		bool cameraFacing = false;
		bool testDepth = true, writeDepth = true;
		WorldShadow shadow;
		Common::Array<PropertyValue::TextureOverride> overrides;
		Common::Array<Common::String> groups;
	};
	static uint drawPassCount(bool animatedOverlay) { return animatedOverlay ? 4 : 2; }
	static bool inDrawPass(const Actor &actor, bool animatedOverlay, uint pass) {
		return !animatedOverlay || actor.testDepth == (pass >= 2);
	}

	struct SelectionBox {
		Common::String name;
		uint agent, parent = 0xffffffff;
		Math::Vector3d low, high;
		bool read(const PropertySet *props, bool rendered);
	};
	void markJointAttachedPickThrough();

	void orderActors();
	bool selectMesh(const ResourceStore &store, Actor &actor, const PropertySet *props, const Common::String &name, Diagnostic &error);
	bool updateActors(const ResourceStore &store, const ScriptScheduler &scheduler, Diagnostic &error);
	bool addActors(const ResourceStore &store, const ScriptScheduler &scheduler, uint first, Diagnostic &error);
	const RGBAImage *texture(const ResourceStore &store, const Common::String &name, Diagnostic &error);
	bool drawActor(const ResourceStore &store, const ScriptScheduler &scheduler, const Cinematic *clip, float seconds,
	               const AgentPose &camera, uint index, bool transparent, Diagnostic &error);
	bool drawSelectionBoxes(const ScriptScheduler &scheduler, const AgentPose &camera, Diagnostic &error);
	bool drawShadow(const ResourceStore &store, const ScriptScheduler &scheduler, const Cinematic *clip,
	                float seconds, const AgentPose &camera, const Actor &actor, float alpha, Diagnostic &error);
	uint _scene = 0;
	uint _bytes = 0;
	uint _vertexCount = 0, _indexCount = 0;
	WorldLighting _lights;
	Common::Array<Math::Vector3d> _normals;
	struct VertexLight {
		const WorldLightGroup *group = nullptr;
		bool mapped = false;
	};
	Common::Array<VertexLight> _shading;
	WorldMotion _motion;
	Common::Array<WorldVertex> _skinned;
	WorldRaster _raster;
	WorldRenderer *_accelerator = nullptr;
	WorldRenderer &renderer() { return _accelerator ? *_accelerator : _raster; }
	Common::Array<WorldPoint> _points;
	Common::Array<Actor> _actors;
	Common::Array<SelectionBox> _boxes;
	Common::Array<byte> _selectable;
	Common::Array<byte> _transparentPickDepth;
	Common::Array<uint> _attachmentParents;
	Common::Array<byte> _jointAttached;
	RGBAImage _white;
	Common::Array<WorldMesh> _meshes;
	Common::HashMap<Common::String, RGBAImage, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _images;
};

} // End of namespace Telltale

#endif
