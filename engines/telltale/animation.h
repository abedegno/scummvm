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


#ifndef TELLTALE_ANIMATION_H
#define TELLTALE_ANIMATION_H

#include "telltale/resources.h"
#include "telltale/scene_inline.h"

namespace Telltale {

// Phoneme keys are shared by speech animations and inline chore tracks.
// A chore can place the first group of phonemes anywhere on its own clock.
class LipTrack {
public:
	enum { kKeyBytes = 33, kMaxKeys = 256 };
	static const uint64 kNeutral = 0x5ca5959f3bc916c7ULL;
	bool empty() const { return _keys.empty(); }
	bool read(const byte *data, uint size, float duration);
	bool active(float time) const { return !_keys.empty() && time >= _keys.front().time && time < _end; }

private:
	friend class LipSync;
	friend class AnimationClip;
	bool readAnimation(const byte *data, uint size, float duration);
	bool readKeys(const byte *data, uint size, float duration, bool embedded);
	struct Key {
		uint phone;
		float time, end, attack, release, gain;
	};
	Common::Array<Key> _keys;
	float _end = 0;
};

// An authored Animation member contains paired rotation and translation
// channels. This index keeps their bounded byte slices for pose evaluation.
struct AnimationChannel {
	uint64 joint = 0;
	uint32 rotation = 0, translation = 0;
	uint32 rotationBytes = 0, translationBytes = 0;
	bool staticTranslation = false;
	bool staticRotation = false;
	bool keyframed = false;
};

struct AnimationPose {
	uint64 joint = 0;
	SceneInlineVector position;
	SceneInlineQuaternion rotation;
};

class AnimationClip {
public:
	// Renamed members can still carry the symbol of the original export.
	enum NameSource { kHeaderName, kArchiveName };
	bool parse(const ByteBuffer &bytes, const Common::String &name, Diagnostic &error, NameSource source = kHeaderName);
	// Supply the unmodified member indexed by parse. Return authored local
	// values before skeleton scaling, layering or attachment transforms.
	bool sample(const ByteBuffer &source, uint64 joint, float seconds,
	            SceneInlineVector &position, SceneInlineQuaternion &rotation) const;
	// Sample in channels() order with one source check for the entire pose.
	bool sampleAll(const ByteBuffer &source, float seconds, Common::Array<AnimationPose> &out) const;
	// Root controls can be present independently of the paired joint poses.
	bool sampleRootRotation(const ByteBuffer &source, float seconds, SceneInlineQuaternion &rotation) const;
	bool sampleRootTranslation(const ByteBuffer &source, float seconds, SceneInlineVector &position) const;
	// Optional actor or camera properties. Missing tracks leave the output unchanged.
	bool sampleAxisScale(const ByteBuffer &source, float seconds, SceneInlineVector &scale) const;
	bool sampleVisibility(const ByteBuffer &source, float seconds, bool &visible) const;
	bool sampleFieldOfView(const ByteBuffer &source, float seconds, float &degrees) const;
	const LipTrack &lips() const { return _lips; }
	const Common::Array<AnimationChannel> &channels() const { return _channels; }
	float duration() const { return _duration; }
	uint frames() const { return _frames; }

private:
	bool validSample(const ByteBuffer &source, float seconds) const;
	Common::Array<AnimationChannel> _channels;
	AnimationChannel _root, _axisScale;
	LipTrack _lips;
	uint32 _visibility = 0;
	uint32 _fieldOfView = 0;
	uint32 _sourceSize = 0;
	uint32 _checksum = 0;
	float _duration = 0;
	uint _frames = 0;
};

} // End of namespace Telltale
#endif
