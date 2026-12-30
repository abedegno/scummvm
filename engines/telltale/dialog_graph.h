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

#ifndef TELLTALE_DIALOG_GRAPH_H
#define TELLTALE_DIALOG_GRAPH_H

#include "telltale/property_sets.h"

namespace Telltale {

struct DialogProperty {
	Common::String agent;
	uint64 key = 0;
	PropertyValue value;
	bool negate = false;
};

struct DialogGroup {
	uint32 mode = 1, childMode = 1;
	Common::Array<DialogProperty> properties;
	Common::Array<DialogGroup> children;

	bool empty() const { return properties.empty() && children.empty(); }
};

struct DialogNode {
	uint32 id = 0;
	DialogGroup conditions, actions;
	Common::String beginScript, endScript;
};

struct DialogConversation : DialogNode {
	Common::String name, idleChore;
	Common::Array<uint32> branches;
};

struct DialogBranch : DialogNode {
	Common::String name, idleChore;
	Common::Array<uint32> choices, enter, exit;
};

struct DialogItem : DialogNode {
	Common::String playbackEndScript(const Common::String &filename) const;

	Common::String name, backgroundChore, destination;
	uint32 displayId = 0, transition = 0;
	Common::Array<uint32> exchangeIds;
	uint32 mode = 0;
	bool flag = true;
	uint64 symbol = 0;
};

struct DialogExchange : DialogNode {
	Common::String chore, destination;
	uint32 displayId = 0, transition = 0;
	Common::Array<uint32> languageIds;
};

struct DialogPlan {
	uint32 itemId = 0, exchangeId = 0;
	uint64 symbol = 0;
	Common::String backgroundChore, beginScript, endScript, chore;
	Common::String exchangeBegin, exchangeEnd, destination;
	uint32 displayId = 0, transition = 0;
	Common::Array<DialogProperty> actions;
	// Dialog order, including repeated IDs. Playback times belong to the chore.
	Common::Array<uint32> languageIds;
};

// One conversation can span multiple exchanges and waits for player
// input. All links use archive IDs. No pointers into a movable graph.
struct ConversationState {
	enum Phase { kEnter, kGreeting, kPresent, kWaiting, kFarewell, kLeave, kSwitch, kFinished };
	Phase phase = kFinished;
	uint32 root = 0, branch = 0, next = 0;
	Common::Array<uint32> history;
	Common::Array<DialogPlan> choices;
};

class DialogGraph {
public:
	bool load(const ResourceStore &store, const Common::String &filename, Diagnostic &error);
	bool parse(const ByteBuffer &bytes, const Common::String &filename, Diagnostic &error);

	// Solo items can have several conditional candidates in presentation order.
	const Common::Array<DialogItem> &items() const { return _items; }
	const DialogExchange *exchange(uint32 id) const;
	bool exists(const Common::String &name) const;
	bool textId(const Common::String &name, uint32 &out) const;

	bool startConversation(const Common::String &name, const Common::String &branch, ConversationState &state,
	                       Diagnostic &error) const;
	// Each step yields one playback plan, a list of choices, or completion.
	// A positive response selects a previously presented one-based choice.
	bool advance(ConversationState &state, uint response, const PropertySet &logic, uint32 draw,
	             Common::HashMap<uint32, uint32> &previous, DialogPlan &plan, Diagnostic &error) const;
	Common::String idleChore(const ConversationState &state) const;

	// Only the unambiguous single-exchange path has a playback plan.
	bool plan(const Common::String &name, DialogPlan &out, Diagnostic &error) const;
	// Resolve conditional solo candidates using the current game logic.
	bool select(const Common::String &name, const PropertySet &logic, uint32 draw, uint32 previous,
	            DialogPlan &out, Diagnostic &error) const;

private:
	friend class ScriptAudit;
	class Reader;

	void buildPlan(const DialogItem &item, const DialogExchange &entry, DialogPlan &out) const;
	uint32 findBranch(uint root, const Common::String &name) const;
	bool candidate(const DialogItem &item, const PropertySet &logic, uint32 draw, uint32 previous,
	               DialogPlan &out, Diagnostic &error) const;

	Common::String _filename;
	Common::Array<DialogItem> _items;
	uint _soloCount = 0; // Independent items precede branch-owned items in presentation order.
	Common::Array<DialogConversation> _conversations;
	Common::HashMap<uint32, DialogBranch> _branches;
	Common::HashMap<uint32, uint32> _itemIndices;
	Common::HashMap<uint32, DialogExchange> _exchanges;
	Common::HashMap<Common::String, uint32, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _texts;
};

} // End of namespace Telltale

#endif
