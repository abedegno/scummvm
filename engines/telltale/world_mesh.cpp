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

#include "common/bitstream.h"
#include "common/endian.h"
#include "telltale/world_mesh.h"

namespace Telltale {
namespace {

const uint32 kMaxBytes = 1024 * 1024;
const uint32 kMaxVertices = 65536;
const uint32 kMaxTriangles = 65536;
const uint32 kMaxBatches = 256;
const uint64 kSimpleShader = 0x617129efbe97b7a7ULL;

enum Attribute {
	kPosition = 1,
	kDirection = 2,
	kTexCoord = 3,
	kWeights = 4,
	kBoneIndices = 5,
	kAlpha = 6
};

bool fail(Diagnostic &error, const char *detail) {
	error.code = "world_mesh_format";
	error.detail = detail;
	return false;
}

bool validName(const Common::String &name, const char *suffix) {
	const uint n = strlen(suffix);
	if (name.size() <= n || name.size() > 255 || !Internal::isAsciiResourceName(name))
		return false;
	for (char c : name)
		if (c < ' ' || c == 127)
			return false;
	return !n || (name.hasSuffixIgnoreCase(suffix) && Internal::isFlatResourceName(name.substr(0, name.size() - n)));
}

// Inspect binary32 before conversion to handle fast math and flush-to-zero modes.
bool component(uint32 bits, float &value, float limit, bool nonNegative = false) {
	const uint32 magnitude = bits & 0x7fffffffU;
	if (magnitude >= 0x7f800000U || (magnitude && magnitude < 0x00800000U) || (nonNegative && bits > 0x80000000U))
		return false;
	memcpy(&value, &bits, sizeof(bits));
	return value >= -limit && value <= limit;
}

class Cursor {
public:
	explicit Cursor(const ByteBuffer &bytes) : _next(bytes.data()), _remaining(bytes.size()) {}

	bool done() const { return !_remaining; }

	const byte *take(uint32 n) {
		if (!n || n > _remaining)
			return nullptr;
		const byte *data = _next;
		_next += n;
		_remaining -= n;
		return data;
	}

	bool read(uint32 &value) {
		const byte *p = take(4);
		if (!p)
			return false;
		value = READ_LE_UINT32(p);
		return true;
	}

	bool word(uint32 value) {
		uint32 n;
		return read(n) && n == value;
	}

	bool number(float &value, float limit, bool nonNegative = false) {
		uint32 bits;
		return read(bits) && component(bits, value, limit, nonNegative);
	}

	bool tag(const char *value) {
		const uint n = strlen(value);
		const byte *p = take(n);
		return p && !memcmp(p, value, n);
	}

	bool flag(bool *value = nullptr) {
		const byte *p = take(1);
		if (!p || (*p != '0' && *p != '1'))
			return false;
		if (value)
			*value = *p == '1';
		return true;
	}

	bool name(Common::String &name, const char *suffix, bool optional = false) {
		uint32 size;
		if (!read(size) || size > 255)
			return false;
		if (!size)
			return optional;
		const byte *p = take(size);
		if (!p || memchr(p, 0, size))
			return false;
		name = Common::String((const char *)p, size);
		return validName(name, suffix);
	}

private:
	const byte *_next;
	uint32 _remaining;
};

bool descriptors(Cursor &c, bool &skin) {
	static const struct { uint64 type; uint32 version; } types[] = {
		{0x98a19836cf4ccb7dULL, 0x97f682b5}, {0x75d9082d642e1791ULL, 0xc81466fd},
		{0xef63f3fbae7b5be9ULL, 0x7c65441e}, {0x004f023463d89fb0ULL, 0x8472f3d3},
		{0x852a87571e57ccf8ULL, 0x3fb74dcb}, {0xc16762f7763d62abULL, 0xbda12e25},
		{0x7bbca244e61f1a07ULL, 0x6dfc6c4c}, {0x920de72bc933501cULL, 0xf05f0ae2},
		{0x84283cb979d71641ULL, 0x1d4adba7}, {0x5d530fd1e2eaebf0ULL, 0x1408609d},
		{0x3223b5b39079800dULL, 0x8724fb14}
	};
	uint32 count;
	if (!c.tag("ERTM") || !c.read(count) || (count != 10 && count != 11))
		return false;
	skin = count == 11;
	for (uint i = 0; i < ARRAYSIZE(types); ++i) {
		if (!skin && i == 7)
			continue;
		const byte *p = c.take(12);
		if (!p || READ_LE_UINT64(p) != types[i].type || READ_LE_UINT32(p + 8) != types[i].version)
			return false;
	}
	return true;
}

struct Bounds {
	float box[6], sphere[4];

