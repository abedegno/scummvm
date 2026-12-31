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
#include "telltale/agent_pose.h"
#include "telltale/display.h"
#include "telltale/script_scheduler.h"
#include "telltale/lua50/lauxlib.h"

namespace Telltale {

using namespace Lua50;

// Direction queries return the local axes, including for cameras on a
// moving parent. Explicit vector conversions use the whole parent chain.
int ScriptScheduler::agentDirection(State *state, bool forward) {
	if (lua_gettop(state) != 1)
		return luaL_error(state, "Expected one agent for a direction vector");
	const auto &q = owner(state).positionAgent(state, kLocalSpace)->localRotation;
	Math::Vector3d axis(forward ? 0 : -1, 0, forward ? 1 : 0);
	Math::Quaternion(q.x, q.y, q.z, q.w).transform(axis);
	return pushPosition(state, axis.x(), axis.y(), axis.z());
}

int ScriptScheduler::agentGetRightVec(State *state) {
	return agentDirection(state, false);
}

int ScriptScheduler::agentGetForwardVec(State *state) {
	return agentDirection(state, true);
}

int ScriptScheduler::rotateVector(State *state, bool world) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 2))
		return luaL_error(state, "Expected an agent and a vector");
	const auto v = readPosition(state, "direction");
	auto &scheduler = owner(state);
	const auto *object = scheduler.positionAgent(state, kLocalSpace);
	AgentPose pose;
	bool resolved;
	{
		Diagnostic error;
		resolved = scheduler.worldPose(object->scene, object->agent, pose, error);
	}
	if (!resolved)
		return luaL_error(state, "Cannot resolve agent axes");
	Math::Vector3d result(v.x, v.y, v.z);
	(world ? pose.rotation : pose.rotation.inverse()).transform(result);
	return pushPosition(state, result.x(), result.y(), result.z());
}

int ScriptScheduler::agentRotateToWorld(State *state) {
	return rotateVector(state, true);
}

int ScriptScheduler::agentRotateToLocal(State *state) {
	return rotateVector(state, false);
}

int ScriptScheduler::rotateAroundAxis(State *state) {
	if (lua_gettop(state) != 3 || !lua_istable(state, 1) || !lua_istable(state, 2) || lua_type(state, 3) != LUA_TNUMBER)
		return luaL_error(state, "MathRotateAroundAxis expects a vector, axis and angle");
	const auto v = readPosition(state, "vector", 1);
	const auto axis = readPosition(state, "axis");
	const double degrees = lua_tonumber(state, 3);
	const double length = sqrt(double(axis.x) * axis.x + double(axis.y) * axis.y + double(axis.z) * axis.z);
	if (!(length > 0 && degrees >= -FLT_MAX && degrees <= FLT_MAX))
		return luaL_error(state, "Expected a nonzero axis and a finite angle");
	Math::Vector3d result(v.x, v.y, v.z);
	const Math::Vector3d unit(axis.x / length, axis.y / length, axis.z / length);
	Math::Quaternion(unit, fmod(degrees, 360.0)).transform(result);
	return pushPosition(state, result.x(), result.y(), result.z());
}

