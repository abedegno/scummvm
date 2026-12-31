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


#include "common/algorithm.h"
#include "graphics/surface.h"
#include "math/matrix4.h"
#include "telltale/display.h"
#include "telltale/script_scheduler.h"
#include "telltale/world_texture.h"
#include "telltale/world_view.h"

namespace Telltale {
namespace {

const uint64 kExtentsMin = 0xa76c6eb8852c87f7ULL;
const uint64 kExtentsMax = 0x7e6967217385a1e5ULL;
const uint64 kFieldOfView = 0x284a26cda9e45d2dULL;
const uint64 kGlobalScale = 0x5da54d14fd6ff2e8ULL;
const uint64 kAxisScale = 0x8535a38d15763109ULL;
const uint64 kCameraFacing = 0x601f1c4ecd1f4e76ULL;
const uint64 kAlpha = 0xf8407c48dbd6b349ULL;
const uint64 kLayer = CinematicChannel::kLayer;
const uint64 kTextureOverrides = 0xb8a89c5795211d06ULL;

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "world_view";
	error.resource = name;
	error.detail = detail;
	return false;
}

const PropertyValue *get(const PropertySet *props, uint64 key, PropertyValue::Type type) {
	if (!props)
		return nullptr;
	const auto found = props->entries.find(key);
	return found != props->entries.end() && found->_value.type == type ? &found->_value : nullptr;
}

float scalar(const PropertySet *props, uint64 key, float fallback) {
	const auto *value = get(props, key, PropertyValue::kFloat);
	return value ? value->components[0] : fallback;
}

} // End of anonymous namespace

bool WorldView::load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error) {
	if (scene >= scheduler.scenes().size() || !scheduler.scenes()[scene].active ||
	    (!scheduler.scenes()[scene].world && !scheduler.scenes()[scene].animatedOverlay))
		return fail(error, "scene", "Expected a loaded world scene");
	WorldView staged;
	staged._scene = scene;
	if (!staged._motion.load(store, scheduler, scene, error) || !staged.addActors(store, scheduler, 0, error))
		return false;
	*this = Common::move(staged);
	return true;
}

void WorldView::orderActors() {
	Common::sort(_actors.begin(), _actors.end(), [](const Actor &a, const Actor &b) {
		return a.layer != b.layer ? a.layer < b.layer : a.agent < b.agent;
	});
}

bool WorldView::selectMesh(const ResourceStore &store, Actor &actor, const PropertySet *props,
                           const Common::String &name, Diagnostic &error) {
	uint index = 0;
	while (index < _meshes.size() && !_meshes[index].filename.equalsIgnoreCase(name))
		++index;
	if (index == _meshes.size()) {
		if (index >= 512)
			return fail(error, actor.name, "Scene mesh limit exceeded");
		WorldMesh geometry;
		if (!geometry.load(store, name, error) ||
		    (!geometry.palettes.empty() && !SkeletalPose::splitPalettes(geometry, error))) {
			if (error.resource.empty())
				error.resource = name;
			return false;
		}
		if (geometry.vertices.size() > 1000000 - _vertexCount || geometry.indices.size() > 6000000 - _indexCount)
			return fail(error, actor.name, "Scene geometry limit exceeded");
		_vertexCount += geometry.vertices.size();
		_indexCount += geometry.indices.size();
		_meshes.push_back(Common::move(geometry));
	}
	const auto &model = _meshes[index];
	if (!model.palettes.empty() && !_motion.bind(actor.agent, model, error))
		return false;
	actor.mesh = index;
	actor.groups.clear();
	const auto *groups = get(props, 0x75b067212f5922a9ULL, PropertyValue::kStringMap);
	for (const auto &batch : model.batches) {
		Common::String group = "default";
		if (groups) {
			for (uint j = 0; j < groups->keys.size(); ++j)
				if (groups->keys[j].equalsIgnoreCase(batch.textures[0])) {
					group = groups->strings[j];
					break;
				}
		}
		actor.groups.push_back(group);
	}
	return true;
}