	bool readBox(Cursor &c) {
		for (uint i = 0; i < 6; ++i)
			if (!c.number(box[i], 1024) || (i >= 3 && box[i] < box[i - 3]))
				return false;
		return true;
	}
};

bool readMaterial(Cursor &c, WorldBatch &batch, bool alternate) {
	for (uint i = 0; i < 7; ++i)
		if (!c.name(batch.textures[i], ".d3dtx", i != 0))
			return false;
	float v;
	if (!c.tag("1") || !c.word(0) || !c.word(3 * batch.triangleCount) ||
	    !c.flag(&batch.twoSided) || !c.flag() || !c.number(v, 16) || !c.tag("0") ||
	    !c.name(batch.textures[7], ".d3dtx", true))
		return false;

	// Two color blocks followed by the mode and one of two shader layouts.
	for (uint i = 0; i < 9; ++i)
		if (!c.number(v, 1, true))
			return false;
	if (!c.flag())
		return false;
	for (uint i = 0; i < 11; ++i)
		if (!c.number(v, i == 8 ? 3 : 1, true))
			return false;
	float first, second, glow;
	if (!c.tag("00000") || !c.number(first, 5, true) || !c.number(second, 2, true) ||
	    !c.number(glow, 1, true) || (glow != 0 && glow != 1) ||
	    !c.read(batch.materialMode) || !c.number(v, 1, true))
		return false;
	batch.glow = glow == 1;
	if (batch.materialMode != 0 && batch.materialMode != 1 && batch.materialMode != 3 &&
	    batch.materialMode != 5 && batch.materialMode != 6 && batch.materialMode != 8 && batch.materialMode != 9)
		return false;
	if (first == 0 && second == 0) {
		if (!c.word(4))
			return false;
	} else if (first != 5 || (second != 0 && second != 2) || !c.word(3)) {
		return false;
	}
	if (!c.tag("0") || !c.word(alternate ? 6 : 0) || (alternate && !c.tag("Simple")))
		return false;
	return c.word(6) && c.tag("Simple");
}

bool readBatch(Cursor &c, WorldBatch &batch, Bounds &bounds, uint32 startIndex) {
	const byte *shaders = c.take(16);
	if (!shaders || READ_LE_UINT64(shaders + 8) != kSimpleShader)
		return false;
	const uint64 alternate = READ_LE_UINT64(shaders);
	if (alternate && alternate != kSimpleShader)
		return false;
	if (!c.read(batch.palette) || !c.word(0) || !c.read(batch.minVertex) || !c.read(batch.maxVertex) ||
	    !c.read(batch.startIndex) || !c.read(batch.triangleCount) || batch.startIndex != startIndex ||
	    batch.maxVertex >= kMaxVertices || batch.minVertex > batch.maxVertex || !batch.triangleCount ||
	    batch.triangleCount > kMaxTriangles - startIndex / 3 || !c.name(batch.material, "") || !bounds.readBox(c))
		return false;
	for (float &value : bounds.sphere)
		if (!c.number(value, 2048))
			return false;
	return bounds.sphere[3] > 0 && readMaterial(c, batch, alternate != 0);
}

bool readPalettes(Cursor &c, WorldMesh &mesh, bool skin) {
	uint32 count;
	if (!c.read(count) || (count != 0) != skin || count > mesh.batches.size())
		return false;
	mesh.palettes.resize(count);
	for (auto &palette : mesh.palettes) {
		uint32 bones;
		if (!c.read(bones) || !bones || bones > 18)
			return false;
		for (uint i = 0; i < bones; ++i) {
			const byte *p = c.take(8);
			if (!p || !READ_LE_UINT64(p))
				return false;
			const uint64 joint = READ_LE_UINT64(p);
			for (uint64 id : palette)
				if (id == joint)
					return false;
			palette.push_back(joint);
		}
	}
	for (const auto &batch : mesh.batches)
		if (skin ? batch.palette >= count : batch.palette != 0)
			return false;

	const byte *flags = c.take(4);
	uint32 mask;
	if (!flags || !c.word(1) || !c.tag("0") || !c.read(mask) || !c.tag("0"))
		return false;
	mesh.hasAlpha = (mask & 0x800) != 0;
	mesh.hasUV1 = (mask & 0x80) != 0;
	if ((mask & ~0x880U) != (skin ? 0x477U : 0x447U) || (skin && mesh.hasAlpha && mesh.hasUV1))
		return false;
	if (mesh.hasAlpha)
		return !memcmp(flags, "0011", 4) || (mesh.hasUV1 && !memcmp(flags, "1011", 4));
	return !memcmp(flags, "0010", 4) || (mesh.hasUV1 && !memcmp(flags, "1010", 4));
}

bool endOfBlock(Common::BitStreamMemory8LSB &bits) {
	const uint left = bits.size() - bits.pos();
	return left < 8 && !bits.getBits(left);
}

bool readIndices(Cursor &c, WorldMesh &mesh, uint32 vertices, uint32 count) {
	if (!c.word(101) || !c.word(count) || !c.word(1))
		return false;
	const byte *first = c.take(2);
	uint32 length;
	if (!first || READ_LE_UINT16(first) >= vertices || !c.read(length))
		return false;
	const byte *data = c.take(length);
	if (!data)
		return false;
	Common::BitStreamMemoryStream input(data, length);
	Common::BitStreamMemory8LSB bits(input);
	mesh.indices.reserve(count);
	mesh.indices.push_back(READ_LE_UINT16(first));
	while (mesh.indices.size() < count) {
		if (bits.size() - bits.pos() < 11)
			return false;
		const uint width = bits.getBits(4);
		const uint n = bits.getBits(7);
		// A zero-width run repeats the previous vertex at a triangle
		// boundary. The sign bit is present even when the magnitude is zero.
		if ((!width && (n != 1 || mesh.indices.size() % 3)) || !n || n > count - mesh.indices.size() || n * (1 + width) > bits.size() - bits.pos())
			return false;
		for (uint i = 0; i < n; ++i) {
			const bool negative = bits.getBit();
			const int delta = width ? bits.getBits(width) : 0;
			const int index = mesh.indices.back() + (negative ? -delta : delta);
			if ((negative && !delta) || index < 0 || index >= (int)vertices)
				return false;
			mesh.indices.push_back(index);
		}
	}
	if (!endOfBlock(bits))
		return false;

	Common::Array<byte> used(vertices, 0);
	for (const WorldBatch &batch : mesh.batches) {
		uint32 lo = vertices, hi = 0;
		bool hasArea = false;
		for (uint i = batch.startIndex; i < batch.startIndex + 3 * batch.triangleCount; i += 3) {
			const uint16 *tri = &mesh.indices[i];
			// Exported props can include collapsed faces. The rasterizer
			// discards them, but their indices still count toward the range.
			hasArea |= tri[0] != tri[1] && tri[1] != tri[2] && tri[2] != tri[0];
			for (uint j = 0; j < 3; ++j) {
				lo = MIN<uint32>(lo, tri[j]);
				hi = MAX<uint32>(hi, tri[j]);
				used[tri[j]] = 1;
			}
		}
		if (!hasArea || lo != batch.minVertex || hi != batch.maxVertex)
			return false;
	}
	for (byte flag : used)
		if (!flag)
			return false;
	return true;
}

bool storeVertex(WorldVertex &vertex, Attribute kind, const float *v, bool second, bool packed) {
	switch (kind) {
	case kPosition:
		vertex.x = v[0];
		vertex.y = v[1];
		vertex.z = v[2];
		return fabs(v[0]) <= 1024 && fabs(v[1]) <= 1024 && fabs(v[2]) <= 1024;
	case kTexCoord:
		if (second) {
			vertex.u1 = v[0];
			vertex.v1 = v[1];
		} else {
			vertex.u = v[0];
			vertex.v = v[1];
		}
		return fabs(v[0]) <= 128 && fabs(v[1]) <= 128;
	case kWeights: {
		const float last = packed ? 1.f - v[0] - v[1] : v[2];
		const float tolerance = packed ? .001f : .00001f;
		if (v[0] < -tolerance || v[1] < -tolerance || last < -tolerance ||
		    fabs(v[0] + v[1] + last - 1) > tolerance)
			return false;
		// Rounding can leave a small negative remainder in the packed form.
		float *weights = vertex.weights;
		weights[0] = MAX(0.f, v[0]);
		weights[1] = MAX(0.f, v[1]);
		weights[2] = MAX(0.f, last);
		const float total = weights[0] + weights[1] + weights[2];
		for (float &weight : vertex.weights)
			weight /= total;
		return true;
	}
	case kDirection:
		if (packed) {
			if (!second) {
				vertex.nx = cosf(v[0]) * sinf(v[1]);
				vertex.ny = sinf(v[0]) * sinf(v[1]);
				vertex.nz = cosf(v[1]);
			}
		} else {
			if (fabs(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] - 1) > .002f)
				return false;
			if (!second) {
				vertex.nx = v[0];
				vertex.ny = v[1];
				vertex.nz = v[2];
			}
		}
		return true;
	default:
		return false;
	}
}

// A normal can be predicted from the sum of the adjacent unit face normals.
// Each vertex's predictor is consumed before its decoded value replaces it.
void prepareNormals(WorldMesh &mesh) {
	for (uint i = 0; i < mesh.indices.size(); i += 3) {
		const WorldVertex &a = mesh.vertices[mesh.indices[i]];
		const WorldVertex &b = mesh.vertices[mesh.indices[i + 1]];
		const WorldVertex &c = mesh.vertices[mesh.indices[i + 2]];
		const float bx = b.x - a.x, by = b.y - a.y, bz = b.z - a.z;
		const float cx = c.x - a.x, cy = c.y - a.y, cz = c.z - a.z;
		const float x = by * cz - bz * cy;
		const float y = bz * cx - bx * cz;
		const float z = bx * cy - by * cx;
		const float areaSquared = x * x + y * y + z * z;
		// Coincident points can leave a small nonzero cross product under FMA.
		if (areaSquared <= 1e-12f * (bx * bx + by * by + bz * bz) * (cx * cx + cy * cy + cz * cz))
			continue;
		const float length = sqrtf(areaSquared);
		for (uint j = 0; j < 3; ++j) {
			WorldVertex &v = mesh.vertices[mesh.indices[i + j]];
			v.nx += x / length;
			v.ny += y / length;
			v.nz += z / length;
		}
	}
}

void predictNormal(const WorldVertex &vertex, float *angles) {
	const float x = vertex.nx, y = vertex.ny, z = vertex.nz;
	const float length = sqrtf(x * x + y * y + z * z);
	angles[0] = (x || y) ? atan2f(y, x) : 0;
	angles[1] = acosf(length > 0 ? CLIP(z / length, -1.f, 1.f) : 0);
}

bool readPacked(Cursor &c, WorldMesh &mesh, Attribute kind, bool second) {
	const uint dimensions = kind == kPosition ? 3 : 2;
	const byte *format = c.take(dimensions + 2);
	if (!format || !format[0] || format[0] > 24)
		return false;
	const uint countBits = format[dimensions + 1];
	if (!countBits || countBits > 7)
		return false;
	// Tangents (the second direction stream) can use four bits for
	// the residual width, as seen in the mouse direction overlay.
	const uint maxWidth = kind == kDirection ? (second ? 4 : 3) : kind == kWeights ? 4 : 5;
	uint headerBits = countBits;
	for (uint i = 1; i <= dimensions; ++i) {
		if (format[i] > maxWidth)
			return false;
		headerBits += format[i];
	}
	float low, high, v[3] = {};
	const float limit = kind == kPosition ? 1024 : kind == kTexCoord ? 128 : kind == kDirection ? 3.142f : 1;
	if (!c.number(low, limit, true) || !c.number(high, limit, true) || low > high)
		return false;
	for (uint i = 0; i < dimensions; ++i)
		if (!c.number(v[i], limit, kind == kDirection && i == 1))
			return false;
	if (kind == kDirection && !second)
		prepareNormals(mesh);
	uint32 length;
	if (!storeVertex(mesh.vertices[0], kind, v, second, true) || !c.read(length))
		return false;
	const byte *data = c.take(length);
	if (!data)
		return false;
	Common::BitStreamMemoryStream input(data, length);
	Common::BitStreamMemory8LSB bits(input);
	uint next = 1;
	while (next < mesh.vertices.size()) {
		if (bits.eos())
			return false;
		const bool quantized = bits.getBit();
		const uint scaleBits = quantized ? format[0] : 32;
		if (bits.size() - bits.pos() < scaleBits + headerBits)
			return false;
		float scale;
		if (quantized)
			scale = low + (high - low) * bits.getBits(scaleBits) / ((1u << scaleBits) - 1);
		else if (!component(bits.getBits(32), scale, limit, true))
			return false;

		uint widths[3] = {};
		uint total = 0;
		for (uint i = 0; i < dimensions; ++i) {
			widths[i] = bits.getBits(format[i + 1]);
			if (widths[i] > (kind == kPosition ? 31u : 16u))
				return false;
			total += widths[i];
		}
		const uint count = bits.getBits(countBits);
		if (!count || count > mesh.vertices.size() - next)
			return false;
		for (uint j = 0; j < count; ++j) {
			if (kind != kTexCoord && bits.eos())
				return false;
			const bool flag = kind != kTexCoord && bits.getBit();
			// Position and weight flags repeat the preceding value. Directions
			// always have residuals and the flag selects the prediction basis.
			if (kind == kDirection && !second && !flag)
				predictNormal(mesh.vertices[next], v);
			if (!flag || kind == kDirection) {
				if (total > bits.size() - bits.pos())
					return false;
				for (uint i = 0; i < dimensions; ++i) {
					if (widths[i]) {
						const uint q = bits.getBits(widths[i]);
						v[i] += scale * (2.f * q / ((1u << widths[i]) - 1) - 1.f);
					}
				}
			}
			if (!storeVertex(mesh.vertices[next++], kind, v, second, true))
				return false;
		}
	}
	return endOfBlock(bits);
}

bool readAttribute(Cursor &c, WorldMesh &mesh, Attribute kind, bool second = false, bool *isPacked = nullptr) {
	const uint stride = kind == kTexCoord ? 8 : (kind == kAlpha || kind == kBoneIndices) ? 4 : 12;
	uint32 packed;
	if (!c.word(mesh.vertices.size()) || !c.word(stride) || !c.word(kind) || !c.read(packed) || packed > 1)
		return false;
	if (isPacked)
		*isPacked = packed != 0;
	if (packed)
		return kind != kAlpha && kind != kBoneIndices && readPacked(c, mesh, kind, second);
	for (WorldVertex &vertex : mesh.vertices) {
		if (kind == kBoneIndices) {
			const byte *indices = c.take(4);
			if (!indices || indices[3])
				return false;
			for (uint i = 0; i < 3; ++i) {
				if (indices[i] % 4)
					return false;
				vertex.joints[i] = indices[i] / 4;
			}
		} else if (kind == kAlpha) {
			if (!c.number(vertex.alpha, 1, true))
				return false;
		} else {
			float v[3] = {};
			const float limit = kind == kPosition ? 1024 : kind == kTexCoord ? 128 : 1;
			for (uint i = 0; i < stride / 4; ++i)
				if (!c.number(v[i], limit, kind == kWeights))
					return false;
			if (!storeVertex(vertex, kind, v, second, false))
				return false;
		}
	}
	return true;
}

bool checkGeometry(const WorldMesh &mesh, const Bounds &global, const Common::Array<Bounds> &bounds, bool packed) {
	float sum = 0;
	for (uint i = 0; i < 3; ++i) {
		const float span = global.box[i + 3] - global.box[i];
		sum += span * span;
	}
	// Compare raw extrema directly because a subnormal difference can flush to zero.
	// Packed extrema precede delta quantization. Spheres can be approximate in either case.
	const float diagonal = sqrtf(sum);
	// Outdoor backdrops can be hundreds of units wide. Allow their
	// packed deltas the same relative error as smaller scenery.
	const float cap = packed ? CLIP(diagonal * .002f, .0625f, .25f) : .0625f;
	const float tolerance = CLIP((packed ? .03f : .016f) * diagonal, .00001f, cap);
	for (uint b = 0; b < mesh.batches.size(); ++b) {
		const WorldBatch &batch = mesh.batches[b];
		const Bounds &bound = bounds[b];
		float lo[] = {1024, 1024, 1024}, hi[] = {-1024, -1024, -1024};
		float radiusSquared = 0;
		for (uint i = batch.startIndex; i < batch.startIndex + 3 * batch.triangleCount; ++i) {
			const WorldVertex &v = mesh.vertices[mesh.indices[i]];
			if (!mesh.palettes.empty()) {
				for (byte joint : v.joints)
					if (joint >= mesh.palettes[batch.palette].size())
						return false;
			}
			const float xyz[] = {v.x, v.y, v.z};
			float distance = 0;
			for (uint axis = 0; axis < 3; ++axis) {
				lo[axis] = MIN(lo[axis], xyz[axis]);
				hi[axis] = MAX(hi[axis], xyz[axis]);
				const float delta = xyz[axis] - bound.sphere[axis];
				distance += delta * delta;
			}
			radiusSquared = MAX(radiusSquared, distance);
		}
		// Small batches can inherit the quantization error of a much larger
		// shared position stream, including at both ends of an axis.
		const float boxTolerance = MIN(tolerance, MAX(.01f, .09f * bound.sphere[3]));
		float sphereToBoxSquared = 0;
		for (uint i = 0; i < 3; ++i) {
			const float d = bound.sphere[i] - CLIP(bound.sphere[i], bound.box[i], bound.box[i + 3]);
			sphereToBoxSquared += d * d;
			if (packed) {
				if (fabs(lo[i] - bound.box[i]) > boxTolerance || fabs(hi[i] - bound.box[i + 3]) > boxTolerance)
					return false;
			} else if (lo[i] != bound.box[i] || hi[i] != bound.box[i + 3]) {
				return false;
			}
		}
		// A merged scenery batch can retain the sphere of one component.
		// In that case the box, checked above, bounds all its vertices.
		const bool partial = packed && mesh.palettes.empty() && (mesh.hasUV1 || mesh.batches.size() > 1) &&
		                     sqrtf(sphereToBoxSquared) <= bound.sphere[3] + tolerance &&
		                     bound.sphere[3] < sqrtf(radiusSquared);
		if (!partial && fabs(sqrtf(radiusSquared) - bound.sphere[3]) > tolerance)
			return false;
	}
	return true;
}

bool readMesh(const ByteBuffer &bytes, WorldMesh &mesh, Diagnostic &error, WorldMesh::Usage usage) {
	Cursor c(bytes);
	bool skin;
	Bounds global;
	uint32 count;
	if (bytes.size() > kMaxBytes || !descriptors(c, skin) || !c.name(mesh.filename, ".d3dmesh") ||
	    !c.word(1) || !c.tag(skin ? "1" : "0") || !global.readBox(c) || !c.read(count) || !count || count > kMaxBatches)
		return fail(error, "Invalid world mesh header or descriptors");

	Common::Array<Bounds> bounds(count);
	mesh.batches.resize(count);
	uint32 vertices = 0, indices = 0;
	for (uint i = 0; i < count; ++i) {
		WorldBatch &batch = mesh.batches[i];
		if (!readBatch(c, batch, bounds[i], indices) ||
		    (batch.materialMode == 9 ? (usage == WorldMesh::kWorld || count != 1) : usage == WorldMesh::kVignette))
			return fail(error, "Invalid world mesh batch or material");
		vertices = MAX(vertices, batch.maxVertex + 1);
		indices += 3 * batch.triangleCount;
	}
	for (uint i = 0; i < 3; ++i) {
		float lo = bounds[0].box[i], hi = bounds[0].box[i + 3];
		for (const auto &bound : bounds) {
			lo = MIN(lo, bound.box[i]);
			hi = MAX(hi, bound.box[i + 3]);
		}
		if (lo != global.box[i] || hi != global.box[i + 3])
			return fail(error, "World mesh bounds do not match batches");
	}
	if (!readPalettes(c, mesh, skin))
		return fail(error, "Invalid world mesh palettes or attribute flags");
	if (mesh.batches.front().materialMode == 9 && (skin || vertices != 4 || indices != 6 || mesh.hasUV1 || mesh.hasAlpha))
		return fail(error, "Expected one static subtractive quad");
	if (vertices < 3 || vertices > indices || !readIndices(c, mesh, vertices, indices))
		return fail(error, "Invalid world mesh triangle indices");
	mesh.vertices.resize(vertices);
	bool packedPositions;
	if (!readAttribute(c, mesh, kPosition, false, &packedPositions) || !readAttribute(c, mesh, kDirection))
		return fail(error, "Invalid world mesh positions or normals");
	if (skin && (!readAttribute(c, mesh, kWeights) || !readAttribute(c, mesh, kBoneIndices)))
		return fail(error, "Invalid world mesh weights or joint indices");
	if (!checkGeometry(mesh, global, bounds, packedPositions))
		return fail(error, "World mesh batch bounds or joint references disagree with geometry");
	if (!readAttribute(c, mesh, kTexCoord) || (mesh.hasUV1 && !readAttribute(c, mesh, kTexCoord, true)) ||
	    !readAttribute(c, mesh, kDirection, true) || (mesh.hasAlpha && !readAttribute(c, mesh, kAlpha)) || !c.done())
		return fail(error, "Invalid world mesh UVs, tangents, alpha or trailing data");
	return true;
}

} // End of anonymous namespace