// The two-argument UI call unprojects onto the camera's near plane. The
// three-argument call intersects the screen ray with the requested world-Z
// plane, as used by the examine cursor. Always derive the ray from the
// authored camera rather than the object's previous position.
bool ScriptScheduler::placeAtNearPlane(AgentObject &object, const SceneInlineVector &screen,
		bool fixedWorldZ, double worldZ) {
	const auto &scene = _scenes[object.scene];
	if ((!fixedWorldZ && object.parented) || !scene.name.hasPrefix("ui_") || screen.z != 0 ||
	    fabs(screen.x) > 128 || fabs(screen.y) > 128)
		return false;
	if (fixedWorldZ && !(worldZ >= -FLT_MAX && worldZ <= FLT_MAX))
		return false;
	auto place = [&](const Math::Vector3d &worldPosition) {
		SceneInlineVector local;
		if (object.parented) {
			AgentPose current;
			Diagnostic error;
			if (!scriptPose(object, current, error))
				return false;
			const auto &q = object.localRotation;
			Math::Quaternion inverse = Math::Quaternion(q.x, q.y, q.z, q.w) * current.rotation.inverse();
			Math::Vector3d delta = worldPosition - current.position;
			inverse.normalize().transform(delta);
			local.x = object.localPosition.x + float(delta.x());
			local.y = object.localPosition.y + float(delta.y());
			local.z = object.localPosition.z + float(delta.z());
		} else {
			local.x = float(worldPosition.x());
			local.y = float(worldPosition.y());
			local.z = float(worldPosition.z());
		}
		if (!(fabs(local.x) <= FLT_MAX && fabs(local.y) <= FLT_MAX && fabs(local.z) <= FLT_MAX))
			return false;
		object.localPosition = local;
		return true;
	};
	const Common::String name = "cam_" + scene.name.substr(3);
	const int activeCamera = fixedWorldZ && !scene.cameraStack.empty() ? int(scene.cameraStack.back()) : -1;
	for (uint i = 0; i < scene.definition.agents.size(); ++i) {
		const auto &record = scene.definition.agents[i];
		if ((activeCamera >= 0 ? int(i) != activeCamera : record.name != name))
			continue;
		bool hasModuleCamera = false, hasUiCamera = false;
		for (const auto &resource : record.propertyResources) {
			hasModuleCamera |= resource == "module_camera.prop";
			hasUiCamera |= resource == "cam_ui.prop";
		}
		AgentObject *camera = agentObject(object.scene, i);
		AgentPose pose;
		Diagnostic error;
		if (!loadProperties(*camera) || !worldPose(object.scene, i, pose, error))
			return false;
		const auto &entries = camera->properties.entries;
		const auto fov = entries.find(Preferences::hash("Field of View", 13));
		if (fov == entries.end() || fov->_value.type != PropertyValue::kFloat)
			return false;
		const double degrees = fov->_value.components[0];
		if (!(degrees >= 1 && degrees <= 160))
			return false;
		if (!hasModuleCamera && (!fixedWorldZ || !hasUiCamera))
			return false;
		double depth = 1;
		if (hasModuleCamera) {
			const auto nearPlane = entries.find(Preferences::hash("Clip Plane - Near", 17));
			if (nearPlane == entries.end() || nearPlane->_value.type != PropertyValue::kFloat)
				return false;
			depth = nearPlane->_value.components[0];
		}
		if (!(depth > 0 && depth <= 1e6))
			return false;
		const double height = 2 * depth * tan(degrees * .75 * M_PI / 360);
		Math::Vector3d ray((.5 - screen.x) * height * kScreenWidth / kActiveHeight,
		                   (.5 - screen.y) * height, depth);
		pose.rotation.transform(ray);
		if (fixedWorldZ) {
			if (fabs(ray.z()) < 1e-9)
				return false;
			const double scale = (worldZ - pose.position.z()) / ray.z();
			if (!(scale > 0 && scale <= 1e6))
				return false;
			ray *= scale;
		}
		Math::Vector3d position = ray + pose.position;
		return place(position);
	}
	return false;
}

bool ScriptScheduler::cameraProjection(uint scene, uint agent, AgentPose &pose, double &scale) const {
	const auto &cameras = _scenes[scene].cameras;
	const auto *props = agentProperties(scene, agent);
	const uint64 key = Preferences::hash("Field of View", 13);
	if (!props || !props->entries.contains(key) || props->entries[key].type != PropertyValue::kFloat ||
	    Common::find(cameras.begin(), cameras.end(), agent) == cameras.end())
		return false;
	const float fov = props->entries[key].components[0];
	Diagnostic error;
	if (!(fov > 1 && fov <= 160) || !worldPose(scene, agent, pose, error))
		return false;
	scale = .5 / tan(fov * .75 * M_PI / 360.0);
	return true;
}