bool WorldView::updateActors(const ResourceStore &store, const ScriptScheduler &scheduler, Diagnostic &error) {
	bool reorder = false, rebound = false;
	for (auto &actor : _actors) {
		MenuValue value;
		const int32 layer = _motion.value(actor.agent, CinematicChannel::kLayer, value) && value.type == MenuValue::kInt ?
		                    value.integer : actor.baseLayer;
		reorder |= layer != actor.layer;
		actor.layer = layer;
		const bool keyed = _motion.value(actor.agent, CinematicChannel::kMesh, value) &&
		                   value.type == MenuValue::kString && !value.string.empty();
		if (!keyed && actor.mesh == actor.baseMesh)
			continue;
		const auto &name = keyed ? value.string : _meshes[actor.baseMesh].filename;
		if (_meshes[actor.mesh].filename.equalsIgnoreCase(name))
			continue;
		if (!selectMesh(store, actor, scheduler.agentProperties(_scene, actor.agent), name, error))
			return false;
		rebound |= !_meshes[actor.mesh].palettes.empty();
	}
	if (reorder)
		orderActors();
	// Rebinding a skinned model creates a fresh pose at this same clock.
	return !rebound || _motion.sample(scheduler, error);
}

bool WorldView::SelectionBox::read(const PropertySet *props, bool rendered) {
	const auto *use = get(props, Preferences::hash("Useable - Name", 14), PropertyValue::kString);
	if (!use || use->string.empty())
		use = get(props, Preferences::hash("Map Location - Script", 21), PropertyValue::kString);
	const auto *lo = get(props, kExtentsMin, PropertyValue::kVector3);
	const auto *hi = get(props, kExtentsMax, PropertyValue::kVector3);
	if (!use || use->string.empty() || !lo || !hi)
		return false;
	low = Math::Vector3d(lo->components);
	high = Math::Vector3d(hi->components);
	// Invisible hotspots define their own use areas. For small pickups,
	// the mesh can be only a few pixels thick. Use its authored box too
	// if it fits inside the interaction radius. Larger meshes retain
	// their silhouette so holes and neighbouring objects stay clickable.
	if (!rendered)
		return true;
	const float radius = scalar(props, Preferences::hash("Walk Radius", 11), 0);
	const Math::Vector3d corner(MAX(fabsf(low.x()), fabsf(high.x())), MAX(fabsf(low.y()), fabsf(high.y())),
	                            MAX(fabsf(low.z()), fabsf(high.z())));
	return radius > 0 && corner.dotProduct(corner) <= radius * radius;
}

bool WorldView::addActors(const ResourceStore &store, const ScriptScheduler &scheduler, uint first, Diagnostic &error) {
	if (!_lights.load(scheduler, _scene, error))
		return false;
	const auto &records = scheduler.scenes()[_scene].definition.agents;
	const uint64 meshKey = CinematicChannel::kMesh;
	WorldShadow::Cache shadows;
	for (uint i = first; i < records.size(); ++i) {
		const auto *props = scheduler.agentProperties(_scene, i);
		const auto *mesh = get(props, meshKey, PropertyValue::kD3DMeshHandle);
		const bool rendered = mesh && !mesh->string.empty();
		if (_attachmentParents.size() <= i) {
			_attachmentParents.resize(i + 1);
			_jointAttached.resize(i + 1);
		}
		_attachmentParents[i] = 0xffffffff;
		_jointAttached[i] = records[i].attachmentJoint != 0;
		SceneInlineTransform transform;
		Diagnostic ignored;
		if (SceneInlineReader::parse(records[i], transform, ignored) && !transform.parentName.empty()) {
			for (uint parent = 0; parent < records.size(); ++parent) {
				if (records[parent].name.equalsIgnoreCase(transform.parentName)) {
					_attachmentParents[i] = parent;
					break;
				}
			}
		}
		SelectionBox box;
		if (box.read(props, rendered)) {
			box.name = records[i].name;
			box.agent = i;
			box.parent = _attachmentParents[i];
			_boxes.push_back(box);
		}
		if (!rendered)
			continue;

		Actor actor;
		actor.agent = i;
		actor.name = records[i].name;
		if (!actor.shadow.load(store, actor.name, props, shadows, error))
			return false;
		if (!selectMesh(store, actor, props, mesh->string, error))
			return false;
		actor.baseMesh = actor.mesh;
		actor.alpha = scalar(props, kAlpha, -1);
		actor.scale = scalar(props, kGlobalScale, 1);
		if (const auto *value = get(props, kLayer, PropertyValue::kInt))
			actor.layer = actor.baseLayer = value->integer;
		if (const auto *value = get(props, 0xcd4bc42ef3d8cdb0ULL, PropertyValue::kBool))
			actor.testDepth = value->integer != 0;
		if (const auto *value = get(props, 0xe12cc4678b21a08eULL, PropertyValue::kBool))
			actor.writeDepth = value->integer != 0;
		if (const auto *value = get(props, kCameraFacing, PropertyValue::kBool))
			actor.cameraFacing = value->integer != 0;
		if (const auto *value = get(props, kAxisScale, PropertyValue::kVector3))
			actor.axis = Math::Vector3d(value->components[0], value->components[1], value->components[2]);
		if (const auto *value = get(props, kTextureOverrides, PropertyValue::kTextureOverrides))
			actor.overrides = value->textureOverrides;
		_actors.push_back(Common::move(actor));
	}
	if (_actors.empty())
		return fail(error, scheduler.scenes()[_scene].name, "World contains no drawables");
	orderActors();
	return true;
}

