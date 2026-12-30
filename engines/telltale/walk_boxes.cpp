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

#include "common/hashmap.h"
#include "common/memstream.h"
#include "telltale/walk_boxes.h"

#include <float.h>

namespace Telltale {
namespace {

using Vector = SceneInlineVector;
using Stream = Common::MemoryReadStream;

const uint kMaxBytes = 256 * 1024;
const uint kMaxTriangles = 512;
const uint kMaxVertices = 1024;
const uint kMaxNormals = 4096;
const uint32 kUnused = 0xfeedface;

bool fail(Diagnostic &error, const char *detail) {
	error.code = "walk_boxes_format";
	error.detail = detail;
	return false;
}

// Test binary32 encodings before arithmetic, including with fast math enabled.
bool bounded(float value, float limit) {
	uint32 bits, maximum;
	memcpy(&bits, &value, sizeof(bits));
	memcpy(&maximum, &limit, sizeof(maximum));
	bits &= 0x7fffffff;
	return !bits || (bits >= 0x00800000 && bits <= maximum);
}

bool bounded(const Vector &v, float limit) {
	return bounded(v.x, limit) && bounded(v.y, limit) && bounded(v.z, limit);
}

struct Point {
	double x, y, z;

	Point(double a, double b, double c) : x(a), y(b), z(c) {}
	Point(const Vector &v) : x(v.x), y(v.y), z(v.z) {}

	Vector vector() const {
		Vector result;
		result.x = (float)x;
		result.y = (float)y;
		result.z = (float)z;
		return result;
	}

