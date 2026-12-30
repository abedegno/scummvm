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
#include "telltale/display.h"
#include "telltale/inventory_view.h"
#include "telltale/script_scheduler.h"

namespace Telltale {
namespace {

const uint64 kMaterialGroups = 0x75b067212f5922a9ULL;
const uint64 kLightGroups = 0x430f07ce012c7fdaULL;
// Measured point-light contribution in the scroll material's group.
const uint64 kPointGain = 0x59abaaa4e3dc1532ULL;

uint64 key(const char *name) {
	return Preferences::hash(name, strlen(name));
}

bool fail(Diagnostic &error, const Common::String &name, const char *detail) {
	error.code = "inventory_view";
	error.resource = name;
	error.detail = detail;
	return false;
}

bool active(const ScriptScheduler &scheduler, uint scene) {
	return scene < scheduler.scenes().size() && scheduler.scenes()[scene].active &&
	       scheduler.scenes()[scene].name == "ui_inventory";
}

const PropertyValue *get(const PropertySet &props, uint64 id, PropertyValue::Type type) {
	const auto it = props.entries.find(id);
	return it != props.entries.end() && it->_value.type == type ? &it->_value : nullptr;
}

float scalar(const PropertySet &props, const char *name, float fallback) {
	const auto *v = get(props, key(name), PropertyValue::kFloat);
	return v ? v->components[0] : fallback;
}

float sample(const ScriptScheduler &scheduler, uint scene, uint agent, const char *name, float fallback) {
	MenuValue value;
	return scheduler.timelineSample(scene, agent, key(name), value) && value.type == MenuValue::kFloat ?
	       value.components[0] : fallback;
}

SceneColor color(const float *components) {
	SceneColor value;
	value.r = components[0];
	value.g = components[1];
	value.b = components[2];
	value.a = components[3];
	return value;
}

void backdrop(Graphics::Surface &frame, const SceneColor &tint) {
	const float a = CLIP(tint.a, 0.f, 1.f);
	const float src[] = {CLIP(tint.r, 0.f, 1.f) * a * 255, CLIP(tint.g, 0.f, 1.f) * a * 255,
	                     CLIP(tint.b, 0.f, 1.f) * a * 255};
	if (!a)
		return;
	for (int y = kActiveTop; y < kActiveTop + kActiveHeight; ++y) {
		byte *p = (byte *)frame.getBasePtr(0, y);
		for (int x = 0; x < kScreenWidth; ++x, p += 4) {
			for (int i = 0; i < 3; ++i)
				p[i] = (byte)(p[i] * (1 - a) + src[i] + .5f);
			p[3] = 255;
		}
	}
}

} // End of anonymous namespace

bool InventoryView::load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error) {
	error.clear();
	if (!active(scheduler, scene))
		return fail(error, "ui_inventory", "Expected an active inventory scene");
	const auto &agents = scheduler.scenes()[scene].definition.agents;
	if (agents.size() > 128)
		return fail(error, "ui_inventory", "Inventory agent limit exceeded");

	InventoryView staged;
	staged._store = &store;
	staged._scene = scene;
	for (uint i = 0; i < agents.size(); ++i) {
		const auto &agent = agents[i];
		if (agent.created)
			continue;
		const PropertySet *props = scheduler.agentProperties(scene, i);
		PropertySet defaults;
		if (!props) {
			// The script VM resolves properties lazily. Inline scene values
			// take precedence over inherited files on untouched actors too.
			if (!SceneInlineReader::overrides(agent, defaults, error)) {
				error.resource = agent.name;
				return false;
			}
			for (const auto &name : agent.propertyResources) {
				PropertySet inherited;
				if (!PropertySetReader::load(store, name, inherited, error))
					return false;
				for (const auto &entry : inherited.entries)
					if (!defaults.entries.contains(entry._key))
						defaults.entries[entry._key] = entry._value;
			}
			props = &defaults;
		}
		if (!staged.loadAgent(*props, agent.name, i, error))
			return false;
	}
	if (!(staged._fieldOfView > 1 && staged._fieldOfView <= 160) || staged._layers.empty())
		return fail(error, "ui_inventory", "Missing inventory camera, field of view or layers");
	Common::sort(staged._layers.begin(), staged._layers.end(), [](const Layer &a, const Layer &b) {
		return a.order != b.order ? a.order < b.order : a.agent < b.agent;
	});
	*this = Common::move(staged);
	return true;
}