const RGBAImage *WorldView::texture(const ResourceStore &store, const Common::String &name, Diagnostic &error) {
	const auto found = _images.find(name);
	if (found != _images.end())
		return &found->_value;
	TextureDefinition file;
	if (!TextureReader::load(store, name, file, error))
		return nullptr;
	const uint bytes = file.width * file.height * 4;
	const uint remaining = 384 * 1024 * 1024 - _bytes;
	if (_images.size() >= 1024 || bytes > remaining) {
		fail(error, name, "Scene texture budget exceeded");
		return nullptr;
	}
	RGBAImage image;
	image.width = file.width;
	image.height = file.height;
	if (!TextureReader::decodeRGBA(file, image.pixels, error))
		return nullptr;
	if (file.mipmapped && !image.makeMipmaps(remaining)) {
		fail(error, name, "Invalid or oversized scene mipmap chain");
		return nullptr;
	}
	_bytes += image.byteSize();
	auto &slot = _images[name];
	slot = Common::move(image);
	return &slot;
}

bool WorldView::draw(const ResourceStore &store, const ScriptScheduler &scheduler, Graphics::Surface &frame,
                     Diagnostic &error, WorldRenderer *accelerator) {
	if (_scene >= scheduler.scenes().size() || frame.w != kScreenWidth || frame.h != kScreenHeight)
		return fail(error, "scene", "Missing world or invalid surface");
	const auto &world = scheduler.scenes()[_scene];
	if (!world.active || world.cameraStack.empty())
		return fail(error, world.name, "No active world camera");
	// AgentCreate appends effects during playback. Preserve existing poses,
	// mesh bindings and the image addresses used as GPU texture keys.
	const uint firstNew = _motion.agentCount();
	if (firstNew != world.definition.agents.size() &&
	    (!_motion.extend(scheduler, error) || !addActors(store, scheduler, firstNew, error)))
		return false;
	_accelerator = accelerator;
	float seconds = 0;
	uint32 id = 0;
	const Cinematic *clip = scheduler.playingDialog(seconds, id);
	const uint cam = world.cameraStack.back();
	const auto &camName = world.definition.agents[cam].name;
	const auto *props = scheduler.agentProperties(_scene, cam);
	if (!_motion.sample(scheduler, error) || !updateActors(store, scheduler, error))
		return false;
	const auto &records = world.definition.agents;
	_selectable.resize(records.size());
	_transparentPickDepth.resize(records.size());
	for (uint i = 0; i < records.size(); ++i) {
		_selectable[i] = scheduler.agentSelectable(_scene, i, false);
		_transparentPickDepth[i] = 0;
	}
	for (const auto &box : _boxes) {
		if (box.parent < records.size() && _selectable[box.agent] &&
		    _motion.visible(box.agent, !scheduler.isAgentHidden(_scene, box.agent)) && !_selectable[box.parent])
			_transparentPickDepth[box.parent] = 1;
	}
	markJointAttachedPickThrough();
	const float fov = _motion.scalar(cam, kFieldOfView, scalar(props, kFieldOfView, 0));
	if (!(fov > 1 && fov <= 160))
		return fail(error, camName, "Invalid world field of view");
	AgentPose camera;
	if (!scheduler.worldPose(_scene, cam, camera, error, &_motion))
		return false;
	camera.rotation = camera.rotation.inverse();
	if (!_lights.sample(scheduler, _motion, camera, error))
		return false;
	const float focal = kActiveHeight * .5f / tan(fov * .75f * M_PI / 360.0);
	const Common::Rect clipRect(0, kActiveTop, kScreenWidth, kActiveTop + kActiveHeight);
	const float nearPlane = scalar(props, 0xa78605bf8a5bb6d9ULL, .01f);
	if (!renderer().begin(frame, clipRect, focal, nearPlane))
		return fail(error, camName, "Invalid world viewport");
	if (!world.animatedOverlay)
		frame.fillRect(Common::Rect(frame.w, frame.h), frame.format.RGBToColor(0, 0, 0));
	// Draw each layer's solid surfaces before its blended surfaces.
	for (uint first = 0; first < _actors.size();) {
		uint end = first + 1;
		while (end < _actors.size() && _actors[first].layer == _actors[end].layer)
			++end;
		// Overlay plates must be behind depth-tested 3D actors in their layer.
		// Keep each group’s solid pass before its blended pass.
		for (uint pass = 0; pass < drawPassCount(world.animatedOverlay); ++pass) {
			const bool transparent = (pass % 2) != 0;
			for (uint i = first; i < end; ++i) {
				if (!inDrawPass(_actors[i], world.animatedOverlay, pass))
					continue;
				if (_motion.visible(_actors[i].agent, !scheduler.isAgentHidden(_scene, _actors[i].agent)) &&
				    !drawActor(store, scheduler, clip, seconds, camera, i, transparent, error))
					return false;
			}
		}
		first = end;
	}
	if (!drawSelectionBoxes(scheduler, camera, error))
		return false;
	return renderer().finish() || fail(error, world.name, "World renderer failed to finish frame");
}

