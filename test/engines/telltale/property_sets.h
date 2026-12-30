#include <cxxtest/TestSuite.h>
#include "test/engines/telltale/fixtures.h"
#include "telltale/property_sets.h"
#include "telltale/preferences.h"

class TelltalePropertySetTestSuite : public CxxTest::TestSuite {
	using Buffer = Telltale::ByteBuffer;
	using Set = Telltale::PropertySet;
	using Reader = Telltale::PropertySetReader;
	class Store : public Telltale::ResourceStore { public: using ResourceStore::mount; };
	static void word(Buffer &b, uint32 n) { TelltaleFixtures::word(b, n); }
	static void symbol(Buffer &b, uint64 n) {
		byte p[8]; WRITE_LE_UINT64(p, n); b.push_back(Buffer(p, 8));
	}
	static uint64 hash(const char *s) { return Telltale::Preferences::hash(s, strlen(s)); }
	static void string(Buffer &b, const char *s) {
		word(b, strlen(s)); b.push_back(Buffer((const byte *)s, strlen(s)));
	}
	static Buffer member(const char *parent = nullptr, uint32 count = 1, uint64 first = 1, const char *secondParent = nullptr) {
		Buffer b((const byte *)"ERTM", 4);
		word(b, 3);
		symbol(b, hash("PropertySet")); word(b, 0x4a2ac9d7);
		symbol(b, hash("Flags")); word(b, 0x1d4adba7);
		symbol(b, hash("Symbol")); word(b, 0x8472f3d3);
		word(b, 1); word(b, 0); word(b, parent ? (secondParent ? 2 : 1) : 0);
		if (parent) string(b, parent);
		if (secondParent) string(b, secondParent);
		uint block = b.size(); word(b, 0); word(b, 1);
		symbol(b, hash("int")); word(b, count);
		for (uint32 i = 0; i < count; ++i) { symbol(b, first + i); word(b, i); }
		WRITE_LE_UINT32(b.data() + block, b.size() - block);
		return b;
	}
	static Buffer archive(const char *a, const Buffer &aa, const char *b, const Buffer &bb) {
		Buffer table, out;
		word(table, 0); word(table, 2);
		TelltaleFixtures::record(table, a, 0, aa.size());
		TelltaleFixtures::record(table, b, aa.size(), bb.size());
		for (uint32 v : {7u, 0u, 2u, 1u, 0u, (uint32)(aa.size() + bb.size()), 0u, 0u, 1u, 1u, 1u, (uint32)table.size()}) word(out, v);
		out.push_back(table); out.push_back(aa); out.push_back(bb);
		return out;
	}
	static Buffer archive3(const Buffer &root, const Buffer &left, const Buffer &right) {
		Buffer table, out;
		word(table, 0); word(table, 3);
		TelltaleFixtures::record(table, "root.prop", 0, root.size());
		TelltaleFixtures::record(table, "left.prop", root.size(), left.size());
		TelltaleFixtures::record(table, "right.prop", root.size() + left.size(), right.size());
		for (uint32 v : {7u, 0u, 2u, 1u, 0u, (uint32)(root.size() + left.size() + right.size()), 0u, 0u, 1u, 1u, 1u, (uint32)table.size()}) word(out, v);
		out.push_back(table); out.push_back(root); out.push_back(left); out.push_back(right);
		return out;
	}
	static Buffer uiMember(const char *parent, int priority, bool save, const char *handle, bool color) {
		Buffer b((const byte *)"ERTM", 4);
		word(b, color ? 4 : 3);
		symbol(b, hash("PropertySet")); word(b, 0x4a2ac9d7);
		symbol(b, hash("Flags")); word(b, 0x1d4adba7);
		symbol(b, hash("Symbol")); word(b, 0x8472f3d3);
		if (color) { symbol(b, hash("Color")); word(b, 0xbda12e25); }
		word(b, 1); word(b, 0); word(b, parent ? 1 : 0);
		if (parent) string(b, parent);
		uint block = b.size();
		word(b, 0); word(b, color ? 6 : 5);
		symbol(b, hash("int")); word(b, 1); symbol(b, 1); word(b, priority);
		symbol(b, hash("bool")); word(b, 1); symbol(b, 2); b.push_back(save ? '1' : '0');
		const char *handles[] = {"Handle<Chore>", "Handle<InputMapper>", "Handle<WalkBoxes>"};
		for (uint i = 0; i < ARRAYSIZE(handles); ++i) {
			symbol(b, hash(handles[i])); word(b, 1); symbol(b, 3 + i); string(b, handle);
		}
		if (color) {
			symbol(b, hash("Color")); word(b, 1); symbol(b, 6);
			for (uint32 bits : {0x3f800000u, 0xbf000000u, 0x40000000u, 0x3e800000u}) word(b, bits);
		}
		WRITE_LE_UINT32(b.data() + block, b.size() - block);
		return b;
	}
	static Buffer alignmentMember() {
		Buffer b((const byte *)"ERTM", 4);
		word(b, 4);
		symbol(b, hash("PropertySet")); word(b, 0x4a2ac9d7);
		symbol(b, hash("Flags")); word(b, 0x1d4adba7);
		symbol(b, hash("Symbol")); word(b, 0x8472f3d3);
		symbol(b, 0x4dc6f34a18fb8b3eULL); word(b, 0xc540c5fc);
		word(b, 1); word(b, 0); word(b, 0);
		word(b, 32); word(b, 1);
		symbol(b, 0x4dc6f34a18fb8b3eULL); word(b, 1);
		symbol(b, 0x1234); word(b, 0xfffffffe);
		return b;
	}
	static Buffer dialogMember() {
		Buffer base = uiMember(nullptr, 1, false, "", true);
		Buffer b(base.data(), 56);
		WRITE_LE_UINT32(b.data() + 4, 5);
		symbol(b, 0x4dc6f34a18fb8b3eULL); word(b, 0xc540c5fc);
		b.push_back(Buffer(base.data() + 56, base.size() - 56));
		symbol(b, hash("TextAlignmentType")); word(b, 1); symbol(b, 7); word(b, 0xfffffffe);
		WRITE_LE_UINT32(b.data() + 80, b.size() - 80);
		WRITE_LE_UINT32(b.data() + 84, 7);
		return b;
	}
	static Buffer arrowMember(bool renderable, const char *mesh = "ui_dialog_arrowscroll.d3dmesh") {
		Buffer b((const byte *)"ERTM", 4);
		word(b, renderable ? 5 : 3);
		symbol(b, hash("PropertySet")); word(b, 0x4a2ac9d7);
		symbol(b, hash("Flags")); word(b, 0x1d4adba7);
		symbol(b, hash("Symbol")); word(b, 0x8472f3d3);
		if (renderable) {
			symbol(b, 0x037e2fee893983c9ULL); word(b, 0xefc83bdc);
			symbol(b, 0xe89ebe3cd9fbd25aULL); word(b, 0x7d7db64f);
		}
		word(b, 1); word(b, 0x100); word(b, renderable ? 0 : 2);
		if (!renderable) { string(b, "left.prop"); string(b, "right.prop"); }
		uint block = b.size(); word(b, 0); word(b, renderable ? 5 : 2);
		symbol(b, hash("bool")); word(b, 1); symbol(b, 0xcd4bc42ef3d8cdb0ULL); b.push_back(renderable ? '1' : '0');
		symbol(b, hash("Handle<D3DMesh>")); word(b, 1); symbol(b, 0x7adb4e5a5b3636aaULL); string(b, renderable ? "" : mesh);
		if (renderable) {
			symbol(b, 0x037e2fee893983c9ULL); word(b, 1); symbol(b, 0x101); word(b, 3);
			symbol(b, 0xe89ebe3cd9fbd25aULL); word(b, 1); symbol(b, 0x102); word(b, 0);
			symbol(b, hash("Map<String,String,less<String>>")); word(b, 2);
			symbol(b, 0x103); word(b, 0); symbol(b, 0x104); word(b, 0);
		}
		WRITE_LE_UINT32(b.data() + block, b.size() - block);
		return b;
	}
	static Buffer menuMember(const char *parent, const char *type, uint64 key, const Buffer &payload, uint32 flags = 0) {
		Buffer b((const byte *)"ERTM", 4);
		word(b, type ? 3 : 2);
		symbol(b, hash("PropertySet")); word(b, 0x4a2ac9d7);
		symbol(b, hash("Flags")); word(b, 0x1d4adba7);
		if (type) {
			symbol(b, hash("Symbol")); word(b, 0x8472f3d3);
		}
		word(b, 1); word(b, flags); word(b, parent ? 1 : 0);
		if (parent)
			string(b, parent);
		word(b, type ? 28 + payload.size() : 8); word(b, type ? 1 : 0);
		if (type) {
			symbol(b, hash(type)); word(b, 1); symbol(b, key);
			b.push_back(payload);
		}
		return b;
	}
	static Buffer textureMember(const char *source, const char *replacement, uint32 pairs = 1) {
		Buffer payload;
		word(payload, pairs);
		if (pairs) {
			string(payload, source);
			string(payload, replacement);
		}
		if (pairs == 2) {
			string(payload, "c.d3dtx");
			string(payload, "d.d3dtx");
		}
		return menuMember("right.prop", "Map<String,String,less<String>>", hash("Render Texture Overrides"), payload);
	}
public:
	static Buffer compound(uint64 extra, uint32 version, uint64 group, const Buffer &value) {
		Buffer base = menuMember(nullptr, "int", 25, value);
		Buffer b(base.data(), 44);
		WRITE_LE_UINT32(b.data() + 4, 4);
		symbol(b, extra);
		word(b, version);
		b.push_back(Buffer(base.data() + 44, base.size() - 44));
		WRITE_LE_UINT64(b.data() + 76, group);
		return b;
	}