	Point operator*(double t) const { return Point(x * t, y * t, z * t); }
	Point operator+(const Point &v) const { return Point(x + v.x, y + v.y, z + v.z); }
	Point operator-(const Point &v) const { return Point(x - v.x, y - v.y, z - v.z); }
	double dot(const Point &v) const { return x * v.x + y * v.y + z * v.z; }
	Point cross(const Point &v) const { return Point(y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x); }
	double squared() const { return dot(*this); }
	double length() const { return sqrt(squared()); }
};

bool validName(const Common::String &name) {
	if (name.size() <= 5 || name.size() > 255 || !Internal::isAsciiResourceName(name) ||
	    !name.hasSuffixIgnoreCase(".wbox") || !Internal::isFlatResourceName(name.substr(0, name.size() - 5)))
		return false;
	for (char c : name)
		if (c < ' ' || c == 127)
			return false;
	return true;
}

bool header(Stream &s, Common::String &name) {
	static const struct { uint64 type; uint32 version; } types[] = {
		{0x32ea71cfb4ca38e9ULL, 0x3b10339e}, {0xd464fe74f70ceb2cULL, 0xa9c024aa},
		{0x84283cb979d71641ULL, 0x1d4adba7}, {0xbdd29378a22f51b0ULL, 0xf32bd7ab},
		{0xa0f08662aba0d1d1ULL, 0x55e83604}
	};
	if (s.size() < 12 + 12 * ARRAYSIZE(types) || s.readUint32BE() != MKTAG('E', 'R', 'T', 'M') ||
	    s.readUint32LE() != ARRAYSIZE(types))
		return false;
	for (const auto &type : types)
		if (s.readUint64LE() != type.type || s.readUint32LE() != type.version)
			return false;
	char text[255];
	uint32 length = s.readUint32LE();
	if (!length || length > sizeof(text) || s.read(text, length) != length || memchr(text, 0, length))
		return false;
	name = Common::String(text, length);
	return validName(name);
}

// Check each fixed-width array as a whole before allocating or reading any rows.
bool countRows(Stream &s, uint32 width, uint32 limit, uint32 &count) {
	if (s.size() - s.pos() < 4)
		return false;
	count = s.readUint32LE();
	return count && count <= limit && s.size() - s.pos() >= count * width;
}

void readVector(Stream &s, Vector &v) {
	v.x = s.readFloatLE();
	v.y = s.readFloatLE();
	v.z = s.readFloatLE();
}

bool readTriangle(Stream &s, WalkTriangle &tri) {
	tri.flags = s.readUint32LE();
	tri.normal = s.readUint32LE();
	if (tri.flags != 0 && tri.flags != 1 && tri.flags != 16 && tri.flags != 17 && tri.flags != 32 && tri.flags != 64)
		return false;
	if (s.readSint32LE() != -1 || s.readUint32LE() != 0x47c35000) // -1 and 100000.0f
		return false;
	for (uint32 &vertex : tri.vertex)
		vertex = s.readUint32LE();
	for (uint j = 0; j < 3; ++j) {
		if (s.readUint32LE() != tri.vertex[j] || s.readUint32LE() != tri.vertex[(j + 1) % 3])
			return false;
		tri.neighbor[j] = s.readSint32LE();
		uint32 edge = s.readUint32LE();
		// Boundary records retain either a stale edge number or the unused marker.
		if (edge >= 3 && !(tri.neighbor[j] == -1 && edge == kUnused))
			return false;
		tri.neighborEdge[j] = tri.neighbor[j] == -1 ? -1 : (int32)edge;
		tri.edgeDirection[j] = s.readUint32LE();
		if (s.readUint32LE() != kUnused)
			return false;
	}
	for (uint32 &direction : tri.cornerDirection)
		direction = s.readUint32LE();
	for (float &scale : tri.cornerScale) {
		scale = s.readFloatLE();
		if (!bounded(scale, 64) || scale < 0.99f)
			return false;
	}
	return true;
}

bool validTopology(const WalkBoxes &boxes) {
	const auto &triangles = boxes.triangles();
	const auto &vertices = boxes.vertices();
	const auto &normals = boxes.normals();
	Common::HashMap<uint32, uint> edges;
	Common::Array<byte> used(vertices.size(), 0);
	for (uint i = 0; i < triangles.size(); ++i) {
		const WalkTriangle &tri = triangles[i];
		if (tri.normal >= normals.size())
			return false;
		for (uint j = 0; j < 3; ++j) {
			uint32 a = tri.vertex[j], b = tri.vertex[(j + 1) % 3];
			if (a >= vertices.size() || b >= vertices.size() || tri.edgeDirection[j] >= normals.size() ||
			    tri.cornerDirection[j] >= normals.size())
				return false;
			const uint32 key = (a << 16) | b;
			if (edges.contains(key))
				return false;
			edges[key] = 3 * i + j;
			used[a] = 1;

			const Point edge = Point(vertices[b]) - vertices[a];
			if (edge.dot(normals[tri.edgeDirection[j]]) < 0.99999 * edge.length())
				return false;
		}
		const Point a(vertices[tri.vertex[0]]), b(vertices[tri.vertex[1]]), c(vertices[tri.vertex[2]]);
		const Point face = (b - a).cross(c - a);
		if (face.y < 1e-6 || face.dot(normals[tri.normal]) < 0.99999 * face.length())
			return false;
	}
	for (byte referenced : used)
		if (!referenced)
			return false;

	// Check both directions, including interior seams with two missing links.
	for (const WalkTriangle &tri : triangles) {
		for (uint j = 0; j < 3; ++j) {
			uint32 reverse = (tri.vertex[(j + 1) % 3] << 16) | tri.vertex[j];
			auto edge = edges.find(reverse);
			if (edge == edges.end()) {
				if (tri.neighbor[j] != -1)
					return false;
			} else if (tri.neighbor[j] != (int32)(edge->_value / 3) || tri.neighborEdge[j] != (int32)(edge->_value % 3)) {
				return false;
			}
		}
	}
	return true;
}

// Bound both the distance from the edge and the barycentric error at sharp tips.
// Use the nearer endpoint to avoid cancellation without losing the edge on distant rays.
bool insideEdge(const Point &a, const Point &b, const Point &p, double area) {
	const Point edge = b - a;
	const double error = 1e-12 * MIN(area, fabs(edge.x) + fabs(edge.z));
	const Point ap = p - a, bp = p - b;
	const Point &offset = fabs(ap.x) + fabs(ap.z) < fabs(bp.x) + fabs(bp.z) ? ap : bp;
	return edge.cross(offset).y >= -error;
}

bool inside(const Point &a, const Point &b, const Point &c, const Point &p, double area) {
	return insideEdge(a, b, p, area) && insideEdge(b, c, p, area) && insideEdge(c, a, p, area);
}

Point closestEdge(const Point &a, const Point &b, const Point &p) {
	const Point edge = b - a;
	return a + edge * CLIP((p - a).dot(edge) / edge.squared(), 0.0, 1.0);
}

// A dot product on the surface can lose its last bits to cancellation.
// Scale the zero test by its terms so genuine backward rays still miss.
double planeOffset(const Point &delta, const Point &normal) {
	const double x = delta.x * normal.x, y = delta.y * normal.y, z = delta.z * normal.z;
	const double offset = x + y + z;
	const double error = 8 * DBL_EPSILON * (fabs(x) + fabs(y) + fabs(z));
	return fabs(offset) <= error ? 0 : offset;
}

Point closestOnFace(const Point &a, const Point &b, const Point &c, const Point &normal, const Point &p) {
	Point candidate = p + normal * (planeOffset(a - p, normal) / normal.squared());
	if (inside(a, b, c, candidate, normal.y))
		return candidate;
	candidate = closestEdge(a, b, p);
	const Point bc = closestEdge(b, c, p), ca = closestEdge(c, a, p);
	if ((bc - p).squared() < (candidate - p).squared())
		candidate = bc;
	if ((ca - p).squared() < (candidate - p).squared())
		candidate = ca;
	return candidate;
}

enum Query { kNearest, kElevation, kRay };

bool query(const WalkBoxes &boxes, Query kind, const Vector &origin, const Vector &direction, WalkHit &out) {
	if (!bounded(origin, 1048576) || !bounded(direction, 1048576))
		return false;
	const Point p(origin), ray(direction);
	const double rayLength = ray.length();
	if (kind == kRay && rayLength == 0)
		return false;
	const auto &vertices = boxes.vertices();
	double best = -1;
	WalkHit hit;
	for (uint i = 0; i < boxes.triangles().size(); ++i) {
		const WalkTriangle &tri = boxes.triangles()[i];
		if (tri.disabled)
			continue;
		const Point a(vertices[tri.vertex[0]]), b(vertices[tri.vertex[1]]), c(vertices[tri.vertex[2]]);
		// The stored directions coalesce similar normals. Pick against the actual plane.
		const Point normal = (b - a).cross(c - a);
		Point candidate = p;
		if (kind == kNearest) {
			candidate = closestOnFace(a, b, c, normal, p);
		} else {
			const double offset = planeOffset(a - p, normal);
			const double divisor = normal.dot(ray);
			if (fabs(divisor) <= 1e-14 * normal.length() * rayLength)
				continue;
			const double t = offset / divisor;
			if (kind == kRay && t < 0)
				continue;
			candidate = p + ray * t;
			if (!inside(a, b, c, candidate, normal.y))
				continue;
		}
		const double squared = (candidate - p).squared();
		if (best < 0 || squared < best) {
			best = squared;
			hit.position = candidate.vector();
			hit.triangle = i;
		}
	}
	if (best < 0)
		return false;
	hit.distance = (float)sqrt(best);
	out = hit;
	return true;
}

struct Portal {
	Point a, edge;