int ScriptScheduler::cameraProject(State *state) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 2))
		return luaL_error(state, "CameraGetScreenPosFromWorldPos expects a camera and position");
	const auto v = readPosition(state, "world position");
	auto &scheduler = owner(state);
	const auto *object = scheduler.positionAgent(state, kLocalSpace);
	AgentPose camera;
	double scale;
	if (!scheduler.cameraProjection(object->scene, object->agent, camera, scale))
		return luaL_error(state, "Invalid camera projection");
	Math::Vector3d point(v.x, v.y, v.z);
	point -= camera.position;
	camera.rotation.inverse().transform(point);
	if (!(point.z() > .0001f))
		return luaL_error(state, "Expected a position in front of the camera");
	scale /= point.z();
	return pushPosition(state, .5 - point.x() * scale * kActiveHeight / kScreenWidth,
	                    .5 - point.y() * scale, point.z());
}

int ScriptScheduler::pathAgentFacePos(State *state) {
	if (lua_gettop(state) != 2 || !lua_istable(state, 2))
		return luaL_error(state, "PathAgentFacePos expects an agent and a local position");
	const auto v = readPosition(state, "target");
	auto *object = owner(state).positionAgent(state, kLocalSpace);
	faceDirection(*object, double(v.x) - object->localPosition.x, double(v.z) - object->localPosition.z);
	return 0;
}

void ScriptScheduler::faceDirection(AgentObject &actor, double x, double z) {
	if (x == 0 && z == 0)
		return;
	const double half = atan2(x, z) * .5;
	auto &q = actor.localRotation;
	q.x = q.z = 0;
	q.y = sin(half);
	q.w = cos(half);
}

int ScriptScheduler::pathAgentGetUsePosition(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2)
		return luaL_error(state, "PathAgentGetUsePosition expects an actor and a target");
	auto *actor = scheduler.positionAgent(state, kLocalSpace);
	lua_remove(state, 1);
	auto *target = scheduler.positionAgent(state, kLocalSpace);
	if (actor->scene != target->scene || !scheduler.loadProperties(*actor) || !scheduler.loadProperties(*target))
		return luaL_error(state, "Invalid use position agents");

	const auto &a = actor->properties.entries, &t = target->properties.entries;
	const uint64 radius = Preferences::hash("Walk Radius", 11);
	const auto walker = a.find(radius);
	const auto object = t.find(radius);
	const auto dir = t.find(Preferences::hash("Use Direction", 13));
	if (walker == a.end() || walker->_value.type != PropertyValue::kFloat ||
	    object == t.end() || object->_value.type != PropertyValue::kFloat ||
	    dir == t.end() || dir->_value.type != PropertyValue::kVector3)
		return luaL_error(state, "Missing use direction or walk radius");
	AgentPose pose;
	bool resolved;
	{
		Diagnostic error;
		resolved = scheduler.worldPose(target->scene, target->agent, pose, error);
	}
	if (!resolved)
		return luaL_error(state, "Cannot place use target");

	// The direction is in the target's own axes. Keep the pitch until Lua
	// projects the result onto the actor's walk boxes.
	const auto &v = dir->_value.components;
	Math::Vector3d offset(v[0], v[1], v[2]);
	pose.rotation.transform(offset);
	if (!offset.getMagnitude())
		offset.set(actor->localPosition.x - pose.position.x(), 0, actor->localPosition.z - pose.position.z());
	const float distance = walker->_value.components[0] + object->_value.components[0];
	if (!(distance >= 0 && distance <= FLT_MAX))
		return luaL_error(state, "Invalid walk radii");
	if (offset.getMagnitude())
		pose.position += offset * (distance / offset.getMagnitude());
	return pushPosition(state, pose.position.x(), pose.position.y(), pose.position.z());
}

