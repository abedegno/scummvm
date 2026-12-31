#ifndef TELLTALE_SCENES_H
#define TELLTALE_SCENES_H

#include "telltale/resources.h"

namespace Telltale {

struct SceneAgent {
	Common::String name;
	Common::Array<Common::String> propertyResources;
	uint32 recordFields[3] = {0, 0, 0};
	ByteBuffer inlineBytes;
	bool created = false;
	// Oldest first. inlineBytes retains the most recent nonempty record.
	Common::Array<ByteBuffer> inheritedInline;
	// A nonzero joint is verified against the named parent's skeleton.
	uint64 attachmentJoint = 0;
	bool hasMissingExternalParent() const { return _externalParentMissing; }

	bool hasAttachment(uint64 parent, uint64 joint) const {
		return joint && attachmentJoint == joint && _attachmentParent == parent && _verifiedJoint == joint;
	}

private:
	friend class SceneReader;
	friend class SceneInlineReader;
	uint64 _attachmentParent = 0;
	uint64 _verifiedJoint = 0;
	// Set only for external light parents absent from a resolved scene.
	bool _externalParentMissing = false;
};

struct SceneDefinition {
	Common::String filename;
	Common::Array<Common::String> parentFilenames;
	ByteBuffer typeHeaderBytes;
	bool initiallyHidden = false;
	ByteBuffer opaqueField;
	Common::Array<SceneAgent> agents;
};

class SceneReader {
public:
	static bool parse(const ByteBuffer &bytes, SceneDefinition &result, Diagnostic &error);
	static bool load(const ResourceStore &resources, const Common::String &name,
	                 SceneDefinition &result, Diagnostic &error);
	static bool loadResolved(const ResourceStore &resources, const Common::String &name,
	                         SceneDefinition &result, Diagnostic &error);
};

} // End of namespace Telltale
#endif
