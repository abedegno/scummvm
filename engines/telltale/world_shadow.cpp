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

#include "telltale/cinematic.h"
#include "telltale/preferences.h"
#include "telltale/world_shadow.h"

namespace Telltale {
namespace {

const uint64 kShadowProperties = 0x8334b10b895f9c71ULL;
const uint64 kInitiallyVisible = 0x2aa2de83fb51649cULL;
const uint64 kVisible = 0x9c3c5c9dcb9e790eULL;

bool fail(Diagnostic &error, const Common::String &resource, const char *detail) {
	error.code = "world_shadow";
	error.resource = resource;
	error.detail = detail;
	return false;
}

const PropertyValue *get(const PropertySet &props, const char *name, PropertyValue::Type type) {
	const auto it = props.entries.find(Preferences::hash(name, strlen(name)));
	return it != props.entries.end() && it->_value.type == type ? &it->_value : nullptr;
}

bool flag(const PropertySet &props, const char *name, bool expected) {
	const auto *value = get(props, name, PropertyValue::kBool);
	return value && value->integer == expected;
}

} // End of anonymous namespace

bool WorldShadow::Shape::prepare(const PropertySet &props) {
	const auto *axis = get(props, "Render Axis Scale", PropertyValue::kVector3);
	const auto *scale = get(props, "Render Global Scale", PropertyValue::kFloat);
	const auto *delta = get(props, "Shadow Offset", PropertyValue::kVector3);
	const auto *alpha = get(props, "Render Constant Alpha", PropertyValue::kFloat);
	const auto *layer = get(props, "Render Layer", PropertyValue::kInt);
	if (!axis || !scale || !delta || !alpha || alpha->components[0] != -1 || !layer || layer->integer != 0 ||
	    !flag(props, "Render Depth Test", true) || !flag(props, "Render Depth Write", false) ||
	    !flag(props, "Render Color Write", true) || !flag(props, "Camera Facing", false) ||
	    !get(props, "Render Texture Overrides", PropertyValue::kEmptyStringMap))
		return false;
	const auto initial = props.entries.find(kInitiallyVisible);
	if (initial != props.entries.end()) {
		if (initial->_value.type != PropertyValue::kBool)
			return false;
		visible = initial->_value.integer != 0;
	}

	if (mesh.batches.size() != 1 || mesh.hasUV1 || mesh.hasAlpha || !mesh.palettes.empty() ||
	    mesh.vertices.empty() || mesh.vertices.size() > 512 || mesh.indices.size() > 1536)
		return false;
	const auto &batch = mesh.batches[0];
	if (batch.materialMode != 1 || batch.textures[0].empty())
		return false;
	for (uint i = 1; i < ARRAYSIZE(batch.textures); ++i)
		if (!batch.textures[i].empty())
			return false;

	// The zero Y scale projects the mesh onto the actor's local XZ plane.
	const float radius = axis->components[0] * scale->components[0];
	if (!(radius > 0 && radius <= 16 && scale->components[0] > 0) ||
	    axis->components[1] != 0 || axis->components[2] != axis->components[0] ||
	    delta->components[0] != 0 || delta->components[2] != 0 ||
	    !(delta->components[1] > 0 && delta->components[1] <= 1))
		return false;
	offset.set(0, delta->components[1], 0);
	const float plane = mesh.vertices.front().y;
	for (auto &v : mesh.vertices) {
		if (v.y != plane)
			return false;
		v.x *= radius;
		v.y = 0;
		v.z *= radius;
	}
	return true;
}

bool WorldShadow::load(const ResourceStore &store, const Common::String &actor, const PropertySet *props,
                       Cache &cache, Diagnostic &error) {
	error.clear();
	const auto *ref = props && props->entries.contains(kShadowProperties) ? &props->entries[kShadowProperties] : nullptr;
	if (ref && ref->type != PropertyValue::kPropertySetHandle)
		return fail(error, actor, "Invalid shadow property handle");
	if (!ref || ref->string.empty()) {
		*this = WorldShadow();
		return true;
	}

	const Common::String &name = ref->string;
	const auto found = cache.find(name);
	if (found != cache.end()) {
		_shape = found->_value;
	} else {
		if (cache.size() >= 16)
			return fail(error, name, "Scene shadow limit exceeded");
		PropertySet settings;
		if (!PropertySetReader::load(store, name, settings, error))
			return false;
		const auto *model = get(settings, "D3D Mesh", PropertyValue::kD3DMeshHandle);
		if (!model || model->string.empty())
			return fail(error, name, "Missing shadow mesh");
		Common::SharedPtr<Shape> shape(new Shape);
		if (!shape->mesh.load(store, model->string, error))
			return false;
		if (!shape->prepare(settings))
			return fail(error, name, "Unsupported shadow properties or material");
		cache[name] = shape;
		_shape = shape;
	}
	_target = actor + "_shadow";
	return true;
}

bool WorldShadow::sample(const Cinematic *clip, float seconds, const AgentPose &body, AgentPose &out) const {
	if (!_shape)
		return false;
	MenuValue value;
	if (clip && clip->sample(_target, kVisible, seconds, value)) {
		if (value.type != MenuValue::kBool || !value.boolean)
			return false;
	} else if (!_shape->visible) {
		return false;
	}
	Math::Vector3d delta = _shape->offset;
	body.rotation.transform(delta);
	out = body;
	out.position += delta;
	return true;
}

} // End of namespace Telltale