void WorldView::markJointAttachedPickThrough() {
	const uint count = MIN(_attachmentParents.size(), _transparentPickDepth.size());
	for (uint agent = 0; agent < count; ++agent) {
		const uint parent = _attachmentParents[agent];
		// Mounted sibling meshes share an assembly root with its use boxes.
		// Let those boxes pass their mesh in the box pass; unrelated geometry
		// keeps its normal pick depth and still occludes them.
		if (_jointAttached[agent] && !_selectable[agent] && parent < count && _transparentPickDepth[parent])
			_transparentPickDepth[agent] = 1;
	}
}

bool WorldView::drawSelectionBoxes(const ScriptScheduler &scheduler, const AgentPose &camera, Diagnostic &error) {
	static const uint16 faces[] = {
		0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5,
		0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6,
		0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3
	};
	if (!_boxes.empty() && _white.pixels.empty()) {
		_white.width = _white.height = 1;
		_white.pixels.resize(4, 255);
	}
	WorldPaint paint;
	paint.pickOnly = true;
	for (uint i = 0; i < _boxes.size(); ++i) {
		const auto &box = _boxes[i];
		if (!_motion.visible(box.agent, !scheduler.isAgentHidden(_scene, box.agent)) || !_selectable[box.agent])
			continue;
		AgentPose pose;
		if (!scheduler.worldPose(_scene, box.agent, pose, error, &_motion))
			return false;
		const auto low = _motion.vector(box.agent, kExtentsMin, box.low);
		const auto high = _motion.vector(box.agent, kExtentsMax, box.high);
		const auto rotation = camera.rotation * pose.rotation;
		Math::Vector3d origin = pose.position - camera.position;
		camera.rotation.transform(origin);
		_points.resize(8);
		for (uint v = 0; v < 8; ++v) {
			Math::Vector3d pos(v & 1 ? high.x() : low.x(), v & 2 ? high.y() : low.y(), v & 4 ? high.z() : low.z());
			rotation.transform(pos);
			pos += origin;
			_points[v] = WorldPoint(pos.x(), pos.y(), pos.z(), 0, 0);
		}
		paint.actor = _actors.size() + i + 1;
		if (!renderer().batch(_white, paint, _points, faces, ARRAYSIZE(faces)))
			return fail(error, box.name, "Invalid selection box");
	}
	return true;
}