bool InventoryView::loadAgent(const PropertySet &props, const Common::String &name, uint index, Diagnostic &error) {
	using Value = PropertyValue;
	if (name == "cam_ui_inventory") {
		_camera = index;
		_fieldOfView = scalar(props, "Field of View", 0);
		return true;
	}
	if (const auto *groups = get(props, kLightGroups, Value::kStringSet)) {
		const auto *type = get(props, key("Light Type"), Value::kLightType);
		const auto *rgb = get(props, key("Light Color"), Value::kColor);
		if (!type || !rgb || (type->integer != 1 && type->integer != 2))
			return fail(error, name, "Invalid inventory light");
		Light light;
		light.agent = index;
		light.color = Math::Vector3d(rgb->components);
		light.intensity = scalar(props, "Light Intensity", 1);
		light.point = type->integer == 1;
		if (light.point) {
			const auto *gain = get(props, kPointGain, Value::kFloat);
			if (!gain || gain->components[0] < 0 || gain->components[0] > 1)
				return fail(error, name, "Invalid inventory point light");
			light.gain = gain->components[0];
		}
		for (const auto &group : groups->strings) {
			if (_lights.size() >= 32)
				return fail(error, name, "Inventory light limit exceeded");
			light.group = group;
			_lights.push_back(light);
		}
		return true;
	}

	Layer layer;
	layer.name = name;
	layer.agent = index;
	const auto *background = get(props, key("Text Background"), Value::kBool);
	const auto *mesh = get(props, key("D3D Mesh"), Value::kD3DMeshHandle);
	const auto *selectable = get(props, key("Game Selectable"), Value::kBool);
	layer.selectable = selectable && selectable->integer;
	if (background && background->integer) {
		const auto *rgba = get(props, key("Text Background Color"), Value::kColor);
		const auto *order = get(props, key("Text Render Layer"), Value::kInt);
		if (!rgba || !order)
			return fail(error, name, "Invalid inventory backdrop");
		layer.background = true;
		layer.color = color(rgba->components);
		layer.order = order->integer;
	} else if (mesh && !mesh->string.empty()) {
		if (!loadMesh(props, mesh->string, layer, error))
			return false;
	} else if (!layer.selectable)
		return true;

	if (layer.selectable) {
		const auto *low = get(props, key("Extents Min"), Value::kVector3);
		const auto *high = get(props, key("Extents Max"), Value::kVector3);
		if (!low || !high || low->components[0] >= high->components[0] || low->components[1] >= high->components[1] ||
		    low->components[2] != 0 || high->components[2] != 0)
			return fail(error, name, "Expected planar inventory hit extents");
		layer.low = Math::Vector3d(low->components);
		layer.high = Math::Vector3d(high->components);
	}
	_layers.push_back(Common::move(layer));
	return true;
}

