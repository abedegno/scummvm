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

#include "telltale/agent_pose.h"
#include "telltale/script_scheduler.h"

#include <float.h>

namespace Telltale {
namespace {

bool validVector(const Math::Vector3d &v) {
	return v.x() >= -FLT_MAX && v.x() <= FLT_MAX &&
	       v.y() >= -FLT_MAX && v.y() <= FLT_MAX &&
	       v.z() >= -FLT_MAX && v.z() <= FLT_MAX;
}

bool failPose(Diagnostic &error, const Common::String &agent, const char *detail) {
	error.code = "agent_pose";
	error.resource = agent;
	error.detail = detail;
	return false;
}

} // End of anonymous namespace

ScriptScheduler::AgentSlot &ScriptScheduler::agentSlot(uint scene, uint agent) const {
	auto &slots = _scenes[scene].agentSlots;
	if (slots.size() <= agent)
		slots.resize(_scenes[scene].definition.agents.size());
	return slots[agent];
}

const ScriptScheduler::AgentObject *ScriptScheduler::existingAgent(uint scene, uint agent) const {
	if (scene >= _scenes.size())
		return nullptr;
	const auto &slots = _scenes[scene].agentSlots;
	return agent < slots.size() ? slots[agent].object : nullptr;
}

static bool authoredParent(const ScriptScheduler::SceneRegistration &scene, uint agent,
                           const SceneInlineTransform &transform, int &result) {
	if (transform.parentName.empty()) {
		result = -1;
		return !transform.symbol;
	}
	const auto &agents = scene.definition.agents;
	for (uint i = 0; i < agents.size(); ++i) {
		if (agents[i].name.equalsIgnoreCase(transform.parentName)) {
			result = (int)i;
			return i != agent;
		}
	}
	// World scenes can retain the name of a parent omitted from the
	// installed scene. The actor's own transform then places it in world space.
	result = -1;
	return scene.world;
}

bool ScriptScheduler::parentIndex(uint scene, uint agent, const SceneInlineTransform &transform, int &result) const {
	const auto *object = existingAgent(scene, agent);
	if (object && (object->detached || object->attachedParent >= 0)) {
		result = object->attachedParent;
		return true;
	}
	return authoredParent(_scenes[scene], agent, transform, result);
}

bool ScriptScheduler::worldPose(uint scene, uint agent, AgentPose &result, Diagnostic &error, const PoseSource *motion) const {
	return resolvePose(scene, agent, -1, result, error, motion);
}

bool ScriptScheduler::hudTextPose(uint scene, uint agent, AgentPose &result, Diagnostic &error) const {
	return resolvePose(scene, agent, -1, result, error, nullptr, true);
}

bool ScriptScheduler::resolvePose(uint scene, uint agent, int forbidden, AgentPose &result, Diagnostic &error,
	                              const PoseSource *motion, bool allowMissingOuterParent) const {
	error.clear();
	if (scene >= _scenes.size() || !_scenes[scene].active)
		return failPose(error, "", "Expected active scene");
	const auto &agents = _scenes[scene].definition.agents;
	if (agent >= agents.size())
		return failPose(error, "", "Unknown agent");

	AgentPose pose;
	pose.position.set(0, 0, 0);
	int cursor = (int)agent;
	for (uint depth = 0; cursor >= 0; ++depth) {
		if ((uint)cursor >= agents.size() || cursor == forbidden || depth >= MIN(agents.size(), 256u))
			return failPose(error, agents[agent].name, "Invalid, cyclic or overlong parent chain");
		const SceneAgent &record = agents[cursor];
		auto &slot = agentSlot(scene, cursor);
		bool validParent = true, external = false;
		if (!slot.parsed) {
			SceneInlineTransform transform;
			if (!SceneInlineReader::parse(record, transform, error)) {
				error.resource = record.name;
				return false;
			}
			slot.position = transform.position;
			slot.rotation = transform.quaternion;
			validParent = authoredParent(_scenes[scene], cursor, transform, slot.parent);
			// A missing parent can be created by a later AgentCreate.
			external = slot.parent < 0 && !transform.parentName.empty();
			slot.parsed = validParent && !external;
		}
		const AgentObject *object = slot.object;
		const auto &v = object && object->hasPosition ? object->localPosition : slot.position;
		const auto &q = object && object->hasPosition ? object->localRotation : slot.rotation;
		const float norm = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
		if (!(norm >= 0.99f && norm <= 1.01f))
			return failPose(error, record.name, "Invalid agent rotation");

		AgentPose local;
		local.position.set(v.x, v.y, v.z);
		local.rotation = Math::Quaternion(q.x, q.y, q.z, q.w).normalize();
		if (motion)
			motion->local(cursor, local);
		local.rotation.transform(pose.position);
		pose.position += local.position;
		pose.rotation = local.rotation * pose.rotation;
		if (!validVector(pose.position))
			return failPose(error, record.name, "World position overflow");
		int parent = -1;
		uint64 symbol = 0;
		if (!motion || !motion->attachment(cursor, parent, symbol)) {
			if (object && (object->detached || object->attachedParent >= 0)) {
				parent = object->attachedParent;
				symbol = object->attachedJoint;
			} else if (!validParent) {
				if (allowMissingOuterParent && external) {
					parent = -1;
				} else {
					failPose(error, record.name, "Unresolved parent name or Symbol");
					if (external)
						error.code = "agent_pose.external_parent";
					return false;
				}
			} else {
				parent = slot.parent;
				symbol = record.attachmentJoint;
			}
		}
		cursor = parent;
		if (motion && symbol && cursor >= 0) {
			AgentPose joint;
			if ((uint)cursor >= agents.size() || !motion->joint(cursor, symbol, joint))
				return failPose(error, record.name, "Missing sampled attachment joint");
			joint.rotation.transform(pose.position);
			pose.position += joint.position;
			pose.rotation = joint.rotation * pose.rotation;
		}
	}
	pose.rotation.normalize();
	result = pose;
	return true;
}

bool ScriptScheduler::attach(AgentObject &child, const AgentObject &parent, bool keepWorld) {
	if (child.scene != parent.scene || child.agent == parent.agent)
		return false;

	AgentPose target, source;
	Diagnostic error;
	// A parent can never be in the child's subtree. Check even when retaining local space.
	if (!resolvePose(parent.scene, parent.agent, child.agent, target, error))
		return false;
	if (keepWorld) {
		if (!worldPose(child.scene, child.agent, source, error))
			return false;
		const Math::Quaternion inverse = target.rotation.inverse();
		Math::Vector3d delta = source.position - target.position;
		inverse.transform(delta);
		if (!validVector(delta))
			return false;
		const Math::Quaternion local = inverse * source.rotation;
		child.localPosition.x = delta.x();
		child.localPosition.y = delta.y();
		child.localPosition.z = delta.z();
		child.localRotation.x = local.x();
		child.localRotation.y = local.y();
		child.localRotation.z = local.z();
		child.localRotation.w = local.w();
	}
	child.blockingDialog = 0;
	child.detached = false;
	child.attachedParent = parent.agent;
	child.attachedJoint = 0;
	child.parented = true;
	return true;
}

bool ScriptScheduler::detach(AgentObject &object) {
	Diagnostic error;
	AgentPose pose;
	if (!worldPose(object.scene, object.agent, pose, error))
		return false;
	object.localPosition.x = pose.position.x();
	object.localPosition.y = pose.position.y();
	object.localPosition.z = pose.position.z();
	object.localRotation.x = pose.rotation.x();
	object.localRotation.y = pose.rotation.y();
	object.localRotation.z = pose.rotation.z();
	object.localRotation.w = pose.rotation.w();
	object.blockingDialog = 0;
	object.attachedParent = -1;
	object.attachedJoint = 0;
	object.detached = true;
	object.parented = false;
	return true;
}

bool ScriptScheduler::rotation(AgentObject &object, bool world, bool write, SceneInlineVector &euler) {
	Math::Quaternion parent;
	if (world && object.parented) {
		Diagnostic error;
		SceneInlineTransform transform;
		int index = -1;
		AgentPose pose;
		if (!SceneInlineReader::parse(_scenes[object.scene].definition.agents[object.agent], transform, error) ||
				!parentIndex(object.scene, object.agent, transform, index))
			return false;
		if (index >= 0) {
			if (!worldPose(object.scene, index, pose, error))
				return false;
			parent = pose.rotation;
		}
	}

	// The original setter composes ZYX in degrees. Its getter decomposes
	// YZX, so a compound rotation need not read back as the same angles.
	auto &local = object.localRotation;
	if (write) {
		Math::Quaternion rotation = parent.inverse() * Math::Quaternion::fromEuler(euler.z, euler.y, euler.x, Math::EO_ZYX);
		rotation.normalize();
		local.x = rotation.x();
		local.y = rotation.y();
		local.z = rotation.z();
		local.w = rotation.w();
	} else {
		Math::Quaternion rotation = parent * Math::Quaternion(local.x, local.y, local.z, local.w);
		rotation.normalize();
		Math::Angle x, y, z;
		rotation.getEuler(&y, &z, &x, Math::EO_YZX);
		euler.x = x.getDegrees();
		euler.y = y.getDegrees();
		euler.z = z.getDegrees();
	}
	return true;
}

} // End of namespace Telltale