PropertyValue *ScriptScheduler::walkBoxesHandle(uint scene) {
	const auto &definition = _scenes[scene].definition;
	for (uint i = 0; i < definition.agents.size(); ++i) {
		if (definition.agents[i].name != definition.filename)
			continue;
		auto *owner = agentObject(scene, i);
		Diagnostic error;
		if (!resolveProperties(*owner, error))
			break;
		auto it = owner->properties.entries.find(Preferences::hash("Walk Boxes", 10));
		if (it == owner->properties.entries.end() || it->_value.type != PropertyValue::kWalkBoxesHandle)
			break;
		return &it->_value;
	}
	return nullptr;
}

int ScriptScheduler::sceneSetWalkBoxes(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 2 ? scheduler.activeSceneIndex(state) : -1;
	auto *handle = scene < 0 ? nullptr : scheduler.walkBoxesHandle(scene);
	if (!handle || !scheduler._resources || lua_type(state, 2) != LUA_TSTRING || lua_strlen(state, 2) > 255)
		return luaL_error(state, "SceneSetWalkBoxes expects an active scene and walk mesh");
	char message[256] = {};
	{
		Common::String name(lua_tostring(state, 2), lua_strlen(state, 2));
		if (!name.hasSuffixIgnoreCase(".wbox"))
			name += ".wbox";
		// WalkBoxes::load only replaces the mesh after validating it. Keep
		// the property itself alive for any handles held by running scripts.
		auto &boxes = scheduler._scenes[scene].walkBoxes;
		Diagnostic error;
		if (!boxes.load(*scheduler._resources, name, error)) {
			Common::sprintf_s(message, "%s: %s", error.resource.c_str(), error.detail.c_str());
		} else if (!handle->string.equalsIgnoreCase(name)) {
			handle->string = name;
			scheduler.invalidatePaths(scene);
		}
	}
	return *message ? luaL_error(state, "%s", message) : 0;
}

void ScriptScheduler::invalidatePaths(uint scene) {
	for (auto &actor : _agentObjects) {
		if (actor.scene == scene && !actor.path.empty()) {
			actor.path.clear();
			++actor.pathRevision;
		}
	}
}

WalkBoxes &ScriptScheduler::sceneWalkBoxes(State *state, int scene) {
	const auto *handle = scene < 0 ? nullptr : walkBoxesHandle(scene);
	if (!handle)
		luaL_error(state, "Expected an active scene with walk boxes");
	return loadWalkBoxes(state, scene, *handle);
}

int ScriptScheduler::walkBoxesDisableTri(State *state) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2 || lua_type(state, 2) != LUA_TNUMBER)
		return luaL_error(state, "WalkBoxesDisableTri expects a scene and triangle index");
	const int scene = scheduler.activeSceneIndex(state);
	auto &boxes = scheduler.sceneWalkBoxes(state, scene);
	const double index = lua_tonumber(state, 2);
	if (!(index >= 0 && index < boxes.triangles().size()) || index != uint(index))
		return luaL_error(state, "Invalid walk triangle index");
	if (boxes.disableTriangle(uint(index)))
		scheduler.invalidatePaths(scene);
	return 0;
}

int ScriptScheduler::walkBoxesDisableAreaAroundAgent(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 2 ? scheduler.activeSceneIndex(state) : -1;
	auto &boxes = scheduler.sceneWalkBoxes(state, scene);
	lua_replace(state, 1);
	auto *actor = scheduler.argumentAgent(state);
	if (!actor || actor->scene != uint(scene) || !scheduler.loadProperties(*actor))
		return luaL_error(state, "Expected an agent in the walk scene");
	const auto &props = actor->properties.entries;
	const auto radius = props.find(Preferences::hash("Walk Radius", 11));
	float r = 0;
	if (radius != props.end()) {
		r = radius->_value.components[0];
		if (radius->_value.type != PropertyValue::kFloat || !(r >= 0 && r <= 1048576))
			return luaL_error(state, "Invalid walk radius");
	}
	AgentPose pose;
	bool resolved;
	{
		Diagnostic error;
		resolved = scheduler.worldPose(scene, actor->agent, pose, error);
	}
	if (!resolved)
		return luaL_error(state, "Cannot locate walk obstacle");
	SceneInlineVector center;
	center.x = pose.position.x();
	center.y = pose.position.y();
	center.z = pose.position.z();
	if (boxes.disableArea(center, r))
		scheduler.invalidatePaths(scene);
	return 0;
}

