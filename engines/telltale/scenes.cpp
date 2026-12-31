#include "telltale/scenes.h"
#include "telltale/preferences.h"
#include "telltale/property_sets.h"
#include "telltale/scene_inline.h"
#include "telltale/skeleton.h"
#include "common/endian.h"

namespace Telltale {
namespace {
const uint32 kMaxSceneBytes = 8 * 1024 * 1024;
const uint32 kMaxHeaders = 64;
const uint32 kMaxAgents = 4096;
const uint32 kMaxStringBytes = 4096;
const uint32 kMaxInlineBytes = 1024 * 1024;

bool validUtf8(const byte *data, uint32 size) {
	for (uint32 i = 0; i < size;) {
		byte lead = data[i++];
		if (lead < 0x80) {
			if (!lead) return false;
			continue;
		}
		uint32 count = lead >= 0xc2 && lead <= 0xdf ? 1 :
		               lead >= 0xe0 && lead <= 0xef ? 2 :
		               lead >= 0xf0 && lead <= 0xf4 ? 3 : 0;
		if (!count || count > size - i) return false;
		byte first = data[i];
		if ((lead == 0xe0 && first < 0xa0) || (lead == 0xed && first >= 0xa0) ||
		    (lead == 0xf0 && first < 0x90) || (lead == 0xf4 && first >= 0x90)) return false;
		for (uint32 j = 0; j < count; ++j)
			if (data[i + j] < 0x80 || data[i + j] > 0xbf) return false;
		i += count;
	}
	return true;
}

bool fail(Diagnostic &error, const char *code, const Common::String &detail) {
	error.code = code;
	error.detail = detail;
	return false;
}

class Cursor {
public:
	explicit Cursor(const ByteBuffer &bytes) : _bytes(bytes), _pos(0) {}
	uint32 pos() const { return _pos; }
	uint32 remaining() const { return _bytes.size() - _pos; }
	bool skip(uint32 n) {
		if (n > remaining()) return false;
		_pos += n;
		return true;
	}
	bool bytes(uint32 n, ByteBuffer &value) {
		if (n > remaining()) return false;
		value = ByteBuffer(_bytes.data() + _pos, n);
		_pos += n;
		return true;
	}
	bool one(byte &value) {
		if (!remaining()) return false;
		value = _bytes[_pos++];
		return true;
	}
	bool word(uint32 &value) {
		if (remaining() < 4) return false;
		value = READ_LE_UINT32(_bytes.data() + _pos);
		_pos += 4;
		return true;
	}
	bool string(Common::String &value) {
		uint32 size;
		if (!word(size) || !size || size > kMaxStringBytes || size > remaining()) return false;
		const byte *data = _bytes.data() + _pos;
		if (!validUtf8(data, size)) return false;
		value = Common::String((const char *)data, size);
		_pos += size;
		return true;
	}
private:
	const ByteBuffer &_bytes;
	uint32 _pos;
};

bool flatTypedName(const Common::String &name, const char *suffix) {
	const uint suffixLength = strlen(suffix);
	return name.size() > suffixLength && name.hasSuffixIgnoreCase(suffix) &&
	       Internal::isFlatResourceName(name.substr(0, name.size() - suffixLength));
}
} // namespace

bool SceneReader::parse(const ByteBuffer &bytes, SceneDefinition &result, Diagnostic &error) {
	error.clear();
	if (bytes.size() > kMaxSceneBytes) return fail(error, "scene_size", "Scene exceeds read limit");
	if (bytes.size() < 4 || memcmp(bytes.data(), "ERTM", 4))
		return fail(error, "unsupported_scene", "Expected ERTM scene header");
	Cursor c(bytes);
	c.skip(4);
	uint32 headers;
	if (!c.word(headers)) return fail(error, "truncated_scene", "Missing type header count");
	if (headers < 6 || headers > kMaxHeaders || headers > c.remaining() / 12)
		return fail(error, "unsupported_scene", "Unsupported type header table");
	SceneDefinition parsed;
	c.bytes(headers * 12, parsed.typeHeaderBytes);
	byte visibility;
	if (!c.one(visibility))
		return fail(error, "truncated_scene", "Missing initial scene visibility flag");
	if (visibility != '0' && visibility != '1')
		return fail(error, "invalid_scene_visibility", "Expected ASCII 0 or 1 for initial scene visibility");
	parsed.initiallyHidden = visibility == '1';
	if (!c.string(parsed.filename) || !flatTypedName(parsed.filename, ".scene"))
		return fail(error, "invalid_scene_name", "Invalid internal scene filename");
	uint32 parentCount;
	if (!c.word(parentCount)) return fail(error, "truncated_scene", "Missing parent count");
	if (parentCount > 2) return fail(error, "scene_count", "Unsupported parent count");
	for (uint32 i = 0; i < parentCount; ++i) {
		Common::String name;
		if (!c.string(name) || !flatTypedName(name, ".scene"))
			return fail(error, "invalid_scene_name", "Invalid parent scene filename");
		parsed.parentFilenames.push_back(name);
	}
	if (!c.bytes(17, parsed.opaqueField)) return fail(error, "truncated_scene", "Missing opaque scene field");
	uint32 bodyStart = c.pos(), bodyLength;
	if (!c.word(bodyLength) || bodyLength < 8 || bodyLength != bytes.size() - bodyStart)
		return fail(error, "scene_length", "Declared scene body does not reach exact EOF");
	uint32 count;
	// The shortest supported record has a one-byte name and a four-byte
	// empty inline block: 4 + 1 + 12 + 4 = 21 bytes.
	if (!c.word(count) || count > kMaxAgents || count > c.remaining() / 21)
		return fail(error, "scene_count", "Unsupported or truncated agent table");
	for (uint32 i = 0; i < count; ++i) {
		SceneAgent agent;
		if (!c.string(agent.name)) return fail(error, "invalid_agent_name", "Invalid or truncated agent name");
		for (uint j = 0; j < parsed.agents.size(); ++j)
			if (agent.name.equalsIgnoreCase(parsed.agents[j].name))
				return fail(error, "duplicate_agent", agent.name);
		uint32 first, second, third;
		if (!c.word(first) || !c.word(second) || !c.word(third))
			return fail(error, "truncated_scene", "Missing agent record fields");
		if (first != 1 || (second != 1 && second != 257) || third > 3)
			return fail(error, "unsupported_scene", "Unsupported agent record variant");
		agent.recordFields[0] = first;
		agent.recordFields[1] = second;
		agent.recordFields[2] = third;
		for (uint32 j = 0; j < third; ++j) {
			Common::String name;
			if (!c.string(name) || !flatTypedName(name, ".prop"))
				return fail(error, "invalid_property_name", "Invalid property resource");
			agent.propertyResources.push_back(name);
		}
		uint32 inlineStart = c.pos(), inlineLength;
		if (!c.word(inlineLength) || inlineLength < 4 || inlineLength > kMaxInlineBytes ||
		    !c.bytes(inlineLength - 4, agent.inlineBytes))
			return fail(error, "scene_length", "Inline block exceeds scene body");
		if (c.pos() - inlineStart != inlineLength)
			return fail(error, "scene_length", "Invalid inline block length");
		parsed.agents.push_back(agent);
	}
	if (c.remaining()) return fail(error, "unsupported_scene", "Unsupported trailing scene data");
	result = parsed;
	return true;
}

namespace {
bool loadRaw(const ResourceStore &resources, const Common::String &name, SceneDefinition &result,
             Diagnostic &error, uint32 &remainingBytes) {
	Common::String filename = name;
	if (filename.hasSuffixIgnoreCase(".scene")) filename.chop(6);
	filename += ".scene";
	if (!flatTypedName(filename, ".scene")) {
		error.clear();
		error.resource = filename;
		return fail(error, "invalid_scene_name", "Expected a flat scene name");
	}
	ByteBuffer bytes;
	Common::String archive;
	const uint32 limit = MIN(remainingBytes, kMaxSceneBytes);
	if (!resources.read(Common::Path(filename), bytes, archive, error, limit)) {
		if (limit < kMaxSceneBytes && error.code == "member_size")
			return fail(error, "scene_parent_budget", "Scene graph exceeds byte limit");
		return false;
	}
	remainingBytes -= bytes.size();
	SceneDefinition parsed;
	if (!SceneReader::parse(bytes, parsed, error)) {
		error.resource = filename;
		return false;
	}
	if (!parsed.filename.equalsIgnoreCase(filename)) {
		error.clear();
		error.resource = filename;
		return fail(error, "scene_name_mismatch", "Internal filename differs from requested member");
	}
	result = parsed;
	return true;
}

struct ResolveBudget {
	uint32 remainingBytes = 16 * 1024 * 1024;
	uint remainingFiles = 32;
};

void readJointNames(const ResourceStore &resources, const SceneAgent &parent,
                    uint &remainingSources, Common::Array<uint64> &names) {
	const uint64 skeletonKey = Preferences::hash("Skeleton File", 13);
	Diagnostic error;
	PropertySet properties;
	if (!SceneInlineReader::overrides(parent, properties, error))
		return;
	for (const auto &name : parent.propertyResources) {
		if (properties.entries.contains(skeletonKey))
			break;
		if (!remainingSources)
			return;
		--remainingSources;
		if (!PropertySetReader::load(resources, name, properties, error))
			return;
	}
	auto entry = properties.entries.find(skeletonKey);
	if (entry == properties.entries.end() || !remainingSources)
		return;
	const auto &value = entry->_value;
	if (value.type != PropertyValue::kSkeletonHandle || value.string.empty())
		return;
	--remainingSources;
	Skeleton skeleton;
	ByteBuffer bytes;
	Common::String archive;
	if (!resources.read(Common::Path(value.string), bytes, archive, error, 256 * 1024) ||
	    !SkeletonReader::parse(bytes, skeleton, error))
		return;
	for (const auto &joint : skeleton.joints)
		names.push_back(joint.name);
}

typedef Common::HashMap<Common::String, const SceneAgent *,
                        Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> AgentIndex;

bool emptyInline(const ByteBuffer &bytes) {
	return bytes.empty() || (bytes.size() == 4 && READ_LE_UINT32(bytes.data()) == 0);
}

bool resolve(const ResourceStore &resources, const Common::String &name, SceneDefinition &result,
             Diagnostic &error, Common::Array<Common::String> &ancestors, ResolveBudget &budget) {
	Common::String filename = name;
	if (!filename.hasSuffixIgnoreCase(".scene"))
		filename += ".scene";
	error.resource = filename;
	for (const auto &ancestor : ancestors) {
		if (ancestor.equalsIgnoreCase(filename))
			return fail(error, "scene_parent_cycle", "Repeated scene in parent chain");
	}
	if (ancestors.size() >= 16 || !budget.remainingFiles)
		return fail(error, "scene_parent_budget", "Scene graph exceeds depth or file limit");
	--budget.remainingFiles;
	SceneDefinition child;
	if (!loadRaw(resources, filename, child, error, budget.remainingBytes))
		return false;

	SceneDefinition parents[2];
	AgentIndex inherited;
	ancestors.push_back(filename);
	for (uint i = 0; i < child.parentFilenames.size(); ++i) {
		if (!resolve(resources, child.parentFilenames[i], parents[i], error, ancestors, budget))
			return false;
	}
	ancestors.pop_back();
	for (uint i = 0; i < child.parentFilenames.size(); ++i) {
		for (const auto &agent : parents[i].agents) {
			auto previous = inherited.find(agent.name);
			if (previous == inherited.end()) {
				inherited[agent.name] = &agent;
			} else if (previous->_value->inlineBytes != agent.inlineBytes ||
			           previous->_value->inheritedInline != agent.inheritedInline ||
			           previous->_value->propertyResources != agent.propertyResources ||
			           memcmp(previous->_value->recordFields, agent.recordFields, sizeof(agent.recordFields))) {
				error.resource = filename;
				return fail(error, "scene_parent_conflict", agent.name);
			}
		}
	}
	for (auto &agent : child.agents) {
		auto match = inherited.find(agent.name);
		if (match == inherited.end())
			continue;
		const SceneAgent *parent = match->_value;
		inherited.erase(agent.name);
		// A derived agent may add a module and override only some inline keys.
		// Preserve direct sources first, in their authored priority order.
		for (const auto &source : parent->propertyResources) {
			bool found = false;
			for (const auto &local : agent.propertyResources)
				found |= source.equalsIgnoreCase(local);
			if (!found)
				agent.propertyResources.push_back(source);
		}
		agent.inheritedInline = parent->inheritedInline;
		if (emptyInline(agent.inlineBytes))
			agent.inlineBytes = parent->inlineBytes;
		else if (!emptyInline(parent->inlineBytes))
			agent.inheritedInline.push_back(parent->inlineBytes);
	}
	// Some actors are authored only in the base scene. Append them in
	// declaration order, once each, after the child's explicit overrides.
	if (inherited.size() > kMaxAgents - child.agents.size())
		return fail(error, "scene_parent_budget", "Resolved scene exceeds agent limit");
	for (uint i = 0; i < child.parentFilenames.size(); ++i) {
		for (const auto &agent : parents[i].agents) {
			if (inherited.contains(agent.name)) {
				child.agents.push_back(agent);
				inherited.erase(agent.name);
			}
		}
	}
	result = Common::move(child);
	return true;
}
} // namespace

bool SceneReader::load(const ResourceStore &resources, const Common::String &name,
                       SceneDefinition &result, Diagnostic &error) {
	uint32 remainingBytes = kMaxSceneBytes;
	return loadRaw(resources, name, result, error, remainingBytes);
}

bool SceneReader::loadResolved(const ResourceStore &resources, const Common::String &name,
                               SceneDefinition &result, Diagnostic &error) {
	error.clear();
	Common::Array<Common::String> ancestors;
	ResolveBudget budget;
	if (!resolve(resources, name, result, error, ancestors, budget))
		return false;

	// A parent may itself be waiting for a joint. Read its skeleton only
	// after its own link has been verified, regardless of declaration order.
	struct Attachment {
		uint child;
		uint64 joint;
	};
	Common::HashMap<Common::String, Common::Array<Attachment>,
	                Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> children;
	AgentIndex sceneAgents;
	for (const auto &agent : result.agents)
		sceneAgents[agent.name] = &agent;
	Common::Array<uint> ready;
	for (uint i = 0; i < result.agents.size(); ++i) {
		SceneInlineTransform candidate;
		if (!SceneInlineReader::attachmentCandidate(result.agents[i], candidate)) {
			ready.push_back(i);
			continue;
		}
		if (sceneAgents.contains(candidate.parentName)) {
			children[candidate.parentName].push_back({i, candidate.symbol});
		} else {
			bool lightModule = false;
			for (const auto &resource : result.agents[i].propertyResources)
				lightModule |= resource.equalsIgnoreCase("light.prop");
			if (!lightModule) {
				children[candidate.parentName].push_back({i, candidate.symbol});
				continue;
			}
			// A scene can retain light records after omitting their authored rig parent.
			// Keep these unbound; present parents still require a verified joint.
			result.agents[i]._externalParentMissing = true;
			ready.push_back(i);
		}
	}

	// Each actor has at most one parent and enters the queue at most once.
	// Cycles and unverified joints on present parents remain unbound and fail
	// on inline access, preserving the opaque scene reader's error contract.
	uint remainingSources = 32;
	for (uint i = 0; i < ready.size() && remainingSources; ++i) {
		const SceneAgent &parent = result.agents[ready[i]];
		auto dependents = children.find(parent.name);
		if (dependents == children.end())
			continue;
		Common::Array<uint64> names;
		readJointNames(resources, parent, remainingSources, names);
		const uint64 parentSymbol = Preferences::hash(parent.name.c_str(), parent.name.size());
		for (const auto &link : dependents->_value) {
			if (Common::find(names.begin(), names.end(), link.joint) == names.end())
				continue;
			SceneAgent &agent = result.agents[link.child];
			agent.attachmentJoint = link.joint;
			agent._verifiedJoint = link.joint;
			agent._attachmentParent = parentSymbol;
			ready.push_back(link.child);
		}
	}
	return true;
}

} // End of namespace Telltale