	void test_window_bounds_and_dialog_choice() {
		Set out;
		Telltale::Diagnostic error;
		Buffer value;
		word(value, 0);
		const uint64 choice = 0xd5c86012bf6b91caULL;
		TS_ASSERT(Reader::parse(compound(choice, 0xd4dc7782, choice, value), out, error));
		TS_ASSERT(!Reader::parse(compound(choice, 0xd4dc7783, choice, value), out, error));
		word(value, 10);
		word(value, 50);
		word(value, 30);
		const uint64 rect = hash("Rect");
		TS_ASSERT(Reader::parse(compound(rect, 0xcb8abb04, rect, value), out, error));
		TS_ASSERT(out.entries.contains(25));
		if (out.entries.contains(25))
			TS_ASSERT_EQUALS(out.entries[25].rect[2], 50);
	}

	void test_look_at_limits_array_is_bounded_and_finite() {
		Set out;
		Telltale::Diagnostic error;
		const uint64 element = 0x599c62c7a01a35e3ULL;
		const uint64 array = 0xb5d28db9aa796f18ULL;
		Buffer values;
		word(values, 1);
		for (uint i = 0; i < 6; ++i)
			word(values, 0x3f000000);
		TS_ASSERT(Reader::parse(compound(element, 0x9146fcaa, array, values), out, error));
		TS_ASSERT(!Reader::parse(compound(array, 0x9146fcaa, array, values), out, error));
		for (uint32 count : {0u, 2u, 0xffffffffu}) {
			WRITE_LE_UINT32(values.data(), count);
			TS_ASSERT(!Reader::parse(compound(element, 0x9146fcaa, array, values), out, error));
		}
		WRITE_LE_UINT32(values.data(), 1);
		WRITE_LE_UINT32(values.data() + 8, 0x7fc00000);
		TS_ASSERT(!Reader::parse(compound(element, 0x9146fcaa, array, values), out, error));
		TS_ASSERT(out.entries.contains(25));
		if (out.entries.contains(25))
			TS_ASSERT_EQUALS(out.entries[25].limits.size(), 6u);
	}