int ScriptScheduler::walkBoxesEnableAll(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 1 ? scheduler.activeSceneIndex(state) : -1;
	if (scheduler.sceneWalkBoxes(state, scene).enableAll())
		scheduler.invalidatePaths(scene);
	return 0;
}

int ScriptScheduler::walkBoxesGetClickPos(State *state) {
	auto &scheduler = owner(state);
	const int scene = lua_gettop(state) == 2 ? scheduler.activeSceneIndex(state, 2) : -1;
	const auto *handle = scene >= 0 && lua_istable(state, 1) ? propertyHandle(state, 1) : nullptr;
	const auto *object = handle ? scheduler.propertyOwner(handle) : nullptr;
	if (!object || object->scene != uint(scene) || handle->type != PropertyValue::kWalkBoxesHandle)
		return luaL_error(state, "WalkBoxesGetClickPos expects walk boxes and their active scene");
	auto &boxes = scheduler.loadWalkBoxes(state, scene, *handle);
	const auto &stack = scheduler._scenes[scene].cameraStack;
	AgentPose camera;
	double scale;
	if (stack.empty() || !scheduler.cameraProjection(scene, stack.back(), camera, scale))
		return luaL_error(state, "Missing walk scene camera");
	Math::Vector3d ray((.5 - scheduler._cursorX) * kScreenWidth / (kActiveHeight * scale),
	                   (.5 - scheduler._cursorY) / scale, 1);
	camera.rotation.transform(ray);
	SceneInlineVector origin, direction;
	origin.x = camera.position.x();
	origin.y = camera.position.y();
	origin.z = camera.position.z();
	direction.x = ray.x();
	direction.y = ray.y();
	direction.z = ray.z();
	WalkHit hit;
	if (!boxes.clickPosition(origin, direction, hit)) {
		lua_pushnil(state);
		return 1;
	}
	return pushPosition(state, hit.position.x, hit.position.y, hit.position.z);
}

int ScriptScheduler::pathAgentGetWalkBoxes(State *state) {
	auto &scheduler = owner(state);
	const auto *actor = lua_gettop(state) == 1 ? scheduler.argumentAgent(state) : nullptr;
	if (!actor)
		return luaL_error(state, "PathAgentGetWalkBoxes expects an active agent");
	auto *value = scheduler.walkBoxesHandle(actor->scene);
	if (!value)
		return luaL_error(state, "Missing scene walk boxes");
	scheduler.pushPropertyHandle(state, *value);
	return 1;
}

WalkBoxes &ScriptScheduler::loadWalkBoxes(State *state, uint scene, const PropertyValue &handle) {
	auto &boxes = _scenes[scene].walkBoxes;
	if (_resources && !handle.string.empty() && !boxes.filename().equalsIgnoreCase(handle.string)) {
		char message[256] = {};
		{
			Diagnostic error;
			if (!boxes.load(*_resources, handle.string, error))
				Common::sprintf_s(message, "%s: %s", error.resource.c_str(), error.detail.c_str());
		}
		if (*message)
			luaL_error(state, "%s", message);
	}
	if (!_resources || handle.string.empty())
		luaL_error(state, "Missing walk box resource");
	return boxes;
}

int ScriptScheduler::pathAgentTo(State *state) {
	return startPath(state, false);
}

int ScriptScheduler::pathAgentToAndWait(State *state) {
	return startPath(state, true);
}