Common::String WorldBatch::texture(uint slot, const Common::Array<PropertyValue::TextureOverride> &overrides) const {
	if (slot >= ARRAYSIZE(textures) || textures[slot].empty())
		return Common::String();
	for (const auto &entry : overrides)
		if (entry.source.equalsIgnoreCase(textures[slot]))
			return entry.replacement;
	return textures[slot];
}

bool WorldMesh::parse(const ByteBuffer &bytes, Diagnostic &error) {
	error.clear();
	WorldMesh staged;
	if (!readMesh(bytes, staged, error, kWorld))
		return false;
	*this = Common::move(staged);
	return true;
}

bool WorldMesh::load(const ResourceStore &store, const Common::String &name, Diagnostic &error) {
	return load(store, name, error, kWorld);
}

bool WorldMesh::load(const ResourceStore &store, const Common::String &name, Diagnostic &error, Usage usage) {
	error.clear();
	if (!validName(name, ".d3dmesh")) {
		error.resource = name;
		return fail(error, "Invalid world mesh resource name");
	}
	ByteBuffer bytes;
	Common::String archive;
	if (!store.read(Common::Path(name), bytes, archive, error, kMaxBytes))
		return false;
	WorldMesh staged;
	if (!readMesh(bytes, staged, error, usage)) {
		error.resource = name;
		return false;
	}
	if (!staged.filename.equalsIgnoreCase(name)) {
		error.resource = name;
		return fail(error, "Internal world mesh name differs from requested member");
	}
	*this = Common::move(staged);
	return true;
}

} // End of namespace Telltale