	void test_character_arrays_and_property_references() {
		using Value = Telltale::PropertyValue;
		Set out;
		Telltale::Diagnostic error;
		Buffer values;
		word(values, 2);
		string(values, "left");
		string(values, "right");
		Buffer member = menuMember(nullptr, "DCArray<String>", 18, values);
		TS_ASSERT(Reader::parse(member, out, error));
		if (out.entries.contains(18)) {
			const Value &value = out.entries[18];
			TS_ASSERT_EQUALS(value.strings.size(), 2u);
			if (value.strings.size() == 2)
				TS_ASSERT_EQUALS(value.strings[1], "right");
		}
		for (uint32 count : {0u, 1u, 3u, 0xffffffffu}) {
			WRITE_LE_UINT32(values.data(), count);
			TS_ASSERT(!Reader::parse(menuMember(nullptr, "DCArray<String>", 18, values), out, error));
		}
		Buffer reference;
		string(reference, "look.prop");
		TS_ASSERT(Reader::parse(menuMember(nullptr, "Handle<PropertySet>", 19, reference), out, error));
		for (const char *name : {"path/file.prop", ".foo.prop", "unknown.txt"}) {
			Buffer bad;
			string(bad, name);
			TS_ASSERT(!Reader::parse(menuMember(nullptr, "Handle<PropertySet>", 19, bad), out, error));
		}
		TS_ASSERT(out.entries.contains(19));
		if (out.entries.contains(19))
			TS_ASSERT_EQUALS(out.entries[19].string, "look.prop");
	}

	void test_idle_animation_pair_requires_its_descriptor() {
		Set out;
		Telltale::Diagnostic error;
		for (bool chore : {false, true}) {
			Buffer payload;
			string(payload, chore ? "" : "idle.anm");
			string(payload, chore ? "pose.chore" : "");
			const Buffer base = menuMember(nullptr, "AnimOrChore", 13, payload);
			TS_ASSERT(!Reader::parse(base, out, error));
			Buffer good(base.data(), 44);
			WRITE_LE_UINT32(good.data() + 4, 4);
			symbol(good, hash("AnimOrChore"));
			word(good, 0xe1bc3af9);
			good.push_back(Buffer(base.data() + 44, base.size() - 44));
			TS_ASSERT(Reader::parse(good, out, error));
			TS_ASSERT(out.entries.contains(13));
			if (out.entries.contains(13)) {
				TS_ASSERT_EQUALS(out.entries[13].string, chore ? "" : "idle.anm");
				TS_ASSERT_EQUALS(out.entries[13].secondary, chore ? "pose.chore" : "");
			}
			Buffer bad = good;
			bad[52] ^= 1;
			TS_ASSERT(!Reader::parse(bad, out, error));
			bad = good;
			bad.pop_back();
			WRITE_LE_UINT32(bad.data() + 68, bad.size() - 68);
			TS_ASSERT(!Reader::parse(bad, out, error));
		}
	}

	void test_sound_arrays_and_material_overrides() {
		Set out;
		Telltale::Diagnostic error;
		Buffer clips;
		word(clips, 2);
		string(clips, "first.wav");
		string(clips, "second.wav");
		TS_ASSERT(Reader::parse(menuMember(nullptr, "DCArray<Handle<SoundData>>", 77, clips), out, error));
		clips.back() = 'b';
		TS_ASSERT(!Reader::parse(menuMember(nullptr, "DCArray<Handle<SoundData>>", 77, clips), out, error));
		TS_ASSERT(out.entries.contains(77));
		const uint64 key = hash("Render Texture Overrides");
		TS_ASSERT(Reader::parse(textureMember("a.d3dtx", "b.d3dtx", 2), out, error));
		TS_ASSERT(!Reader::parse(textureMember("C.d3dtx", "b.d3dtx", 2), out, error));
		TS_ASSERT(out.entries.contains(key));
		if (out.entries.contains(key))
			TS_ASSERT_EQUALS(out.entries[key].textureOverrides.size(), 2u);
	}

