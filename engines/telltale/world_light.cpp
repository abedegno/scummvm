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


#include "telltale/script_scheduler.h"
#include "telltale/world_light.h"
#include "telltale/world_motion.h"

namespace Telltale {
namespace {

const uint64 kLightType = 0xb5a57cd9ee37278aULL;
const uint64 kLightGroups = 0x430f07ce012c7fdaULL;
const uint64 kLightColor = 0x2718db2f25907aeeULL;
const uint64 kAmbientScale = 0xe41fc30dd3a33f09ULL;
const uint64 kLightIntensity = 0x9bf739c3aa0cb52dULL;
const uint64 kLightMin = 0x94acf4ed5ce3004fULL;
const uint64 kLightMax = 0xe7bc8e59788d538cULL;

const PropertyValue *get(const PropertySet &props, uint64 key, PropertyValue::Type type) {
	const auto found = props.entries.find(key);
	return found != props.entries.end() && found->_value.type == type ? &found->_value : nullptr;
}

bool fail(Diagnostic &error, const Common::String &name) {
	error.code = "world_light";
	error.detail = "Invalid light or lighting group";
	error.resource = name;
	return false;
}

} // End of anonymous namespace

Math::Vector3d WorldLightGroup::shade(const Math::Vector3d &position, const Math::Vector3d &normal, bool mapped) const {
	Math::Vector3d color = ambient;
	for (const auto &light : lights) {
		float weight = 0;
		if (light.directional) {
			weight = light.origin.dotProduct(normal);
		} else {
			const Math::Vector3d delta = light.origin - position;
			const float distance = delta.getMagnitude();
			if (distance <= .00001f || distance >= light.maximum)
				continue;
			weight = delta.dotProduct(normal) / distance;
			if (distance > light.minimum) {
				const float range = (light.maximum - distance) / (light.maximum - light.minimum);
				weight *= mapped ? range * range : range;
			}
		}
		if (weight > 0)
			color += light.color * weight;
	}
	// Subtractive lights work within a group. Bump-mapped materials
	// retain overbright flashes until the diffuse texture is applied.
	const float limit = mapped ? 64.f : 1.f;
	return Math::Vector3d(CLIP(color.x(), 0.f, limit), CLIP(color.y(), 0.f, limit), CLIP(color.z(), 0.f, limit));
}

bool WorldLighting::load(const ScriptScheduler &scheduler, uint scene, Diagnostic &error) {
	if (scene >= scheduler.scenes().size())
		return fail(error, "scene");
	_scene = scene;
	_sceneAgent = 0xffffffff;
	_sources.clear();
	_groups.clear();
	_names.clear();
	const auto &agents = scheduler.scenes()[scene].definition.agents;
	for (uint i = 0; i < agents.size(); ++i) {
		if (agents[i].hasMissingExternalParent())
			continue;
		if (agents[i].name.equalsIgnoreCase(scheduler.scenes()[scene].definition.filename))
			_sceneAgent = i;
		const auto *props = scheduler.agentProperties(scene, i);
		if (!props)
			continue;
		const auto *groups = get(*props, kLightGroups, PropertyValue::kStringSet);
		const auto *type = get(*props, kLightType, PropertyValue::kLightType);
		if (!type || !groups || groups->strings.empty())
			continue;
		const auto *color = get(*props, kLightColor, PropertyValue::kColor);
		const auto *intensity = get(*props, kLightIntensity, PropertyValue::kFloat);
		const auto *lo = get(*props, kLightMin, PropertyValue::kFloat);
		const auto *hi = get(*props, kLightMax, PropertyValue::kFloat);
		if (_sources.size() >= 512 || type->integer < 0 || type->integer > 2 ||
		    !color || !intensity || !lo || !hi || groups->strings.size() > 128)
			return fail(error, agents[i].name);
		_sources.emplace_back();
		auto &source = _sources.back();
		source.agent = i;
		source.type = type->integer;
		source.minimum = lo->components[0];
		source.maximum = hi->components[0];
		source.color.set(color->components[0], color->components[1], color->components[2]);
		source.intensity = intensity->components[0];
		for (const auto &name : groups->strings) {
			uint index = 0;
			while (index < _names.size() && !_names[index].equalsIgnoreCase(name))
				++index;
			if (index == _names.size()) {
				if (index >= 512)
					return fail(error, agents[i].name);
				_names.push_back(name);
				_groups.emplace_back();
			}
			source.groups.push_back(index);
		}
	}
	return true;
}

bool WorldLighting::sample(const ScriptScheduler &scheduler, const WorldMotion &motion, const AgentPose &camera, Diagnostic &error) {
	for (auto &group : _groups) {
		group.ambient.set(0, 0, 0);
		group.lights.clear();
	}
	const float ambientScale = motion.scalar(_sceneAgent, kAmbientScale, 1);
	for (const auto &source : _sources) {
		const uint i = source.agent;
		if (!motion.visible(i, !scheduler.isAgentHidden(_scene, i)))
			continue;
		const float level = motion.scalar(i, kLightIntensity, source.intensity);
		if (level == 0)
			continue;
		WorldLight light;
		light.color = motion.vector(i, kLightColor, source.color);
		light.color *= level;
		if (source.type == 2) {
			for (uint group : source.groups)
				_groups[group].ambient += light.color * ambientScale;
			continue;
		}
		AgentPose pose;
		if (!scheduler.worldPose(_scene, i, pose, error, &motion))
			return false;
		light.directional = source.type == 0;
		if (light.directional) {
			light.origin.set(0, 0, 1);
			pose.rotation.transform(light.origin);
		} else {
			light.origin = pose.position - camera.position;
			light.minimum = motion.scalar(i, kLightMin, source.minimum);
			light.maximum = motion.scalar(i, kLightMax, source.maximum);
		}
		camera.rotation.transform(light.origin);
		for (uint group : source.groups)
			_groups[group].lights.push_back(light);
	}
	return true;
}

const WorldLightGroup *WorldLighting::group(const Common::String &name) const {
	for (uint i = 0; i < _names.size(); ++i)
		if (_names[i].equalsIgnoreCase(name))
			return &_groups[i];
	return nullptr;
}

} // End of namespace Telltale