bool InventoryView::loadMesh(const PropertySet &props, const Common::String &filename, Layer &layer, Diagnostic &error) {
	using Value = PropertyValue;
	const auto *order = get(props, key("Render Layer"), Value::kInt);
	const auto *axis = get(props, key("Render Axis Scale"), Value::kVector3);
	layer.scale = scalar(props, "Render Global Scale", 1);
	layer.alpha = scalar(props, "Render Constant Alpha", -1);
	if (layer.alpha == -1)
		layer.alpha = 1;
	if (!order || !axis || layer.scale < 0 || layer.scale > 100 || layer.alpha < 0 || layer.alpha > 1 ||
	    fabs(axis->components[0]) > 100 || fabs(axis->components[1]) > 100 || fabs(axis->components[2]) > 100)
		return fail(error, layer.name, "Invalid inventory layer, scale or alpha");
	layer.order = order->integer;
	layer.axis = Math::Vector3d(axis->components);
	uint index = 0;
	while (index < _meshes.size() && !_meshes[index].filename.equalsIgnoreCase(filename))
		++index;
	if (index == _meshes.size()) {
		if (index >= 32)
			return fail(error, filename, "Inventory mesh limit exceeded");
		_meshes.emplace_back();
		WorldMesh &mesh = _meshes.back();
		if (!mesh.load(*_store, filename, error))
			return false;
		if (mesh.vertices.size() > 4096 || mesh.indices.size() > 16384 ||
		    mesh.batches.size() > 16 || !mesh.palettes.empty())
			return fail(error, filename, "Expected a small static inventory mesh");
	}
	layer.mesh = index;
	const auto *overrides = get(props, key("Render Texture Overrides"), Value::kTextureOverrides);
	const auto *groups = get(props, kMaterialGroups, Value::kStringMap);
	for (const auto &batch : _meshes[index].batches) {
		Material material;
		material.texture = overrides ? batch.texture(0, overrides->textureOverrides) : batch.textures[0];
		material.key = key(material.texture.c_str());
		if (groups) {
			for (uint i = 0; i < groups->keys.size(); ++i) {
				if (groups->keys[i].equalsIgnoreCase(batch.textures[0]))
					material.group = groups->strings[i];
			}
		}
		layer.materials.push_back(Common::move(material));
	}
	return true;
}

const RGBAImage *InventoryView::texture(const Common::String &name, Diagnostic &error) {
	const auto it = _images.find(name);
	if (it != _images.end())
		return &it->_value;
	TextureDefinition file;
	if (!TextureReader::load(*_store, name, file, error))
		return nullptr;
	if (_images.size() >= 128 || file.width * file.height * 4 > 64 * 1024 * 1024 - _bytes) {
		fail(error, name, "Inventory texture limit exceeded");
		return nullptr;
	}
	RGBAImage image;
	if (!TextureReader::decodeRGBA(file, image.pixels, error))
		return nullptr;
	image.width = file.width;
	image.height = file.height;
	_bytes += image.pixels.size();
	auto &cached = _images[name];
	cached = Common::move(image);
	return &cached;
}

bool InventoryView::updateLights(const ScriptScheduler &scheduler, const AgentPose &camera, Diagnostic &error) {
	for (auto &light : _lights) {
		if (scheduler.isAgentHidden(_scene, light.agent)) {
			light.tint.set(0, 0, 0);
			continue;
		}
		MenuValue value;
		light.tint = light.color;
		if (scheduler.timelineSample(_scene, light.agent, key("Light Color"), value) &&
		    value.type == MenuValue::kColor)
			light.tint = Math::Vector3d(value.components);
		light.tint *= light.gain * sample(scheduler, _scene, light.agent, "Light Intensity", light.intensity);
		if (light.point) {
			AgentPose pose;
			if (!scheduler.worldPose(_scene, light.agent, pose, error))
				return false;
			light.position = pose.position - camera.position;
			camera.rotation.transform(light.position);
		}
	}
	return true;
}

