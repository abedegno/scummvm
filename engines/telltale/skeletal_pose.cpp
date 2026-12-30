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


#include "telltale/skeletal_pose.h"
#include "telltale/preferences.h"

namespace Telltale {
namespace {

const uint kMaxVertices = 65536;
const uint kMaxJoints = 256;
const uint kMaxGroups = 32;

bool fail(Diagnostic &error, const char *detail) {
	error.code = "skeletal_pose";
	error.detail = detail;
	return false;
}

bool number(float value, float limit) {
	// Check binary32 exponents before arithmetic, including under fast-math.
	uint32 raw;
	memcpy(&raw, &value, sizeof(raw));
	const volatile uint32 magnitude = raw & 0x7fffffff;
	return (!magnitude || magnitude >= 0x00800000) && magnitude < 0x7f800000 && fabsf(value) <= limit;
}

bool validVertex(const WorldVertex &v) {
	if (!number(v.x, 1024) || !number(v.y, 1024) || !number(v.z, 1024) ||
	    !number(v.nx, 2) || !number(v.ny, 2) || !number(v.nz, 2) ||
	    !number(v.u, 128) || !number(v.v, 128) || !number(v.u1, 128) || !number(v.v1, 128) ||
	    !number(v.alpha, 1) || v.alpha < 0)
		return false;
	const float squared = v.nx * v.nx + v.ny * v.ny + v.nz * v.nz;
	float sum = 0;
	for (float w : v.weights) {
		if (!number(w, 1) || w < 0)
			return false;
		sum += w;
	}
	return fabsf(squared - 1) <= 0.002f && fabsf(sum - 1) <= 0.00001f;
}

bool validMesh(const WorldMesh &mesh) {
	if (mesh.vertices.size() < 3 || mesh.vertices.size() > kMaxVertices ||
	    mesh.indices.size() > 3 * 65536 || mesh.batches.size() > 256 ||
	    mesh.palettes.empty() || mesh.palettes.size() > mesh.batches.size())
		return false;
	for (const auto &palette : mesh.palettes) {
		if (palette.empty() || palette.size() > 18)
			return false;
		for (uint i = 0; i < palette.size(); ++i) {
			if (!palette[i])
				return false;
			for (uint j = 0; j < i; ++j)
				if (palette[i] == palette[j])
					return false;
		}
	}
	for (const auto &v : mesh.vertices)
		if (!validVertex(v))
			return false;

	Common::Array<byte> used(mesh.vertices.size(), 0);
	uint index = 0;
	for (const auto &batch : mesh.batches) {
		if (batch.startIndex != index || batch.palette >= mesh.palettes.size() ||
		    !batch.triangleCount || batch.triangleCount > (mesh.indices.size() - index) / 3)
			return false;
		uint lo = mesh.vertices.size(), hi = 0;
		const uint end = index + 3 * batch.triangleCount;
		bool distinct = false;
		for (; index < end; ++index) {
			const uint id = mesh.indices[index];
			if (index % 3 == 0)
				distinct |= id != mesh.indices[index + 1] && id != mesh.indices[index + 2] &&
				            mesh.indices[index + 1] != mesh.indices[index + 2];
			if (id >= mesh.vertices.size())
				return false;
			for (byte slot : mesh.vertices[id].joints)
				if (slot >= mesh.palettes[batch.palette].size())
					return false;
			used[id] = 1;
			lo = MIN(lo, id);
			hi = MAX(hi, id);
		}
		if (!distinct || lo != batch.minVertex || hi != batch.maxVertex)
			return false;
	}
	for (byte flag : used)
		if (!flag)
			return false;
	return index == mesh.indices.size();
}

bool sameJoints(const WorldVertex &v, const Common::Array<uint64> &a, const Common::Array<uint64> &b) {
	for (uint i = 0; i < 3; ++i)
		if (v.weights[i] && a[v.joints[i]] != b[v.joints[i]])
			return false;
	return true;
}

} // End of anonymous namespace

bool SkeletalPose::splitPalettes(WorldMesh &mesh, Diagnostic &error) {
	error.clear();
	if (!validMesh(mesh))
		return fail(error, "Invalid skinned mesh");

	struct Use {
		int palette = -1;
		int next = -1;
	};
	Common::Array<Use> uses(mesh.vertices.size());
	Common::Array<WorldVertex> vertices = mesh.vertices;
	Common::Array<uint16> indices = mesh.indices;
	for (const auto &batch : mesh.batches) {
		const uint end = batch.startIndex + 3 * batch.triangleCount;
		for (uint i = batch.startIndex; i < end; ++i) {
			uint id = indices[i];
			const WorldVertex &vertex = mesh.vertices[id];
			// Follow the copies of this vertex. Zero weights don't require a split.
			while (uses[id].palette >= 0 && uses[id].palette != (int)batch.palette &&
			       !sameJoints(vertex, mesh.palettes[uses[id].palette], mesh.palettes[batch.palette])) {
				if (uses[id].next < 0) {
					if (vertices.size() >= kMaxVertices)
						return fail(error, "Palette split exceeds the mesh index range");
					uses[id].next = vertices.size();
					vertices.push_back(vertex);
					uses.emplace_back();
				}
				id = uses[id].next;
			}
			uses[id].palette = batch.palette;
			indices[i] = id;
		}
	}
	if (vertices.size() != mesh.vertices.size()) {
		mesh.vertices = Common::move(vertices);
		mesh.indices = Common::move(indices);
		for (auto &batch : mesh.batches) {
			batch.minVertex = mesh.vertices.size();
			batch.maxVertex = 0;
			const uint end = batch.startIndex + 3 * batch.triangleCount;
			for (uint i = batch.startIndex; i < end; ++i) {
				const uint32 id = mesh.indices[i];
				batch.minVertex = MIN(batch.minVertex, id);
				batch.maxVertex = MAX(batch.maxVertex, id);
			}
		}
	}
	return true;
}

int SkeletalPose::findJoint(uint64 id) const {
	for (uint i = 0; i < _bones.size(); ++i)
		if (_bones[i].id == id)
			return i;
	return -1;
}

bool SkeletalPose::load(const ResourceStore &store, const Common::String &skeletonFile, const WorldMesh &mesh, Diagnostic &error) {
	SkeletalPose pose;
	if (!pose.load(store, skeletonFile, error) || !pose.bindMesh(mesh, error))
		return false;
	*this = Common::move(pose);
	return true;
}

bool SkeletalPose::load(const ResourceStore &store, const Common::String &skeletonFile, Diagnostic &error) {
	error.clear();
	if (skeletonFile.size() <= 4 || !Internal::isAsciiResourceName(skeletonFile) || !skeletonFile.hasSuffixIgnoreCase(".skl"))
		return fail(error, "Invalid skeleton name");
	ByteBuffer data;
	Common::String archive;
	Skeleton skeleton;
	SkeletalPose pose;
	if (!store.read(Common::Path(skeletonFile), data, archive, error, 256 * 1024) ||
	    !SkeletonReader::parse(data, skeleton, error) || !pose.buildSkeleton(skeleton, error)) {
		error.resource = skeletonFile;
		return false;
	}
	*this = Common::move(pose);
	return true;
}

bool SkeletalPose::bind(const Skeleton &skeleton, const WorldMesh &mesh, Diagnostic &error) {
	error.clear();
	SkeletalPose pose;
	if (!pose.buildSkeleton(skeleton, error) || !pose.bindMesh(mesh, error))
		return false;
	*this = Common::move(pose);
	return true;
}

bool SkeletalPose::buildSkeleton(const Skeleton &skeleton, Diagnostic &error) {
	if (skeleton.joints.empty() || skeleton.joints.size() > kMaxJoints)
		return fail(error, "Invalid skeleton size");
	_bones.reserve(skeleton.joints.size());
	for (const auto &joint : skeleton.joints) {
		const int parent = joint.parentIndex;
		if (!joint.name || findJoint(joint.name) >= 0 ||
		    (_bones.empty() ? parent != -1 || joint.parent != 0x7dc5f26128ec8012ULL :
		     (uint)parent >= _bones.size() || _bones[parent].id != joint.parent))
			return fail(error, "Invalid skeleton hierarchy");

		if (joint.groups.size() > kMaxGroups)
			return fail(error, "Too many joint groups");
		for (uint i = 0; i < joint.groups.size(); ++i) {
			const auto &g = joint.groups[i];
			if (g.name.empty() || g.name.size() > 255 || !number(g.weight, 1) || g.weight < 0)
				return fail(error, "Invalid joint group");
			for (uint j = 0; j < i; ++j)
				if (g.name.equalsIgnoreCase(joint.groups[j].name))
					return fail(error, "Duplicate joint group");
		}

		const float *c = joint.components;
		for (float value : joint.components)
			if (!number(value, 1024))
				return fail(error, "Invalid skeleton component");
		for (uint i = 7; i < 14; ++i)
			if (c[i] != (i == 10 ? 1 : 0))
				return fail(error, "Unsupported secondary joint transform");

		Bone bone;
		bone.id = joint.name;
		bone.parent = parent;
		bone.groups = joint.groups;
		bone.rest.position.set(c[0], c[1], c[2]);
		bone.rest.rotation.set(c[3], c[4], c[5], c[6]);
		if (fabsf(bone.rest.rotation.dotProduct(bone.rest.rotation) - 1) > 0.0001f)
			return fail(error, "Invalid rest rotation");
		bone.rest.rotation.normalize();

		// Tracks store offsets relative to the bone length before per-axis scaling.
		double lengthSquared = 0;
		for (uint i = 0; i < 3; ++i) {
			const float scale = c[20 + i];
			if (scale <= 0 || c[14 + i] <= 0 || c[17 + i] <= 0 ||
			    fabs((double)c[14 + i] * c[17 + i] - scale) > 0.000001 * scale)
				return fail(error, "Invalid joint scale");
			const double axis = (double)c[i] / scale;
			lengthSquared += axis * axis;
		}
		const double length = sqrt(lengthSquared);
		for (uint i = 0; i < 3; ++i) {
			const double scale = length * c[20 + i];
			if (scale > 1024)
				return fail(error, "Bone length outside skeleton profile");
			bone.scale.setValue(i, (float)scale);
		}
		bone.local = bone.rest;
		_bones.push_back(Common::move(bone));
	}

	if (!finish(error))
		return false;
	for (auto &bone : _bones)
		bone.bind = bone.global;
	return true;
}

bool SkeletalPose::bindMesh(const WorldMesh &mesh, Diagnostic &error) {
	if (!validMesh(mesh))
		return fail(error, "Invalid skinned mesh");
	Common::Array<Common::Array<byte> > palettes(mesh.palettes.size());
	for (uint i = 0; i < mesh.palettes.size(); ++i) {
		for (uint64 id : mesh.palettes[i]) {
			const int jointIndex = findJoint(id);
			if (jointIndex < 0)
				return fail(error, "Mesh palette references an unknown joint");
			palettes[i].push_back(jointIndex);
		}
	}
	Common::Array<byte> used(mesh.vertices.size(), 0);
	_bindings.resize(mesh.vertices.size());
	for (const auto &batch : mesh.batches) {
		const auto &palette = palettes[batch.palette];
		const uint end = batch.startIndex + 3 * batch.triangleCount;
		for (uint i = batch.startIndex; i < end; ++i) {
			const uint id = mesh.indices[i];
			const WorldVertex &v = mesh.vertices[id];
			Binding &binding = _bindings[id];
			for (uint k = 0; k < 3; ++k) {
				const byte index = palette[v.joints[k]];
				if (used[id] && v.weights[k] && binding.joints[k] != index)
					return fail(error, "Shared vertex needs a palette split");
				binding.joints[k] = index;
			}
			used[id] = 1;
		}
	}
	_meshName = mesh.filename;
	return true;
}

void SkeletalPose::reset() {
	for (auto &bone : _bones) {
		bone.local = bone.rest;
		bone.global = bone.bind;
	}
	_ready = !_bones.empty();
}

bool SkeletalPose::finish(Diagnostic &error) {
	error.clear();
	if (_bones.empty())
		return fail(error, "No skeleton bound");
	for (auto &bone : _bones) {
		bone.global = bone.local;
		if (bone.parent >= 0) {
			const AgentPose &parent = _bones[bone.parent].global;
			parent.rotation.transform(bone.global.position);
			bone.global.position += parent.position;
			bone.global.rotation = parent.rotation * bone.local.rotation;
			bone.global.rotation.normalize();
		}
	}
	_ready = true;
	return true;
}

bool SkeletalPose::lookAt(const Common::String &sourceJoint, const Math::Vector3d &target,
                          const Common::Array<float> &parameters, float contribution, Diagnostic &error) {
	error.clear();
	if (!_ready || !number(contribution, 1) || contribution < 0 || sourceJoint.size() > 255 ||
	    (!sourceJoint.empty() && !Internal::isAsciiResourceName(sourceJoint)) ||
	    !number(target.x(), 1048576) || !number(target.y(), 1048576) || !number(target.z(), 1048576))
		return fail(error, "Invalid look-at pose or target");

	// module_procedual_look_at stores yaw and elevation (max, min),
	// followed by the two angular offsets. All values are in degrees.
	static const float defaults[] = {30, -30, 35, -20, 0, 0};
	if (!parameters.empty() && parameters.size() != ARRAYSIZE(defaults))
		return fail(error, "Invalid look-at parameter count");
	for (float value : parameters)
		if (!number(value, 180))
			return fail(error, "Invalid look-at angle");
	const float *p = parameters.empty() ? defaults : parameters.data();
	if (p[0] < p[1] || p[2] < p[3] || p[2] < -90 || p[3] > 90)
		return fail(error, "Invalid look-at limits");

	const bool head = sourceJoint.empty() || sourceJoint.equalsIgnoreCase("head");
	if (!contribution || (!head && !sourceJoint.hasSuffixIgnoreCase("_eye_L") && !sourceJoint.hasSuffixIgnoreCase("_eye_R")))
		return true;
	const int index = findJoint(head ? Preferences::hash("head", 4) : Preferences::hash(sourceJoint.c_str(), sourceJoint.size()));
	if (index < 0)
		return true;

	// Measure from the neutral forward (+Z) in the animated parent's
	// frame. Measuring from the last aim would accumulate past a limit.
	Bone &bone = _bones[index];
	Math::Vector3d delta = target - bone.global.position;
	const float distance = delta.getMagnitude();
	if (distance <= 0.000001f)
		return true;
	if (bone.parent >= 0)
		_bones[bone.parent].global.rotation.inverse().transform(delta);
	bone.rest.rotation.inverse().transform(delta);
	const float horizontal = sqrtf(delta.x() * delta.x() + delta.z() * delta.z());
	Math::Angle yaw;
	if (horizontal > 0.000001f * distance)
		yaw = Math::Angle::arcTangent2(delta.x(), delta.z());
	yaw += p[4];
	yaw.clampDegrees(p[1], p[0]);
	const float elevation = CLIP(Math::Angle::arcTangent2(delta.y(), horizontal).getDegrees() + p[5],
	                             MAX(p[3], -90.0f), MIN(p[2], 90.0f));
	const Math::Quaternion aim = bone.rest.rotation * Math::Quaternion::yAxis(yaw) * Math::Quaternion::xAxis(-elevation);
	bone.local.rotation = bone.local.rotation.slerpQuat(aim, contribution).normalize();
	return finish(error);
}

bool SkeletalPose::joint(uint64 id, AgentPose &out) const {
	const int index = findJoint(id);
	if (!_ready || index < 0)
		return false;
	out = _bones[index].global;
	return true;
}

float SkeletalPose::Bone::weight(const Common::Array<CinematicWeight> &weights) const {
	// A negative weight cancels membership in an overlapping group.
	float mask = weights.empty() ? 1 : 0;
	for (const auto &w : weights)
		for (const auto &g : groups)
			if (w.name.equalsIgnoreCase(g.name))
				mask += w.value * g.weight;
	return CLIP(mask, 0.0f, 1.0f);
}

float SkeletalPose::jointWeight(uint64 id, const Common::Array<CinematicWeight> &weights) const {
	const int index = findJoint(id);
	return index >= 0 ? _bones[index].weight(weights) : 0;
}

bool SkeletalPose::apply(const Common::Array<AnimationPose> &poses, float contribution,
                         const Common::Array<CinematicWeight> &weights, Diagnostic &error, LayerBinding binding) {
	error.clear();
	if (_bones.empty() || poses.empty() || poses.size() > 512 || weights.size() > kMaxGroups ||
	    !number(contribution, 1) || contribution < 0)
		return fail(error, "Invalid animation layer");

	for (uint i = 0; i < weights.size(); ++i) {
		const auto &w = weights[i];
		if (w.name.empty() || w.name.size() > 255 || !number(w.value, 100))
			return fail(error, "Invalid animation group weight");
		for (uint j = 0; j < i; ++j)
			if (w.name.equalsIgnoreCase(weights[j].name))
				return fail(error, "Duplicate animation group");
	}

	// A full-body clip can drive a partial skeleton. Validate the entire
	// layer before updating any of the shared joints.
	Common::Array<int> indices;
	indices.reserve(poses.size());
	bool matched = false;
	for (uint i = 0; i < poses.size(); ++i) {
		const auto &v = poses[i].position;
		const auto &q = poses[i].rotation;
		if (!poses[i].joint || !number(v.x, 1024) || !number(v.y, 1024) || !number(v.z, 1024) ||
		    !number(q.x, 2) || !number(q.y, 2) || !number(q.z, 2) || !number(q.w, 2) ||
		    fabsf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1) > 0.0001f)
			return fail(error, "Invalid animation transform");
		for (uint j = 0; j < i; ++j)
			if (poses[i].joint == poses[j].joint)
				return fail(error, "Duplicate animation joint");
		const int index = findJoint(poses[i].joint);
		indices.push_back(index);
		matched |= index >= 0;
	}
	if (!matched && binding == kRequireMatch)
		return fail(error, "Animation does not target this skeleton");