	// Unfold the two adjacent segments about the shared edge. The straight
	// line in that plane gives the minimum length crossing, clamped to the edge.
	Point crossing(const Point &before, const Point &after) const {
		const double u = (before - a).dot(edge) / edge.squared();
		const double v = (after - a).dot(edge) / edge.squared();
		const double du = (before - a - edge * u).length();
		const double dv = (after - a - edge * v).length();
		const double t = du + dv > 0 ? (u * dv + v * du) / (du + dv) : (u + v) / 2;
		return a + edge * CLIP(t, 0.0, 1.0);
	}
};

// Dijkstra on the authored links. Start at the goal so the predecessor
// chain gives the crossed edges in walking order.
bool corridor(const WalkBoxes &boxes, uint start, uint goal, Common::Array<Portal> &portals) {
	struct Node {
		Point center{0, 0, 0};
		double cost = -1;
		bool closed = false;
		uint edge = 0;
	};
	const auto &triangles = boxes.triangles();
	const auto &v = boxes.vertices();
	Common::Array<Node> nodes(triangles.size());
	for (uint i = 0; i < nodes.size(); ++i) {
		const uint32 *p = triangles[i].vertex;
		nodes[i].center = (Point(v[p[0]]) + v[p[1]] + v[p[2]]) * (1.0 / 3.0);
	}
	nodes[goal].cost = 0;
	while (!nodes[start].closed) {
		uint current = nodes.size();
		for (uint i = 0; i < nodes.size(); ++i)
			if (!nodes[i].closed && nodes[i].cost >= 0 && (current == nodes.size() || nodes[i].cost < nodes[current].cost))
				current = i;
		if (current == nodes.size())
			return false;
		nodes[current].closed = true;
		const WalkTriangle &tri = triangles[current];
		for (uint j = 0; j < 3; ++j) {
			const int32 neighbor = tri.neighbor[j];
			if (neighbor < 0 || triangles[neighbor].disabled || nodes[neighbor].closed)
				continue;
			Node &node = nodes[neighbor];
			const double cost = nodes[current].cost + (node.center - nodes[current].center).length();
			if (node.cost < 0 || cost < node.cost) {
				node.cost = cost;
				node.edge = tri.neighborEdge[j];
			}
		}
	}
	for (uint i = start; i != goal; ) {
		const uint edge = nodes[i].edge;
		const WalkTriangle &tri = triangles[i];
		const Point a(v[tri.vertex[edge]]), b(v[tri.vertex[(edge + 1) % 3]]);
		portals.push_back({a, b - a});
		i = tri.neighbor[edge];
	}
	return true;
}

} // End of anonymous namespace

bool WalkBoxes::parse(const ByteBuffer &bytes, Diagnostic &error) {
	error.clear();
	Stream s(bytes.data(), bytes.size());
	WalkBoxes next;
	if (bytes.size() > kMaxBytes || !header(s, next._filename))
		return fail(error, "Invalid walk box header or resource name");
	uint32 count;
	if (!countRows(s, 124, kMaxTriangles, count))
		return fail(error, "Invalid walk triangle count");
	next._triangles.resize(count);
	for (WalkTriangle &tri : next._triangles)
		if (!readTriangle(s, tri))
			return fail(error, "Invalid walk triangle record");

	if (!countRows(s, 16, kMaxVertices, count))
		return fail(error, "Invalid walk vertex count");
	next._vertices.resize(count);
	next._vertexFlags.resize(count);
	for (uint i = 0; i < count; ++i) {
		uint32 flags = s.readUint32LE();
		next._vertexFlags[i] = flags;
		readVector(s, next._vertices[i]);
		if ((flags != 0 && flags != 1 && flags != 4) || !bounded(next._vertices[i], 1024))
			return fail(error, "Invalid walk vertex");
	}

	if (!countRows(s, 12, kMaxNormals, count))
		return fail(error, "Invalid walk normal count");
	next._normals.resize(count);
	for (Vector &normal : next._normals) {
		readVector(s, normal);
		if (!bounded(normal, 2) || fabs(Point(normal).length() - 1) > 1e-6)
			return fail(error, "Invalid walk normal");
	}
	if (s.size() - s.pos() != 4 || s.readUint32LE() != 0)
		return fail(error, "Invalid walk box trailer");
	if (!validTopology(next))
		return fail(error, "Inconsistent walk box geometry or links");
	*this = Common::move(next);
	return true;
}

bool WalkBoxes::load(const ResourceStore &store, const Common::String &name, Diagnostic &error) {
	error.clear();
	if (!validName(name)) {
		error.resource = name;
		return fail(error, "Invalid walk box resource name");
	}
	ByteBuffer bytes;
	Common::String archive;
	if (!store.read(Common::Path(name), bytes, archive, error, kMaxBytes))
		return false;
	WalkBoxes next;
	if (!next.parse(bytes, error)) {
		error.resource = name;
		return false;
	}
	if (!next._filename.equalsIgnoreCase(name)) {
		error.resource = name;
		return fail(error, "Walk box name differs from requested member");
	}
	*this = Common::move(next);
	return true;
}

bool WalkBoxes::disableTriangle(uint index) {
	if (index >= _triangles.size() || _triangles[index].disabled)
		return false;
	_triangles[index].disabled = true;
	return true;
}

bool WalkBoxes::disableArea(const Vector &center, float radius) {
	if (!bounded(center, 1048576) || !bounded(radius, 1048576) || radius < 0)
		return false;
	// Include the face below the origin even for a zero-radius marker.
	// Consider already disabled faces so repeated calls do not grow the area.
	const Point p(center);
	double best = -1;
	uint nearest = 0;
	bool changed = false;
	for (uint i = 0; i < _triangles.size(); ++i) {
		const auto &tri = _triangles[i];
		const Point a(_vertices[tri.vertex[0]]), b(_vertices[tri.vertex[1]]), c(_vertices[tri.vertex[2]]);
		const Point q = closestOnFace(a, b, c, (b - a).cross(c - a), p);
		const double squared = (q - p).squared();
		if (best < 0 || squared < best) {
			best = squared;
			nearest = i;
		}
		if (squared <= double(radius) * radius)
			changed |= disableTriangle(i);
	}
	return disableTriangle(nearest) || changed;
}

bool WalkBoxes::enableAll() {
	bool changed = false;
	for (auto &tri : _triangles) {
		changed |= tri.disabled;
		tri.disabled = false;
	}
	return changed;
}

bool WalkBoxes::nearestPoint(const Vector &point, WalkHit &out) const {
	return query(*this, kNearest, point, Vector(), out);
}

bool WalkBoxes::elevation(const Vector &point, WalkHit &out) const {
	Vector up;
	up.y = 1;
	return query(*this, kElevation, point, up, out);
}

bool WalkBoxes::raycast(const Vector &origin, const Vector &direction, WalkHit &out) const {
	return query(*this, kRay, origin, direction, out);
}

bool WalkBoxes::clickPosition(const Vector &origin, const Vector &direction, WalkHit &out) const {
	if (raycast(origin, direction, out))
		return true;
	if (!bounded(origin, 1048576) || !bounded(direction, 1048576))
		return false;

	// The cursor can hit a location icon beyond the edge of a map path.
	// Minimize the angle to the ray so distant paths remain selectable.
	const Point eye(origin), ray(direction);
	double best = 0;
	WalkHit hit;
	for (uint i = 0; i < _triangles.size(); ++i) {
		const WalkTriangle &tri = _triangles[i];
		if (tri.disabled)
			continue;
		for (uint j = 0; j < 3; ++j) {
			const Point start(_vertices[tri.vertex[j]]);
			const Point edge = Point(_vertices[tri.vertex[(j + 1) % 3]]) - start;
			const Point a = start - eye;
			// Check the vertex and any interior maximum of
			// dot(ray, a + t * edge) / length(a + t * edge).
			const double denom = a.dot(ray) * edge.squared() - edge.dot(ray) * a.dot(edge);
			const double numer = edge.dot(ray) * a.squared() - a.dot(ray) * a.dot(edge);
			for (int interior = 0; interior <= 1; ++interior) {
				if (interior && (numer <= 0 || numer >= denom))
					break;
				const double t = interior ? numer / denom : 0;
				const Point v = a + edge * t;
				const double along = v.dot(ray);
				if (along <= 0)
					continue;
				const double length = v.length();
				const double score = along / length;
				if (score > best || (score == best && length < hit.distance)) {
					best = score;
					hit.position = (start + edge * t).vector();
					hit.distance = (float)length;
					hit.triangle = i;
				}
			}
		}
	}
	if (!best)
		return false;
	out = hit;
	return true;
}

bool WalkBoxes::findPath(const Vector &start, const Vector &end, Common::Array<Vector> &out) const {
	WalkHit from, to;
	if (!nearestPoint(start, from) || !nearestPoint(end, to))
		return false;
	Common::Array<Portal> portals;
	if (from.triangle != to.triangle && !corridor(*this, from.triangle, to.triangle, portals))
		return false;

	// Each segment stays on its own triangle even before the route converges.
	Common::Array<Point> route;
	route.push_back(from.position);
	for (const Portal &portal : portals)
		route.push_back(portal.a + portal.edge * 0.5);
	route.push_back(to.position);
	for (uint pass = 0; pass < 64; ++pass) {
		double change = 0;
		for (uint j = 0; j < portals.size(); ++j) {
			const uint i = (pass & 1) ? portals.size() - j : j + 1;
			const Point p = portals[i - 1].crossing(route[i - 1], route[i + 1]);
			change = MAX(change, (p - route[i]).squared());
			route[i] = p;
		}
		if (change < 1e-20)
			break;
	}

	Common::Array<Vector> path;
	path.push_back(from.position);
	for (uint i = 1; i + 1 < route.size(); ++i) {
		const Point a(path.back()), &b = route[i + 1];
		const Vector p = route[i].vector();
		if ((Point(p) - a).squared() < 1e-12)
			continue;
		if ((b - a).squared() > 0 && (route[i] - closestEdge(a, b, route[i])).squared() < 1e-12)
			continue;
		path.push_back(p);
	}
	if ((Point(path.back()) - to.position).squared() > 0)
		path.push_back(to.position);
	out = Common::move(path);
	return true;
}

} // End of namespace Telltale
