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
#include "telltale/world_mesh.h"
#include "telltale/world_raster.h"
#include "telltale/world_texture.h"

namespace Telltale {
namespace {

const uint32 kOffsetU = 0x11000000;
const uint32 kOffsetV = 0x12000000;
const uint32 kScaleU = 0x13000000;
const uint32 kScaleV = 0x14000000;
const uint32 kRotation = 0x15000000;
const uint32 kTextureName = 0x16000000;

} // End of anonymous namespace

bool WorldTexture::layer(const Cinematic &clip, uint target, uint64 source, float seconds) {
	if (target >= clip.targets().size())
		return false;
	const auto &binding = clip.targets()[target];
	bool sampled = false;
	for (uint index : binding.resources) {
		const auto &resource = clip.resources()[index];
		if (resource.type != CinematicResource::kTexture)
			continue;
		for (const auto &channel : resource.channels) {
			if (channel.property != source || channel.keys.empty())
				continue;
			if (channel.flags == kTextureName) {
				sampled |= clip.texture(binding.name, source, seconds, name);
				continue;
			}
			MenuValue value;
			if (!clip.sampleTexture(index, channel.flags, seconds, value) || value.type != MenuValue::kFloat)
				continue;
			const float n = value.components[0];
			switch (channel.flags) {
			case kOffsetU:
				_offsetU = n;
				break;
			case kOffsetV:
				_offsetV = n;
				break;
			case kScaleU:
				_scaleU = n;
				break;
			case kScaleV:
				_scaleV = n;
				break;
			case kRotation:
				_cos = cosf(n * M_PI / 180);
				_sin = sinf(n * M_PI / 180);
				break;
			default:
				continue;
			}
			sampled = true;
		}
	}
	return sampled;
}

bool WorldTexture::transformsUV() const {
	return _offsetU != 0 || _offsetV != 0 || _scaleU != 1 || _scaleV != 1 || _cos != 1 || _sin != 0;
}

void WorldTexture::map(const WorldVertex &vertex, WorldPoint &point) const {
	// Keep full tile coordinates through interpolation. Wrapping belongs to the sampler.
	const float u = vertex.u * _scaleU;
	const float v = vertex.v * _scaleV;
	point.u = _cos * u - _sin * v + _offsetU;
	point.v = _sin * u + _cos * v + _offsetV;
}

} // End of namespace Telltale