	for (uint i = 0; i < poses.size(); ++i) {
		if (indices[i] < 0)
			continue;
		Bone &bone = _bones[indices[i]];
		const float u = contribution * bone.weight(weights);
		if (!u)
			continue;
		const auto &v = poses[i].position;
		const auto &q = poses[i].rotation;
		const Math::Vector3d offset(v.x * bone.scale.x(), v.y * bone.scale.y(), v.z * bone.scale.z());
		Math::Quaternion rotation(q.x, q.y, q.z, q.w);
		rotation.normalize();
		if (u == 1) {
			bone.local.position = offset;
			bone.local.rotation = rotation;
		} else {
			bone.local.position += (offset - bone.local.position) * u;
			bone.local.rotation = bone.local.rotation.slerpQuat(rotation, u).normalize();
		}
		_ready = false;
	}
	return true;
}

bool SkeletalPose::skin(const WorldMesh &mesh, Common::Array<WorldVertex> &out, Diagnostic &error) const {
	error.clear();
	if (!_ready || mesh.filename != _meshName || mesh.vertices.size() != _bindings.size() || !validMesh(mesh))
		return fail(error, "Expected a finished pose and its skinned mesh");
	for (const auto &batch : mesh.batches) {
		const auto &palette = mesh.palettes[batch.palette];
		const uint end = batch.startIndex + 3 * batch.triangleCount;
		for (uint i = batch.startIndex; i < end; ++i) {
			const uint id = mesh.indices[i];
			const WorldVertex &v = mesh.vertices[id];
			for (uint k = 0; k < 3; ++k)
				if (v.weights[k] && _bones[_bindings[id].joints[k]].id != palette[v.joints[k]])
					return fail(error, "Mesh palette changed since binding");
		}
	}

	// A vertex is stored in actor space. Move it into each joint's bind
	// space and then out through the current joint transform.
	Common::Array<AgentPose> transforms;
	transforms.reserve(_bones.size());
	for (const auto &bone : _bones) {
		AgentPose pose;
		pose.rotation = bone.global.rotation * bone.bind.rotation.inverse();
		pose.rotation.normalize();
		pose.position = bone.bind.position;
		pose.rotation.transform(pose.position);
		pose.position = bone.global.position - pose.position;
		transforms.push_back(pose);
	}

	Common::Array<WorldVertex> vertices = mesh.vertices;
	for (uint i = 0; i < vertices.size(); ++i) {
		WorldVertex &v = vertices[i];
		Math::Vector3d position(0, 0, 0), normal(0, 0, 0);
		for (uint k = 0; k < 3; ++k) {
			if (!v.weights[k])
				continue;
			const AgentPose &t = transforms[_bindings[i].joints[k]];
			Math::Vector3d p(v.x, v.y, v.z), n(v.nx, v.ny, v.nz);
			t.rotation.transform(p);
			t.rotation.transform(n);
			position += (p + t.position) * v.weights[k];
			normal += n * v.weights[k];
		}
		const float length = normal.getMagnitude();
		if (length <= 0.000001f)
			return fail(error, "Degenerate skinned normal");
		v.x = position.x();
		v.y = position.y();
		v.z = position.z();
		v.nx = normal.x() / length;
		v.ny = normal.y() / length;
		v.nz = normal.z() / length;
	}
	out = Common::move(vertices);
	return true;
}

} // End of namespace Telltale