bool WorldView::drawShadow(const ResourceStore &store, const ScriptScheduler &scheduler, const Cinematic *clip,
                           float seconds, const AgentPose &camera, const Actor &actor, float alpha, Diagnostic &error) {
	AgentPose body, shadow;
	if (!scheduler.worldPose(_scene, actor.agent, body, error, &_motion))
		return false;
	if (!actor.shadow.sample(clip, seconds, body, shadow))
		return true;
	const auto &mesh = actor.shadow.mesh();
	const auto *image = texture(store, mesh.batches[0].textures[0], error);
	if (!image)
		return false;

	const Math::Matrix4 rotation = (camera.rotation * shadow.rotation).toMatrix();
	Math::Vector3d origin = shadow.position - camera.position;
	camera.rotation.transform(origin);
	_points.resize(mesh.vertices.size());
	for (uint i = 0; i < mesh.vertices.size(); ++i) {
		const auto &v = mesh.vertices[i];
		Math::Vector3d p(v.x, v.y, v.z);
		rotation.transform(&p, false);
		p += origin;
		_points[i] = WorldPoint(p.x(), p.y(), p.z(), v.u, v.v);
		_points[i].alpha = alpha < 0 ? 1 : alpha;
	}
	WorldPaint paint;
	paint.writeDepth = false;
	return renderer().batch(*image, paint, _points, mesh.indices.data(), mesh.indices.size()) ||
	       fail(error, actor.name, "Could not draw shadow");
}