bool InventoryView::drawMesh(const ScriptScheduler &scheduler, const Layer &layer, const AgentPose &pose, Diagnostic &error) {
	const float scale = sample(scheduler, _scene, layer.agent, "Render Global Scale", layer.scale);
	const float alpha = sample(scheduler, _scene, layer.agent, "Render Constant Alpha", layer.alpha);
	if (scale <= 0 || alpha <= 0)
		return true;
	MenuValue value;
	Math::Vector3d axis = layer.axis;
	if (scheduler.timelineSample(_scene, layer.agent, key("Render Axis Scale"), value) &&
	    value.type == MenuValue::kVector)
		axis = Math::Vector3d(value.components);
	axis *= scale;
	const auto &mesh = _meshes[layer.mesh];
	_points.resize(mesh.vertices.size());
	for (uint i = 0; i < mesh.vertices.size(); ++i) {
		const auto &v = mesh.vertices[i];
		Math::Vector3d point(v.x * axis.x(), v.y * axis.y(), v.z * axis.z());
		pose.rotation.transform(point);
		point += pose.position;
		_points[i] = WorldPoint(point.x(), point.y(), point.z(), v.u, v.v);
		_points[i].alpha = v.alpha * alpha;
	}

	for (uint i = 0; i < mesh.batches.size(); ++i) {
		const auto &batch = mesh.batches[i];
		const auto &material = layer.materials[i];
		if (material.texture.empty())
			continue;
		Math::Vector3d ambient(1, 1, 1);
		const Light *point = nullptr;
		if (!material.group.empty()) {
			ambient.set(0, 0, 0);
			for (const auto &light : _lights) {
				if (!material.group.equalsIgnoreCase(light.group))
					continue;
				if (light.point)
					point = &light;
				else
					ambient += light.tint;
			}
		}
		const bool additive = batch.materialMode == 5 || batch.materialMode == 8;
		if (additive && !point && !ambient.x() && !ambient.y() && !ambient.z())
			continue;

		Common::String name = scheduler.textureOverride(layer.name, material.texture);
		float offset = 0;
		if (scheduler.timelineSample(_scene, layer.agent, material.key, value)) {
			if (value.type == MenuValue::kFloat)
				offset = value.components[0];
			else if (value.type == MenuValue::kString)
				name = value.string;
			else if (value.type == MenuValue::kBool && !value.boolean)
				continue;
		}
		if (name.empty())
			continue;
		const auto *image = texture(name, error);
		if (!image)
			return false;
		for (uint j = batch.minVertex; j <= batch.maxVertex; ++j) {
			auto &p = _points[j];
			const auto &v = mesh.vertices[j];
			Math::Vector3d tint = ambient;
			if (point && axis.x() && axis.y() && axis.z()) {
				// Transform normals with the inverse scale for the mirrored scroll.
				Math::Vector3d normal(v.nx / axis.x(), v.ny / axis.y(), v.nz / axis.z());
				pose.rotation.transform(normal);
				const Math::Vector3d delta = point->position - Math::Vector3d(p.x, p.y, p.z);
				const float length = normal.length() * delta.length();
				if (length > 0)
					tint += point->tint * MAX(0.f, Math::Vector3d::dotProduct(normal, delta) / length);
			}
			p.u = v.u + offset;
			p.red = tint.x();
			p.green = tint.y();
			p.blue = tint.z();
		}

		// The two curved scrolls use cutout, tiling materials. The flat
		// sprites blend in layer order without occluding their neighbours.
		WorldPaint paint;
		paint.tile = batch.materialMode == 3;
		paint.writeDepth = batch.materialMode == 0 || batch.materialMode == 3;
		paint.ignoreAlpha = batch.materialMode == 0;
		paint.alphaTest = batch.materialMode == 3 ? 128 : 0;
		paint.blend = WorldPaint::blendFor(batch.materialMode);
		const uint16 *tri = &mesh.indices[batch.startIndex];
		for (uint j = 0; j < batch.triangleCount; ++j, tri += 3)
			_raster.triangle(*image, paint, _points[tri[0]], _points[tri[1]], _points[tri[2]]);
	}
	return true;
}