int ScriptScheduler::startPath(State *state, bool wait) {
	auto &scheduler = owner(state);
	if (lua_gettop(state) != 2 || !lua_istable(state, 2) || (wait && !scheduler._active))
		return luaL_error(state, "Expected an actor and a path destination");
	const auto pos = readPosition(state, "destination");
	auto *actor = scheduler.positionAgent(state, kLocalSpace);
	const auto *handle = scheduler.walkBoxesHandle(actor->scene);
	if (!handle || !scheduler.loadProperties(*actor))
		return luaL_error(state, "Missing path properties");
	auto &boxes = scheduler.loadWalkBoxes(state, actor->scene, *handle);
	++actor->pathRevision;
	actor->path.clear();
	// The script checks the remaining distance on return. A disconnected
	// destination therefore leaves the actor where it was.
	if (!boxes.findPath(actor->localPosition, pos, actor->path) || actor->path.size() < 2) {
		actor->path.clear();
		return 0;
	}
	char message[256] = {};
	{
		Diagnostic error;
		if (!scheduler.startStride(*actor, error))
			Common::sprintf_s(message, "%s: %s", error.resource.c_str(), error.detail.c_str());
	}
	if (*message) {
		actor->path.clear();
		return luaL_error(state, "%s", message);
	}
	actor->nextPoint = 1;
	actor->pathSpeed = actor->cycle->speed;
	const auto &next = actor->path[1];
	faceDirection(*actor, next.x - actor->localPosition.x, next.z - actor->localPosition.z);
	if (!wait)
		return 0;
	scheduler._active->waitingPath = actor;
	scheduler._active->pathRevision = actor->pathRevision;
	return lua_yield(state, 0);
}

void ScriptScheduler::updatePaths(float delta) {
	for (auto &actor : _agentObjects) {
		if (actor.path.empty())
			continue;
		const auto &scene = _scenes[actor.scene];
		if (!scene.active) {
			actor.path.clear();
			continue;
		}
		auto &p = actor.localPosition;
		double remaining = double(delta) * scene.timeScale * actor.speedScale * actor.pathSpeed;
		while (remaining > 0 && actor.nextPoint < actor.path.size()) {
			const auto &next = actor.path[actor.nextPoint];
			const double x = next.x - p.x, y = next.y - p.y, z = next.z - p.z;
			const double length = sqrt(x * x + y * y + z * z);
			faceDirection(actor, x, z);
			actor.distance += MIN(remaining, length);
			if (remaining < length) {
				p.x += x * remaining / length;
				p.y += y * remaining / length;
				p.z += z * remaining / length;
				break;
			}
			p = next;
			remaining -= length;
			++actor.nextPoint;
		}
		if (actor.nextPoint >= actor.path.size())
			actor.path.clear();
	}
}

int ScriptScheduler::walkBoxesPosOnWalkBoxes(State *state) {
	const int count = lua_gettop(state);
	if ((count != 3 && count != 4) || !lua_istable(state, 1) ||
	    lua_type(state, 2) != LUA_TNUMBER || lua_tonumber(state, 2) != 0 || !lua_istable(state, 3) ||
	    (count == 4 && (lua_type(state, 4) != LUA_TNUMBER || lua_tonumber(state, 4) != 1)))
		return luaL_error(state, "Unsupported walk box projection");
	auto &scheduler = owner(state);
	auto p = readPosition(state, "walk position", 1);
	// Repeated projections onto a flat floor can leave a subnormal
	// component in an otherwise valid position. Keep the mesh reader
	// strict and round only the script's runtime coordinates to zero.
	for (float *axis : {&p.x, &p.y, &p.z}) {
		if (fabsf(*axis) < FLT_MIN)
			*axis = 0;
	}
	const auto *handle = propertyHandle(state, 3);
	const auto *object = handle ? scheduler.propertyOwner(handle) : nullptr;
	if (!object || handle->type != PropertyValue::kWalkBoxesHandle || handle->string.empty() || !scheduler._resources)
		return luaL_error(state, "Invalid walk box handle");
	auto &boxes = scheduler.loadWalkBoxes(state, object->scene, *handle);
	WalkHit hit;
	if (!boxes.nearestPoint(p, hit))
		return luaL_error(state, "Cannot project position onto walk boxes");
	return pushPosition(state, hit.position.x, hit.position.y, hit.position.z);
}

} // End of namespace Telltale