bool WorldView::drawActor(const ResourceStore &store, const ScriptScheduler &scheduler, const Cinematic *clip,
                          float seconds, const AgentPose &camera, uint index, bool transparent, Diagnostic &error) {
	const Actor &actor = _actors[index];
	const auto &mesh = _meshes[actor.mesh];
	const float alpha = _motion.scalar(actor.agent, kAlpha, actor.alpha);
	if (alpha == 0)
		return true;
	if (transparent && !actor.shadow.empty() && !drawShadow(store, scheduler, clip, seconds, camera, actor, alpha, error))
		return false;
	bool transformed = false;
	for (uint b = 0; b < mesh.batches.size(); ++b) {
		const auto &batch = mesh.batches[b];
		const uint mode = batch.materialMode;
		const bool blend = mode == 1 || WorldPaint::blendFor(mode) != WorldPaint::kNormal || (alpha >= 0 && alpha < 1);
		if (transparent != blend)
			continue;
		if (!transformed) {
			AgentPose pose;
			if (!scheduler.worldPose(_scene, actor.agent, pose, error, &_motion)) {
				// As with flat display layers, an overlay effect attached
				// to a closed inventory has no pose in this scene.
				if (scheduler.scenes()[_scene].animatedOverlay && error.code == "agent_pose.external_parent") {
					error.clear();
					return true;
				}
				return false;
			}
			const float scale = _motion.scalar(actor.agent, kGlobalScale, actor.scale);
			const auto axis = _motion.vector(actor.agent, kAxisScale, actor.axis) * scale;
			Math::Vector3d translation = pose.position - camera.position;
			camera.rotation.transform(translation);
			// The camera looks along +Z, with +X on the left. Face the
			// mesh back towards the camera without flipping it upside down.
			const Math::Quaternion view = actor.cameraFacing ? Math::Quaternion(0, 1, 0, 0) : camera.rotation * pose.rotation;
			const Math::Matrix4 rotation = view.toMatrix();
			if (!mesh.palettes.empty() && !_motion.skin(actor.agent, mesh, _skinned, error))
				return false;
			const auto &vertices = mesh.palettes.empty() ? mesh.vertices : _skinned;
			if (fabsf(axis.x()) < .00001f || fabsf(axis.y()) < .00001f || fabsf(axis.z()) < .00001f)
				return true;
			_points.resize(vertices.size());
			_normals.resize(vertices.size());
			_shading.resize(vertices.size());
			for (uint i = 0; i < vertices.size(); ++i) {
				const auto &v = vertices[i];
				Math::Vector3d pos(v.x * axis.x(), v.y * axis.y(), v.z * axis.z());
				rotation.transform(&pos, false);
				pos += translation;
				_shading[i] = VertexLight();
				WorldPoint &p = _points[i];
				p = WorldPoint(pos.x(), pos.y(), pos.z(), v.u, v.v);
				p.u1 = v.u1;
				p.v1 = v.v1;
				auto &normal = _normals[i];
				normal.set(v.nx / axis.x(), v.ny / axis.y(), v.nz / axis.z());
				normal.normalize();
				rotation.transform(&normal, false);
				p.alpha = v.alpha * (alpha < 0 ? 1 : alpha);
			}
			transformed = true;
		}
		const Common::String source = batch.texture(0, actor.overrides);
		// An explicitly empty override suppresses this material, e.g. the
		// transition band shared by multiple sky layers.
		if (source.empty())
			continue;
		const uint64 symbol = Preferences::hash(source.c_str(), source.size());
		WorldTexture material;
		_motion.texture(actor.agent, symbol, material);
		Common::String name = material.name;
		if (name.empty() && (!clip || !clip->texture(actor.name, symbol, seconds, name)))
			name = scheduler.textureOverride(actor.name, source);
		const auto *image = texture(store, name, error);
		if (!image) {
			error.resource = actor.name + "/" + source + "/" + name;
			return false;
		}
		WorldPaint paint;
		if (mesh.hasUV1) {
			const auto lightmap = batch.texture(3, actor.overrides);
			if (!lightmap.empty()) {
				paint.lightmap = texture(store, lightmap, error);
				if (!paint.lightmap)
					return false;
				paint.mapped = !batch.texture(4, actor.overrides).empty();
			}
		}
		const auto *group = _lights.group(actor.groups[b]);
		// Material ranges can be very sparse. Shade just the referenced
		// vertices and reuse the result until the lighting group or material response changes.
		const uint16 *tri = &mesh.indices[batch.startIndex];
		const bool transformUV = material.transformsUV();
		for (uint j = 0; j < 3 * batch.triangleCount; ++j) {
			const uint v = tri[j];
			if (transformUV)
				material.map(mesh.vertices[v], _points[v]);
			if (_shading[v].group == group && _shading[v].mapped == paint.mapped)
				continue;
			_shading[v].group = group;
			_shading[v].mapped = paint.mapped;
			auto &p = _points[v];
			if (group) {
				const auto color = group->shade(Math::Vector3d(p.x, p.y, p.z), _normals[v], paint.mapped);
				p.red = color.x();
				p.green = color.y();
				p.blue = color.z();
			} else {
				p.red = p.green = p.blue = 1;
			}
		}
		paint.tile = true;
		paint.testDepth = actor.testDepth;
		paint.writeDepth = actor.testDepth && actor.writeDepth;
		paint.writePickDepth = !_transparentPickDepth[actor.agent];
		paint.glow = batch.glow;
		paint.cullBack = !batch.twoSided;
		paint.blend = WorldPaint::blendFor(mode);
		paint.ignoreAlpha = mode == 0;
		paint.alphaTest = mode == 3 ? 128 : 0;
		paint.actor = _selectable[actor.agent] ? index + 1 : 0;
		if (!renderer().batch(*image, paint, _points, tri, batch.triangleCount * 3))
			return fail(error, actor.name, "Could not render material");
		// Other materials can share these vertices, including the same lighting group.
		if (transformUV) {
			for (uint j = 0; j < 3 * batch.triangleCount; ++j) {
				const uint v = tri[j];
				_points[v].u = mesh.vertices[v].u;
				_points[v].v = mesh.vertices[v].v;
			}
		}
	}
	return true;
}

Common::String WorldView::pick(int x, int y) const {
	const uint actor = _accelerator ? _accelerator->pick(x, y) : _raster.pick(x, y);
	if (!actor)
		return Common::String();
	if (actor <= _actors.size())
		return _actors[actor - 1].name;
	const uint box = actor - _actors.size() - 1;
	return box < _boxes.size() ? _boxes[box].name : Common::String();
}

} // End of namespace Telltale