bool InventoryView::draw(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error) {
	error.clear();
	_focal = 0;
	if (!_store || !active(scheduler, _scene))
		return fail(error, "ui_inventory", "No active inventory view");
	const auto &scene = scheduler.scenes()[_scene];
	const auto &agents = scene.definition.agents;
	if (_camera >= agents.size() || agents[_camera].name != "cam_ui_inventory")
		return fail(error, scene.name, "Inventory camera changed");
	const float fov = sample(scheduler, _scene, _camera, "Field of View", _fieldOfView);
	if (!(fov > 1 && fov <= 160))
		return fail(error, scene.name, "Invalid inventory field of view");
	const float focal = kActiveHeight * .5f / tan(fov * .75f * M_PI / 360.0);
	const Common::Rect viewport(0, kActiveTop, kScreenWidth, kActiveTop + kActiveHeight);
	if (frame.w != kScreenWidth || frame.h != kScreenHeight || !_raster.begin(frame, viewport, focal, .03f))
		return fail(error, scene.name, "Expected the game RGBA surface");
	if (scene.hidden)
		return true;

	AgentPose camera;
	if (!scheduler.worldPose(_scene, _camera, camera, error))
		return false;
	camera.rotation = camera.rotation.inverse();
	if (!updateLights(scheduler, camera, error))
		return false;
	for (auto &layer : _layers) {
		layer.pickable = false;
		if (layer.agent >= agents.size() || agents[layer.agent].name != layer.name)
			return fail(error, layer.name, "Inventory agent changed");
		const bool hidden = scheduler.isAgentHidden(_scene, layer.agent);
		layer.hiddenSlot = hidden && layer.selectable && layer.name.hasPrefixIgnoreCase("ui_inventory_item_");
		if (hidden && !layer.hiddenSlot)
			continue;
		if (layer.background) {
			MenuValue value;
			const bool animated = scheduler.timelineSample(_scene, layer.agent, key("Text Background Color"), value);
			backdrop(frame, animated && value.type == MenuValue::kColor ? color(value.components) : layer.color);
			continue;
		}
		AgentPose pose;
		if (!scheduler.worldPose(_scene, layer.agent, pose, error))
			return false;
		pose.position -= camera.position;
		camera.rotation.transform(pose.position);
		pose.rotation = camera.rotation * pose.rotation;
		if (layer.hiddenSlot || (layer.selectable && scheduler.agentSelectable(layer.name, true))) {
			layer.pickable = true;
			layer.localCamera.rotation = pose.rotation.inverse();
			layer.localCamera.position = pose.position * -1.f;
			layer.localCamera.rotation.transform(layer.localCamera.position);
		}
		if (!hidden && layer.mesh >= 0 && !drawMesh(scheduler, layer, pose, error))
			return false;
	}
	_focal = focal;
	return true;
}

Common::String InventoryView::pick(int x, int y) const {
	return hitTest(x, y, false);
}

Common::String InventoryView::hiddenItemAt(int x, int y) const {
	return hitTest(x, y, true);
}

Common::String InventoryView::hitTest(int x, int y, bool hidden) const {
	if (!_focal || x < 0 || x >= kScreenWidth || y < kActiveTop || y >= kActiveTop + kActiveHeight)
		return {};
	// Intersect each authored XY plane in its own space. Render scale only
	// stretches the artwork. Rotated blockers still have rotated hit areas.
	for (uint i = _layers.size(); i > 0; --i) {
		const auto &layer = _layers[i - 1];
		if (!layer.pickable || layer.hiddenSlot != hidden)
			continue;
		const auto &camera = layer.localCamera;
		Math::Vector3d ray(kScreenWidth / 2 - x, kScreenHeight / 2 - y, _focal);
		camera.rotation.transform(ray);
		if (fabs(ray.z()) < .00001f)
			continue;
		const float t = -camera.position.z() / ray.z();
		if (t * _focal < .03f)
			continue;
		const Math::Vector3d hit = camera.position + ray * t;
		if (hit.x() >= layer.low.x() && hit.x() <= layer.high.x() &&
		    hit.y() >= layer.low.y() && hit.y() <= layer.high.y())
			return layer.name;
	}
	return {};
}

} // End of namespace Telltale