	void test_texture_handles_require_flat_asset_names() {
		Set out;
		Telltale::Diagnostic error;
		const uint64 key = hash("Cursor Texture");
		for (const char *name : {"point.d3dtx", "../point.d3dtx", "point.png", "bad\\asset.d3dtx"}) {
			Buffer value;
			string(value, name);
			Buffer member = menuMember("parent.prop", "Handle<T3Texture>", key, value);
			TS_ASSERT_EQUALS(Reader::parse(member, out, error), !strcmp(name, "point.d3dtx"));
		}
		TS_ASSERT(out.entries.contains(key));
		if (out.entries.contains(key))
			TS_ASSERT_EQUALS(out.entries[key].string, "point.d3dtx");
	}
	void test_texture_override_replaces_empty_parent_map_and_survives_parent_only_child() {
		const uint64 key = hash("Render Texture Overrides");
		TS_ASSERT_EQUALS(key, 0xb8a89c5795211d06ULL);
		TS_ASSERT_EQUALS(hash("Map<String,String,less<String>>"), 0x4f1b64d81fc60325ULL);
		Buffer base = arrowMember(true);
		WRITE_LE_UINT64(base.data() + base.size() - 12, key);
		Buffer child = textureMember("Old_Button.d3dtx", "New-Button.D3DTX");
		Buffer alias = menuMember("left.prop", nullptr, 0, Buffer());
		Buffer mounted = archive3(alias, child, base);
		Store store; Telltale::Diagnostic error; Set out;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 6u);
		TS_ASSERT(out.entries.contains(key));
		if (!out.entries.contains(key)) return;
		const Telltale::PropertyValue &value = out.entries[key];
		TS_ASSERT_EQUALS(value.type, Telltale::PropertyValue::kTextureOverrides);
		TS_ASSERT_EQUALS(value.textureOverrides.size(), 1u);
		if (value.textureOverrides.size() == 1) {
			TS_ASSERT_EQUALS(value.textureOverrides[0].source, "Old_Button.d3dtx");
			TS_ASSERT_EQUALS(value.textureOverrides[0].replacement, "New-Button.D3DTX");
		}
	}
	void test_rejects_unverified_or_malformed_texture_overrides_transactionally() {
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(member("leaf.prop", 1, 99), out, error));
		for (const char *invalid : {"", ".d3dtx", "../bad.d3dtx", "x\\y.d3dtx", "bad.png", ".hidden.d3dtx", "a.d3d\x80x"}) {
			TS_ASSERT(!Reader::parse(textureMember(invalid, "b.d3dtx"), out, error));
			TS_ASSERT(!Reader::parse(textureMember("a.d3dtx", invalid), out, error));
		}
		const Buffer good = textureMember("a.d3dtx", "b.d3dtx");
		const uint block = 56 + 4 + strlen("right.prop");
		Buffer bad = good;
		WRITE_LE_UINT64(bad.data() + block + 20, 1);
		TS_ASSERT(!Reader::parse(bad, out, error));
		Buffer wrongType;
		string(wrongType, "a.d3dtx");
		TS_ASSERT(!Reader::parse(menuMember("right.prop", "String", hash("Render Texture Overrides"), wrongType), out, error));
		for (uint32 count : {0u, 3u, 0xffffffffu})
			TS_ASSERT(!Reader::parse(textureMember("a.d3dtx", "b.d3dtx", count), out, error));
		const Common::String tooLong = Common::String(250, 'a') + ".d3dtx";
		TS_ASSERT(!Reader::parse(textureMember(tooLong.c_str(), "b.d3dtx"), out, error));
		TS_ASSERT(!Reader::parse(textureMember("a.d3dtx", tooLong.c_str()), out, error));
		bad = good;
		WRITE_LE_UINT32(bad.data() + 48, 0x100);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good;
		bad[block + 36] = 0;
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good;
		WRITE_LE_UINT32(bad.data() + block + 32, 256);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good;
		bad.push_back(0);
		WRITE_LE_UINT32(bad.data() + block, bad.size() - block);
		TS_ASSERT(!Reader::parse(bad, out, error));
		for (uint i = block + 28; i < good.size(); ++i) {
			bad = Buffer(good.data(), i);
			WRITE_LE_UINT32(bad.data() + block, i - block);
			TS_ASSERT(!Reader::parse(bad, out, error));
		}
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		TS_ASSERT(out.entries.contains(99));
		TS_ASSERT_EQUALS(out.parents.size(), 1u);
	}
	void test_two_descriptors_allow_inheritance_without_local_groups() {
		Set out; Telltale::Diagnostic error;
		Buffer alias = menuMember("leaf.prop", nullptr, 0, Buffer());
		TS_ASSERT(Reader::parse(alias, out, error));
		TS_ASSERT(Reader::parse(menuMember(nullptr, nullptr, 0, Buffer()), out, error));
		TS_ASSERT(out.parents.empty() && out.entries.empty());
		Buffer two(alias.data(), 44);
		WRITE_LE_UINT32(two.data() + 40, 2);
		string(two, "base.prop");
		two.push_back(Buffer(alias.data() + 44, alias.size() - 44));
		TS_ASSERT(Reader::parse(two, out, error));
		TS_ASSERT_EQUALS(out.parents.size(), 2u);
		TS_ASSERT(Reader::parse(alias, out, error));
		TS_ASSERT(!Reader::parse(menuMember("leaf.prop", nullptr, 0, Buffer(), 0x100), out, error));
		Buffer withEntries = member("leaf.prop");
		Buffer bad(withEntries.data(), 32);
		WRITE_LE_UINT32(bad.data() + 4, 2);
		bad.push_back(Buffer(withEntries.data() + 44, withEntries.size() - 44));
		TS_ASSERT(!Reader::parse(bad, out, error));
		TS_ASSERT(out.entries.empty());
		TS_ASSERT_EQUALS(out.parents.size(), 1u);
		if (out.parents.size() == 1) TS_ASSERT_EQUALS(out.parents[0], "leaf.prop");
	}
	void test_skeleton_file_replaces_default_handle_and_rejects_unsafe_names() {
		Set out; Telltale::Diagnostic error;
		const uint64 key = hash("Skeleton File");
		TS_ASSERT_EQUALS(key, 0xdc650330e90184d5ULL);
		TS_ASSERT_EQUALS(hash("Handle<Skeleton>"), 0x823db9f90b846250ULL);
		Buffer empty, file;
		string(empty, "");
		string(file, "Scenery.skl");
		Buffer base = menuMember(nullptr, "Handle<Skeleton>", key, empty);
		Buffer child = menuMember("base.prop", "Handle<Skeleton>", key, file, 0x100);
		Buffer mounted = archive("root.prop", child, "base.prop", base);
		Store store;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT(!Reader::parse(menuMember("base.prop", "Handle<Skeleton>", 1, file, 0x100), out, error));
		TS_ASSERT(!Reader::parse(menuMember("base.prop", "String", key, file, 0x100), out, error));
		TS_ASSERT(!Reader::parse(menuMember("base.prop", "Handle<Skeleton>", key, empty, 0x100), out, error));
		TS_ASSERT(!Reader::parse(menuMember(nullptr, "Handle<Skeleton>", key, file), out, error));
		for (const char *name : {"../bad.skl", "bad.mesh", ".skl", "bad:dir.skl", "c.s\x81l"}) {
			Buffer bad;
			string(bad, name);
			TS_ASSERT(!Reader::parse(menuMember("base.prop", "Handle<Skeleton>", key, bad, 0x100), out, error));
		}
		TS_ASSERT(out.entries.contains(key));
		if (!out.entries.contains(key)) return;
		TS_ASSERT_EQUALS(out.entries[key].type, Telltale::PropertyValue::kSkeletonHandle);
		TS_ASSERT_EQUALS(out.entries[key].string, "Scenery.skl");
	}
	void test_arrow_renderable_exact_groups_and_child_values() {
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(arrowMember(true), out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 6u);
		if (out.entries.size() != 6) return;
		TS_ASSERT_EQUALS(out.entries[0x7adb4e5a5b3636aaULL].string, "");
		TS_ASSERT_EQUALS(out.entries[0x101].integer, 3);
		TS_ASSERT_EQUALS(out.entries[0x102].integer, 0);
		TS_ASSERT(Reader::parse(arrowMember(false), out, error));
		TS_ASSERT_EQUALS(out.entries[0x7adb4e5a5b3636aaULL].string, "ui_dialog_arrowscroll.d3dmesh");
		TS_ASSERT_EQUALS(out.entries[0xcd4bc42ef3d8cdb0ULL].integer, 0);
	}
	void test_arrow_child_overrides_renderable_parent_without_parent_collision() {
		Buffer mounted = archive3(arrowMember(false), member(nullptr, 1, 0x501), arrowMember(true));
		Store store; Telltale::Diagnostic error; Set out;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 7u);
		if (out.entries.size() != 7) return;
		TS_ASSERT_EQUALS(out.entries[0xcd4bc42ef3d8cdb0ULL].integer, 0);
		TS_ASSERT_EQUALS(out.entries[0x7adb4e5a5b3636aaULL].string, "ui_dialog_arrowscroll.d3dmesh");
		TS_ASSERT_EQUALS(out.entries[0x101].integer, 3);
		TS_ASSERT_EQUALS(out.entries[0x501].integer, 0);
	}
	void test_arrow_rejects_malformed_mesh_map_and_descriptor_transactionally() {
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(member(nullptr, 1, 99), out, error));
		Buffer good = arrowMember(true);
		Buffer bad = good; WRITE_LE_UINT32(bad.data() + bad.size() - 4, 1);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; bad[64] ^= 1;
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = arrowMember(false, "../forged.d3dmesh");
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = arrowMember(false);
		WRITE_LE_UINT32(bad.data() + bad.size() - strlen("ui_dialog_arrowscroll.d3dmesh") - 4, 256);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = arrowMember(false);
		WRITE_LE_UINT64(bad.data() + 112, 0x037e2fee893983c9ULL);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good;
		WRITE_LE_UINT64(bad.data() + bad.size() - 12, READ_LE_UINT64(bad.data() + bad.size() - 24));
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = arrowMember(false); bad.pop_back();
		uint block = 56 + 4 + strlen("left.prop") + 4 + strlen("right.prop");
		WRITE_LE_UINT32(bad.data() + block, bad.size() - block);
		TS_ASSERT(!Reader::parse(bad, out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		TS_ASSERT(out.entries.contains(99));
	}
	void test_alignment_only_descriptor() {
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(alignmentMember(), out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		TS_ASSERT(out.entries.contains(0x1234));
		if (!out.entries.contains(0x1234)) return;
		TS_ASSERT_EQUALS(out.entries[0x1234].type, Telltale::PropertyValue::kTextAlignment);
		TS_ASSERT_EQUALS(out.entries[0x1234].integer, -2);
	}
	void test_alignment_only_rejects_bad_descriptor_transactionally() {
		const Buffer good = alignmentMember();
		Buffer wrongHash = good; wrongHash[44] ^= 1;
		Buffer wrongVersion = good; wrongVersion[52] ^= 1;
		Buffer wrongOrder = good;
		memcpy(wrongOrder.data() + 32, good.data() + 44, 12);
		memcpy(wrongOrder.data() + 44, good.data() + 32, 12);
		Buffer duplicate = good;
		memcpy(duplicate.data() + 44, good.data() + 32, 12);
		Buffer undeclared(good.data(), 44);
		WRITE_LE_UINT32(undeclared.data() + 4, 3);
		undeclared.push_back(Buffer(good.data() + 56, good.size() - 56));
		Buffer truncated(good.data(), 55);
		for (const Buffer *bad : {&wrongHash, &wrongVersion, &wrongOrder, &duplicate, &undeclared, &truncated}) {
			Set out; Telltale::Diagnostic error;
			TS_ASSERT(Reader::parse(member("leaf.prop", 1, 99), out, error));
			TS_ASSERT(!Reader::parse(*bad, out, error));
			TS_ASSERT_EQUALS(out.entries.size(), 1u);
			TS_ASSERT(out.entries.contains(99));
			if (out.entries.contains(99)) {
				TS_ASSERT_EQUALS(out.entries[99].type, Telltale::PropertyValue::kInt);
				TS_ASSERT_EQUALS(out.entries[99].integer, 0);
			}
			TS_ASSERT_EQUALS(out.parents.size(), 1u);
			if (out.parents.size() == 1) TS_ASSERT_EQUALS(out.parents[0], "leaf.prop");
		}
	}
	void test_dialog_alignment_and_color() {
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(dialogMember(), out, error));
		TS_ASSERT(out.entries.contains(6));
		TS_ASSERT(out.entries.contains(7));
		if (out.entries.contains(7)) {
			TS_ASSERT_EQUALS(out.entries[7].type, Telltale::PropertyValue::kTextAlignment);
			TS_ASSERT_EQUALS(out.entries[7].integer, -2);
		}
	}
	void test_dialog_malformed_preserves_output() {
		Buffer good = dialogMember();
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(member("leaf.prop", 1, 99), out, error));
		for (uint offset : {4u, 44u, 52u, 56u, 64u}) {
			Buffer bad = good; bad[offset] ^= 2;
			TS_ASSERT(!Reader::parse(bad, out, error));
		}
		Buffer bad = good; bad.pop_back();
		WRITE_LE_UINT32(bad.data() + 80, bad.size() - 80);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; WRITE_LE_UINT64(bad.data() + bad.size() - 24, hash("Color"));
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; WRITE_LE_UINT64(bad.data() + bad.size() - 12, 6);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; bad.push_back(0); WRITE_LE_UINT32(bad.data() + 80, bad.size() - 80);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = Buffer(good.data(), 56);
		bad.push_back(Buffer(good.data() + 68, good.size() - 68));
		WRITE_LE_UINT32(bad.data() + 4, 4);
		TS_ASSERT(!Reader::parse(bad, out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		TS_ASSERT(out.entries.contains(99));
		TS_ASSERT_EQUALS(out.parents.size(), 1u);
		if (out.parents.size() == 1) TS_ASSERT_EQUALS(out.parents[0], "leaf.prop");
	}
	void test_dialog_parent_wire_types_and_descriptor_sequences() {
		const char *handles[] = {"Handle<Font>", "Handle<DialogResource>", "Handle<T3Texture>"};
		const char *values[] = {"demo.font", "demo.dlg", ""};
		for (bool withColor : {false, true}) {
			Buffer base = dialogMember();
			Buffer b(base.data(), withColor ? 56 : 44);
			WRITE_LE_UINT32(b.data() + 4, withColor ? 6 : 4);
			symbol(b, hash("Vector2")); word(b, 0x6dfc6c4c);
			if (withColor) b.push_back(Buffer(base.data() + 56, 12));
			word(b, 1); word(b, 0); word(b, 0);
			uint block = b.size(); word(b, 0); word(b, 4);
			symbol(b, hash("Vector2")); word(b, 1); symbol(b, 1);
			word(b, 0x40000000); word(b, 0xbf800000);
			for (uint i = 0; i < ARRAYSIZE(handles); ++i) {
				symbol(b, hash(handles[i])); word(b, 1); symbol(b, i + 2); string(b, values[i]);
			}
			WRITE_LE_UINT32(b.data() + block, b.size() - block);
			Set out; Telltale::Diagnostic error;
			TS_ASSERT(Reader::parse(b, out, error));
			if (out.entries.size() != 4) continue;
			TS_ASSERT_EQUALS(out.entries[1].components[0], 2.0f);
			TS_ASSERT_EQUALS(out.entries[1].components[1], -1.0f);
			for (uint i = 0; i < ARRAYSIZE(handles); ++i) TS_ASSERT_EQUALS(out.entries[2+i].string, values[i]);
			Buffer bad = b; bad[withColor ? 64 : 52] ^= 1;
			TS_ASSERT(!Reader::parse(bad, out, error));
			bad = b; WRITE_LE_UINT64(bad.data() + block + 8, hash("Color"));
			if (!withColor) TS_ASSERT(!Reader::parse(bad, out, error));
			bad = b; bad.pop_back(); WRITE_LE_UINT32(bad.data() + block, bad.size() - block);
			TS_ASSERT(!Reader::parse(bad, out, error));
			bad = b; WRITE_LE_UINT32(bad.data() + bad.size() - 4, 1); bad.push_back('x');
			WRITE_LE_UINT32(bad.data() + block, bad.size() - block);
			TS_ASSERT(!Reader::parse(bad, out, error));
			TS_ASSERT_EQUALS(out.entries.size(), 4u);
		}
	}
	void test_child_replaces_inherited_integer() {
		Buffer mounted = archive("root.prop", member("leaf.prop", 2, 7), "leaf.prop", member(nullptr, 1, 8));
		Store store; Telltale::Diagnostic error; Set out;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT(out.entries.contains(8));
		if (out.entries.contains(8)) TS_ASSERT_EQUALS(out.entries[8].integer, 1);
	}
	void test_ui_chain_nearest_child_and_color() {
		Buffer base = uiMember(nullptr, 1, false, "", true);
		Buffer middle = uiMember("right.prop", 2, true, "middle", false);
		Buffer child = uiMember("left.prop", 4, false, "child", false);
		Buffer mounted = archive3(child, middle, base);
		Store store; Telltale::Diagnostic error; Set out;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::parse(base, out, error));
		if (out.entries.contains(3)) TS_ASSERT(out.entries[3].string.empty());
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 6u);
		if (out.entries.size() != 6) return;
		TS_ASSERT_EQUALS(out.entries[1].integer, 4);
		TS_ASSERT_EQUALS(out.entries[2].integer, 0);
		for (uint i = 3; i <= 5; ++i) TS_ASSERT_EQUALS(out.entries[i].string, "child");
		TS_ASSERT_EQUALS(out.entries[3].type, Telltale::PropertyValue::kChoreHandle);
		TS_ASSERT_EQUALS(out.entries[4].type, Telltale::PropertyValue::kInputMapperHandle);
		TS_ASSERT_EQUALS(out.entries[5].type, Telltale::PropertyValue::kWalkBoxesHandle);
		TS_ASSERT_EQUALS(out.entries[6].type, Telltale::PropertyValue::kColor);
		const float expected[] = {1.0f, -0.5f, 2.0f, 0.25f};
		for (uint i = 0; i < ARRAYSIZE(expected); ++i) TS_ASSERT_EQUALS(out.entries[6].components[i], expected[i]);
	}
	void test_ui_malformed_payloads() {
		Buffer good = uiMember(nullptr, 1, false, "", true);
		Set out; Telltale::Diagnostic error;
		TS_ASSERT(Reader::parse(member(nullptr, 1, 99), out, error));
		Buffer bad = good; bad[52] ^= 1;
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = Buffer(good.data(), 44);
		bad.push_back(Buffer(good.data() + 56, good.size() - 56));
		WRITE_LE_UINT32(bad.data() + 4, 3);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; bad[44] ^= 1;
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; bad.pop_back(); WRITE_LE_UINT32(bad.data() + 68, bad.size() - 68);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = uiMember(nullptr, 1, false, "", false);
		WRITE_LE_UINT32(bad.data() + bad.size() - 4, 4097);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = uiMember(nullptr, 1, false, "", false);
		WRITE_LE_UINT64(bad.data() + bad.size() - 24, hash("Handle<WalkBox>"));
		TS_ASSERT(!Reader::parse(bad, out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		TS_ASSERT(out.entries.contains(99));
	}
	void test_two_parent_289_key_merge() {
		Buffer mounted = archive3(member("left.prop", 1, 1, "right.prop"), member(nullptr, 144, 100), member(nullptr, 144, 1000));
		Store store; Telltale::Diagnostic error; Set out;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 289u);
		TS_ASSERT_EQUALS(out.entries[1].integer, 0);
		TS_ASSERT_EQUALS(out.entries[243].integer, 143);
		TS_ASSERT_EQUALS(out.entries[1143].integer, 143);
	}
	void test_first_parent_wins_duplicate_inherited_key_and_child_can_override() {
		Buffer root = member("left.prop", 1, 1, "right.prop");
		Buffer left = member(nullptr, 1, 10);
		Buffer right = member(nullptr, 1, 10);
		WRITE_LE_UINT32(right.data() + right.size() - 4, 9);
		Store store; Telltale::Diagnostic error; Set out;
		Buffer mounted = archive3(root, left, right);
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		const bool loaded = Reader::load(store, "root.prop", out, error);
		TS_ASSERT_EQUALS(error.code, "");
		TS_ASSERT(loaded);
		TS_ASSERT_EQUALS(out.entries.size(), 2u);
		if (out.entries.contains(10)) TS_ASSERT_EQUALS(out.entries[10].integer, 0);
		store.close();

		root = member("left.prop", 1, 10, "right.prop");
		WRITE_LE_UINT32(root.data() + root.size() - 4, 7);
		mounted = archive3(root, left, right);
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		if (out.entries.contains(10)) TS_ASSERT_EQUALS(out.entries[10].integer, 7);
	}
	void test_exact_eof_and_transactional_failures() {
		Set out; Telltale::Diagnostic error;
		Buffer good = member("leaf.prop");
		TS_ASSERT(Reader::parse(good, out, error));
		TS_ASSERT_EQUALS(out.parents.size(), 1u);
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		Buffer bad = good; bad.push_back(0);
		TS_ASSERT(!Reader::parse(bad, out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		bad = good; bad.push_back(0x7e);
		WRITE_LE_UINT32(bad.data() + 69, bad.size() - 69);
		TS_ASSERT(!Reader::parse(bad, out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		bad = good; bad[12] ^= 1;
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; WRITE_LE_UINT32(bad.data() + 52, 0xffffffff);
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = member("../leaf.prop");
		TS_ASSERT(!Reader::parse(bad, out, error));
		bad = good; WRITE_LE_UINT64(bad.data() + bad.size() - 24, hash("Unsupported"));
		TS_ASSERT(!Reader::parse(bad, out, error));
	}
	void test_bounded_scale_and_cycle() {
		Set out; Telltale::Diagnostic error;
		Buffer big = member(nullptr, 289, 100);
		TS_ASSERT(Reader::parse(big, out, error));
		TS_ASSERT_EQUALS(out.entries.size(), 289u);
		Buffer bad = member("root.prop");
		TS_ASSERT(Reader::parse(bad, out, error));
		Store store;
		Buffer mounted = archive("root.prop", bad, "empty.prop", member());
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		Buffer check; Common::String provenance;
		TS_ASSERT(store.read("root.prop", check, provenance, error));
		TS_ASSERT_EQUALS(check.size(), bad.size());
		if (check.size() == bad.size()) TS_ASSERT_SAME_DATA(check.data(), bad.data(), bad.size());
		TS_ASSERT(Reader::parse(check, out, error));
		Set old = out;
		TS_ASSERT(!Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(error.code, "property_cycle");
		TS_ASSERT_EQUALS(out.entries.size(), old.entries.size());
		store.close();
		mounted = archive("root.prop", member("missing.prop"), "leaf.prop", member());
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(!Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.entries.size(), old.entries.size());
		store.close();
		Buffer duplicateMember = member(nullptr, 2, 10);
		WRITE_LE_UINT64(duplicateMember.data() + duplicateMember.size() - 12, 10);
		mounted = archive3(member("left.prop", 1, 10, "right.prop"), member(nullptr, 1, 10), duplicateMember);
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(!Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(error.code, "property_duplicate");
		TS_ASSERT_EQUALS(out.entries.size(), old.entries.size());
		TS_ASSERT(out.entries.contains(1));
		TS_ASSERT_EQUALS(out.parents.size(), 1u);
		if (out.parents.size() == 1) TS_ASSERT_EQUALS(out.parents[0], "root.prop");
	}
	void test_second_parent_failure_preserves_existing_set() {
		Set out;
		out.parents.push_back("original.prop");
		Telltale::PropertyValue marker;
		marker.type = Telltale::PropertyValue::kString;
		marker.string = "keep-this-value";
		out.entries[0xdeadbeefULL] = marker;
		Buffer malformed = member(); malformed.push_back(0x7e);
		Buffer mounted = archive3(member("left.prop", 1, 1, "right.prop"),
		                          member(nullptr, 1, 100), malformed);
		Store store; Telltale::Diagnostic error;
		TS_ASSERT(store.mount("Authored", TelltaleFixtures::open(mounted, error), error));
		TS_ASSERT(!Reader::load(store, "root.prop", out, error));
		TS_ASSERT_EQUALS(out.parents.size(), 1u);
		TS_ASSERT_EQUALS(out.parents[0], "original.prop");
		TS_ASSERT_EQUALS(out.entries.size(), 1u);
		TS_ASSERT(out.entries.contains(0xdeadbeefULL));
		if (out.entries.contains(0xdeadbeefULL)) {
			TS_ASSERT_EQUALS(out.entries[0xdeadbeefULL].type, Telltale::PropertyValue::kString);
			TS_ASSERT_EQUALS(out.entries[0xdeadbeefULL].string, "keep-this-value");
		}
	}
};
