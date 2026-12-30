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
#include "telltale/ui_mesh.h"

namespace Telltale {
namespace {

const uint32 kMaxBytes = 64 * 1024;
const uint32 kMaxVertices = 2048;
const uint32 kMaxTriangles = 4096;
const uint64 kSimpleShader = 0x617129efbe97b7a7ULL;

enum Attribute {
	kPosition = 1,
	kDirection = 2,
	kTexCoord = 3,
	kWeights = 4,
	kBoneIndices = 5
};

bool fail(Diagnostic &error, const char *detail) {
	error.code = "ui_mesh_format";
	error.detail = detail;
	return false;
}

bool validName(const Common::String &name, const char *suffix = "") {
	const uint n = strlen(suffix);
	if (name.size() <= n || name.size() > 255 || !Internal::isAsciiResourceName(name))
		return false;
	for (char c : name)
		if (c < ' ' || c == 127)
			return false;
	return !n || (name.hasSuffixIgnoreCase(suffix) && Internal::isFlatResourceName(name.substr(0, name.size() - n)));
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

	const byte *block(uint32 &length) {
		const byte *size = take(4);
		if (!size)
			return nullptr;
		length = READ_LE_UINT32(size);
		return take(length);
	}

	bool name(Common::String &value, const char *suffix = "") {
		uint32 length;
		const byte *data = block(length);
		if (!data || length > 255)
			return false;
		value = Common::String((const char *)data, length);
		return validName(value, suffix);
	}

	bool word(uint32 value, uint count = 1) {
		for (uint i = 0; i < count; ++i) {
			const byte *p = take(4);
			if (!p || READ_LE_UINT32(p) != value)
				return false;
		}
		return true;
	}

	bool tag(const char *text) {
		const uint n = strlen(text);
		const byte *p = take(n);
		return p && !memcmp(p, text, n);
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
	const byte *header = c.take(8);
	if (!header || memcmp(header, "ERTM", 4))
		return false;
	const uint32 count = READ_LE_UINT32(header + 4);
	skin = count == 11;
	if (!skin && count != 10)
		return false;
	for (uint i = 0; i < ARRAYSIZE(types); ++i) {
		if (!skin && i == 7)
			continue;
		const byte *p = c.take(12);
		if (!p || READ_LE_UINT64(p) != types[i].type || READ_LE_UINT32(p + 8) != types[i].version)
			return false;
	}
	return true;
}

bool readFinite(const byte *p, float &value) {
	// Fast-math builds may assume all floating-point operands are finite.
	if ((READ_LE_UINT32(p) & 0x7f800000U) == 0x7f800000U)
		return false;
	value = READ_LE_FLOAT32(p);
	return true;
}

bool inRange(float value, float limit) {
	return value >= -limit && value <= limit;
}

struct Geometry {
	uint32 vertices, indices;
	uint32 bones = 0;
	bool secondUV = false;
	float xHalfStep = 0;
	float box[6], sphere[4];
};

bool readMaterial(Cursor &c, UIMesh &mesh, uint32 indices, bool alternate) {
	if (!c.name(mesh.texture, ".d3dtx") || !c.word(0, 6) || !c.tag("1") || !c.word(0) || !c.word(indices))
		return false;

	// One texture, two color blocks and the Simple shader, optionally in both slots.
	const byte *flags = c.take(2);
	if (!flags || (flags[0] != '0' && flags[0] != '1') || (flags[1] != '0' && flags[1] != '1') ||
	    !c.word(0) || !c.tag("0") || !c.word(0))
		return false;
	for (uint i = 0; i < 2; ++i) {
		const byte *colors = c.take(i ? 44 : 36);
		if (!colors)
			return false;
		for (uint j = 0; j < (i ? 11u : 9u); ++j) {
			float v;
			if (!readFinite(colors + 4 * j, v) || v < 0 || v > 1)
				return false;
		}
		if (!c.tag(i ? "00000" : "0"))
			return false;
	}
	if (!c.word(0, 2))
		return false;
	const byte *mode = c.take(12);
	float value;
	if (!mode || !readFinite(mode, value) || !inRange(value, 1) ||
	    !readFinite(mode + 8, value) || !inRange(value, 1))
		return false;
	mesh.materialMode = READ_LE_UINT32(mode + 4);
	if (mesh.materialMode != 0 && mesh.materialMode != 1 && mesh.materialMode != 3 &&
	    mesh.materialMode != 5 && mesh.materialMode != 6 && mesh.materialMode != 8)
		return false;
	if (!c.word(4) || !c.tag("0"))
		return false;
	if (alternate ? (!c.word(6) || !c.tag("Simple")) : !c.word(0))
		return false;
	return c.word(6) && c.tag("Simple");
}

bool readBatch(Cursor &c, Geometry &g, UIMesh &mesh, bool skin) {
	if (!c.name(mesh.filename, ".d3dmesh") || !c.word(1) || !c.tag(skin ? "1" : "0"))
		return false;
	const byte *box = c.take(24);
	if (!box || !c.word(1))
		return false;
	const byte *shaders = c.take(16);
	if (!shaders || READ_LE_UINT64(shaders + 8) != kSimpleShader || !c.word(0, 3))
		return false;
	const uint64 alternate = READ_LE_UINT64(shaders);
	const byte *range = c.take(12);
	if (!range || READ_LE_UINT32(range) >= kMaxVertices || READ_LE_UINT32(range + 4) ||
	    READ_LE_UINT32(range + 8) > kMaxTriangles)
		return false;
	g.vertices = READ_LE_UINT32(range) + 1;
	g.indices = 3 * READ_LE_UINT32(range + 8);
	Common::String material;
	if (g.vertices < 3 || g.vertices > g.indices || !c.name(material))
		return false;
	const byte *bounds = c.take(40);
	if (!bounds || memcmp(box, bounds, 24))
		return false;
	for (uint i = 0; i < 6; ++i) {
		if (!readFinite(box + 4 * i, g.box[i]) || !inRange(g.box[i], 1024) ||
		    (i >= 3 && g.box[i] < g.box[i - 3]))
			return false;
	}
	for (uint i = 0; i < 4; ++i) {
		if (!readFinite(bounds + 24 + 4 * i, g.sphere[i]) || !inRange(g.sphere[i], 2048))
			return false;
	}
	if (g.sphere[3] <= 0 || (alternate && alternate != kSimpleShader))
		return false;
	return readMaterial(c, mesh, g.indices, alternate != 0);
}

bool readPalette(Cursor &c, Geometry &g, bool skin) {
	if (!c.word(skin ? 1 : 0))
		return false;
	if (skin) {
		const byte *count = c.take(4);
		if (!count)
			return false;
		g.bones = READ_LE_UINT32(count);
		if (!g.bones || g.bones > 64)
			return false;
		const byte *palette = c.take(8 * g.bones);
		if (!palette)
			return false;
		for (uint i = 0; i < g.bones; ++i) {
			const uint64 id = READ_LE_UINT64(palette + i * 8);
			if (!id)
				return false;
			for (uint j = 0; j < i; ++j)
				if (READ_LE_UINT64(palette + j * 8) == id)
					return false;
		}
	}
	if (!c.tag("0010") || !c.word(1) || !c.tag("0"))
		return false;
	const byte *format = c.take(4);
	if (!format || !c.tag("0"))
		return false;
	const uint32 mask = READ_LE_UINT32(format);
	g.secondUV = mask == 0x4c7;
	if (g.secondUV)
		return !skin && g.vertices == 16 && g.indices == 54;
	return mask == (skin ? 0x477U : 0x447U);
}

bool endOfBlock(Common::BitStreamMemory8LSB &bits) {
	const uint32 left = bits.size() - bits.pos();
	return left < 8 && !bits.getBits(left);
}

bool readIndices(Cursor &c, const Geometry &g, UIMesh &mesh) {
	// D3DFMT_INDEX16, count and packed flag. Each run uses signed magnitude deltas.
	if (!c.word(101) || !c.word(g.indices) || !c.word(1))
		return false;
	const byte *base = c.take(2);
	uint32 length;
	const byte *data = c.block(length);
	if (!base || !data || READ_LE_UINT16(base) >= g.vertices)
		return false;
	Common::BitStreamMemoryStream input(data, length);
	Common::BitStreamMemory8LSB bits(input);
	mesh.indices.push_back(READ_LE_UINT16(base));
	while (mesh.indices.size() < g.indices) {
		if (bits.size() - bits.pos() < 11)
			return false;
		const uint width = bits.getBits(4);
		const uint count = bits.getBits(7);
		if (!width || !count || count > g.indices - mesh.indices.size() || count * (width + 1) > bits.size() - bits.pos())
			return false;
		for (uint i = 0; i < count; ++i) {
			const bool negative = bits.getBit();
			const int delta = bits.getBits(width);
			const int index = mesh.indices.back() + (negative ? -delta : delta);
			if ((negative && !delta) || index < 0 || index >= (int)g.vertices)
				return false;
			mesh.indices.push_back(index);
		}
	}
	if (!endOfBlock(bits))
		return false;
	Common::Array<byte> used(g.vertices, 0);
	for (uint i = 0; i < g.indices; i += 3) {
		const uint first = mesh.indices[i], second = mesh.indices[i + 1], third = mesh.indices[i + 2];
		if (first == second || second == third || first == third)
			return false;
		used[first] = used[second] = used[third] = 1;
	}
	for (byte flag : used)
		if (!flag)
			return false;
	return true;
}

bool storeAttribute(UIVertex &vertex, Attribute kind, const float *v) {
	if (kind == kPosition) {
		vertex.x = v[0];
		vertex.y = v[1];
		vertex.z = v[2];
		return inRange(v[0], 1024) && inRange(v[1], 1024) && inRange(v[2], 1024);
	}
	if (kind == kTexCoord) {
		// Some UI textures tile, and quantized edge UVs can overshoot slightly.
		vertex.u = v[0];
		vertex.v = v[1];
		return inRange(v[0], 32) && inRange(v[1], 32);
	}
	// Two explicit weights and one implicit remainder in the bind-pose layout.
	return v[0] >= -0.001f && v[1] >= -0.001f && v[0] + v[1] <= 1.001f;
}

bool readPacked(Cursor &c, UIMesh &mesh, Attribute kind, float *xHalfStep) {
	const uint dimensions = kind == kPosition ? 3 : 2;
	const byte *format = c.take(dimensions + 2);
	if (!format || !format[0] || format[0] > 15)
		return false;
	const uint countBits = format[dimensions + 1];
	if (!countBits || countBits > 7)
		return false;
	uint headerBits = 1 + format[0] + countBits;
	for (uint i = 1; i <= dimensions; ++i) {
		if (format[i] > 4)
			return false;
		headerBits += format[i];
	}
	const byte *origin = c.take(8 + dimensions * 4);
	uint32 length;
	const byte *data = c.block(length);
	if (!origin || !data)
		return false;
	float low, high;
	const float limit = kind == kPosition ? 2048 : (kind == kTexCoord ? 64 : (kind == kDirection ? 7 : 1));
	if (!readFinite(origin, low) || !readFinite(origin + 4, high) || low < 0 || low > high || high > limit)
		return false;
	float v[3] = {};
	for (uint i = 0; i < dimensions; ++i) {
		if (!readFinite(origin + 8 + 4 * i, v[i]) || !inRange(v[i], limit))
			return false;
	}
	if (kind != kDirection && !storeAttribute(mesh.vertices[0], kind, v))
		return false;

	Common::BitStreamMemoryStream input(data, length);
	Common::BitStreamMemory8LSB bits(input);
	uint next = 1;
	while (next < mesh.vertices.size()) {
		if (bits.size() - bits.pos() < headerBits || !bits.getBit())
			return false;
		const float scale = low + (high - low) * bits.getBits(format[0]) / ((1u << format[0]) - 1);
		uint widths[3] = {};
		uint total = 0;
		for (uint i = 0; i < dimensions; ++i) {
			widths[i] = bits.getBits(format[i + 1]);
			total += widths[i];
		}
		if (xHalfStep && widths[0] > 1) {
			const float step = scale / ((1u << widths[0]) - 1);
			if (!*xHalfStep || step < *xHalfStep)
				*xHalfStep = step;
		}
		const uint count = bits.getBits(countBits);
		if (!count || count > mesh.vertices.size() - next)
			return false;
		// The two direction streams carry one extra bit per entry. No lighting is applied here.
		if (kind == kDirection) {
			const uint size = (total + 1) * count;
			if (size > bits.size() - bits.pos())
				return false;
			bits.skip(size);
			next += count;
			continue;
		}
		for (uint j = 0; j < count; ++j) {
			if (kind != kTexCoord && bits.eos())
				return false;
			// Position and weight streams can reuse the preceding value.
			if (kind == kTexCoord || !bits.getBit()) {
				if (total > bits.size() - bits.pos())
					return false;
				for (uint i = 0; i < dimensions; ++i) {
					if (widths[i]) {
						const uint q = bits.getBits(widths[i]);
						v[i] += scale * (2.f * q / ((1u << widths[i]) - 1) - 1.f);
					}
				}
			}
			if (!storeAttribute(mesh.vertices[next++], kind, v))
				return false;
		}
	}
	return endOfBlock(bits);
}

bool readAttribute(Cursor &c, UIMesh &mesh, Attribute kind, uint32 bones = 0, float *xHalfStep = nullptr) {
	const uint stride = kind == kBoneIndices ? 4 : kind == kTexCoord ? 8 : 12;
	if (!c.word(mesh.vertices.size()) || !c.word(stride) || !c.word(kind))
		return false;
	if (kind == kBoneIndices) {
		if (!c.word(0))
			return false;
		const byte *joints = c.take(4 * mesh.vertices.size());
		if (!joints)
			return false;
		for (uint i = 0; i < 4 * mesh.vertices.size(); ++i)
			if (joints[i] % 4 || joints[i] / 4 >= bones)
				return false;
		return true;
	}
	const byte *compression = c.take(4);
	if (!compression)
		return false;
	if (READ_LE_UINT32(compression) == 1)
		return readPacked(c, mesh, kind, xHalfStep);
	if (READ_LE_UINT32(compression) || kind != kPosition || xHalfStep)
		return false;
	for (UIVertex &vertex : mesh.vertices) {
		const byte *p = c.take(12);
		if (!p)
			return false;
		float v[3];
		if (!readFinite(p, v[0]) || !readFinite(p + 4, v[1]) || !readFinite(p + 8, v[2]) ||
		    !storeAttribute(vertex, kind, v))
			return false;
	}
	return true;
}

bool readSecondUV(Cursor &c, const UIMesh &mesh) {
	// The first set addresses one of four columns. Preserve it for rendering.
	UIMesh secondary;
	secondary.vertices.resize(mesh.vertices.size());
	if (mesh.materialMode != 1 || !readAttribute(c, secondary, kTexCoord))
		return false;
	for (const UIVertex &v : mesh.vertices)
		if (v.u < 0 || v.u > 0.25f || v.v < -0.005f || v.v > 1.005f)
			return false;
	for (const UIVertex &v : secondary.vertices)
		if (v.u < 0 || v.u > 1 || v.v < 0 || v.v > 1)
			return false;
	return true;
}

bool checkBounds(const Geometry &g, const UIMesh &mesh) {
	// The file stores the bounds before lossy delta compression.
	const float tolerance = MAX(0.00001f, 0.002f * g.sphere[3]);
	float lo[] = {1024, 1024, 1024}, hi[] = {-1024, -1024, -1024};
	float maxDistance = 0;
	for (const UIVertex &v : mesh.vertices) {
		const float xyz[] = {v.x, v.y, v.z};
		float distance = 0;
		for (uint i = 0; i < 3; ++i) {
			lo[i] = MIN(lo[i], xyz[i]);
			hi[i] = MAX(hi[i], xyz[i]);
			const float d = xyz[i] - g.sphere[i];
			distance += d * d;
		}
		maxDistance = MAX(maxDistance, distance);
	}
	// The two-UV sprite uses coarse X deltas. Bound the loss by the finest
	// multibit half-step and the measured fraction of its pre-compression radius.
	const float xTolerance = MAX(tolerance, MIN(g.xHalfStep, 0.055f * g.sphere[3]));
	for (uint i = 0; i < 3; ++i) {
		const float limit = i == 0 ? xTolerance : tolerance;
		if (fabs(g.box[i] - lo[i]) > limit || fabs(g.box[i + 3] - hi[i]) > limit)
			return false;
	}
	const float radiusTolerance = MIN(xTolerance, MAX(tolerance, 0.013f * g.sphere[3]));
	return fabs(sqrt(maxDistance) - g.sphere[3]) <= radiusTolerance;
}

} // End of anonymous namespace

bool UIMeshReader::parse(const ByteBuffer &bytes, UIMesh &result, Diagnostic &error) {
	error.clear();
	Cursor c(bytes);
	bool skin;
	if (bytes.size() > kMaxBytes || !descriptors(c, skin))
		return fail(error, "Invalid UI mesh envelope or descriptors");
	Geometry g;
	UIMesh staged;
	if (!readBatch(c, g, staged, skin) || !readPalette(c, g, skin))
		return fail(error, "Invalid UI mesh material, bounds or bone palette");
	if (!readIndices(c, g, staged))
		return fail(error, "Invalid UI mesh triangle indices");
	staged.vertices.resize(g.vertices);
	if (!readAttribute(c, staged, kPosition, 0, g.secondUV ? &g.xHalfStep : nullptr) ||
	    !checkBounds(g, staged) || !readAttribute(c, staged, kDirection))
		return fail(error, "Invalid UI mesh positions or normals");
	if (skin && (!readAttribute(c, staged, kWeights) || !readAttribute(c, staged, kBoneIndices, g.bones)))
		return fail(error, "Invalid UI mesh weights or bone indices");
	if (!readAttribute(c, staged, kTexCoord) || (g.secondUV && !readSecondUV(c, staged)) ||
	    !readAttribute(c, staged, kDirection) || !c.done())
		return fail(error, "Invalid UI mesh texture coordinates, tangents or trailing data");
	result = Common::move(staged);
	return true;
}

bool UIMeshReader::load(const ResourceStore &store, const Common::String &filename, UIMesh &result, Diagnostic &error) {
	error.clear();
	if (!validName(filename, ".d3dmesh")) {
		error.resource = filename;
		return fail(error, "Invalid UI mesh resource name");
	}
	ByteBuffer bytes;
	Common::String archive;
	if (!store.read(Common::Path(filename), bytes, archive, error, kMaxBytes))
		return false;
	UIMesh staged;
	if (!parse(bytes, staged, error)) {
		error.resource = filename;
		return false;
	}
	if (!staged.filename.equalsIgnoreCase(filename)) {
		error.resource = filename;
		return fail(error, "Internal UI mesh name differs from requested member");
	}
	result = Common::move(staged);
	return true;
}

} // End of namespace Telltale
