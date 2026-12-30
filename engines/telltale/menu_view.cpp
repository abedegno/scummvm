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

#include "common/algorithm.h"
#include "graphics/surface.h"
#include "telltale/agent_pose.h"
#include "telltale/display.h"
#include "telltale/fonts.h"
#include "telltale/menu_view.h"
#include "telltale/script_scheduler.h"
#include "telltale/ui_text.h"
#include "telltale/world_mesh.h"

namespace Telltale {
namespace {

const uint32 kImageBudget = 64 * 1024 * 1024;
const int kViewportHeight = kActiveHeight;
const int kTop = kActiveTop;

const Common::Rect viewport() {
	return Common::Rect(0, kTop, kScreenWidth, kTop + kViewportHeight);
}

bool fail(Diagnostic &error, const Common::String &name, const char *reason) {
	error.code = "menu_view";
	error.resource = name;
	error.detail = reason;
	return false;
}

uint64 key(const char *name) {
	return Preferences::hash(name, strlen(name));
}

const PropertyValue *get(const PropertySet &props, uint64 hash, PropertyValue::Type type) {
	const auto it = props.entries.find(hash);
	if (it == props.entries.end() || it->_value.type != type)
		return nullptr;
	return &it->_value;
}

const PropertyValue *get(const PropertySet &props, const char *name, PropertyValue::Type type) {
	return get(props, key(name), type);
}

float scalar(const PropertySet &props, const char *name, float fallback) {
	const auto *v = get(props, name, PropertyValue::kFloat);
	return v ? v->components[0] : fallback;
}

SceneColor color(const float *components) {
	SceneColor c;
	c.r = components[0];
	c.g = components[1];
	c.b = components[2];
	c.a = components[3];
	return c;
}

SceneInlineVector vector(const float *components) {
	SceneInlineVector v;
	v.x = components[0];
	v.y = components[1];
	v.z = components[2];
	return v;
}

bool readMenuMesh(const ResourceStore &store, const Common::String &name, UIMesh &mesh,
                  Common::Array<WorldBatch> &batches, Diagnostic &error) {
	if (UIMeshReader::load(store, name, mesh, error)) {
		WorldBatch batch;
		batch.textures[0] = mesh.texture;
		batch.triangleCount = mesh.indices.size() / 3;
		batches.push_back(Common::move(batch));
		return true;
	}
	// Some controls reuse packed scene meshes with multiple texture batches.
	WorldMesh model;
	if (!model.load(store, name, error))
		return false;
	if (!model.palettes.empty())
		return fail(error, name, "Expected a static menu mesh");
	mesh.filename = model.filename;
	mesh.indices = Common::move(model.indices);
	mesh.vertices.reserve(model.vertices.size());
	for (const auto &v : model.vertices)
		mesh.vertices.push_back({v.x, v.y, v.z, v.u, v.v});
	batches = Common::move(model.batches);
	return true;
}

bool readImage(const ResourceStore &store, const Common::String &name, RGBAImage &image, Diagnostic &error) {
	TextureDefinition texture;
	if (!TextureReader::load(store, name, texture, error) ||
	    !TextureReader::decodeRGBA(texture, image.pixels, error))
		return false;
	image.width = texture.width;
	image.height = texture.height;
	return true;
}

void quad(Graphics::Surface &frame, const Common::Rect &clip, const RGBAImage &image, float x, float y,
          float w, float h, const UITint &tint, float top = 0, float bottom = 1) {
	const UIVertex a{x, y, 1, 0, top}, b{x + w, y, 1, 1, top};
	const UIVertex c{x + w, y + h, 1, 1, bottom}, d{x, y + h, 1, 0, bottom};
	UIRaster::triangle(frame, clip, image, a, b, c, tint);
	UIRaster::triangle(frame, clip, image, a, c, d, tint);
}

struct Camera {
	Math::Vector3d origin;
	Math::Quaternion inverse;
	float focal;

	// Telltale's UI coordinates have positive depth along the camera's Z axis.
	bool project(Math::Vector3d point, UIVertex &vertex) const {
		point -= origin;
		inverse.transform(point);
		if (!(point.z() >= 0.01f && point.z() < 10000 &&
		      fabs(point.x()) < 10000 && fabs(point.y()) < 10000))
			return false;
		// Direct3D 9 samples integer pixel centers. UIRaster samples half-integers.
		vertex.x = (kScreenWidth + 1) * 0.5f - focal * point.x() / point.z();
		vertex.y = (kScreenHeight + 1) * 0.5f - focal * point.y() / point.z();
		vertex.z = point.z();
		return true;
	}
};

class SparkPose : public PoseSource {
public:
	SparkPose(uint agent, const MenuIdleSample &sample) : _agent(agent), _sample(sample) {}

	void local(uint agent, AgentPose &pose) const override {
		if (agent != _agent)
			return;
		const auto &p = _sample.position;
		const auto &q = _sample.rotation;
		pose.position.set(p.x, p.y, p.z);
		pose.rotation = Math::Quaternion(q.x, q.y, q.z, q.w);
	}

	bool joint(uint, uint64, AgentPose &) const override { return false; }

private:
	uint _agent;
	const MenuIdleSample &_sample;
};

Common::Array<UIVertex> projectMesh(const Camera &camera, const AgentPose &pose, const UIMesh &mesh,
                                    float scale, const SceneInlineVector &axis, float offsetU) {
	Common::Array<UIVertex> vertices;
	vertices.reserve(mesh.vertices.size());
	for (const auto &v : mesh.vertices) {
		Math::Vector3d point(v.x * scale * axis.x, v.y * scale * axis.y, v.z * scale * axis.z);
		pose.rotation.transform(point);
		UIVertex projected = v;
		projected.u += offsetU;
		if (!camera.project(point + pose.position, projected))
			projected.z = -1;
		vertices.push_back(projected);
	}
	return vertices;
}

void drawSurface(Graphics::Surface &frame, const Common::Array<UIVertex> &vertices, const UIMesh &mesh,
                 uint start, uint end, const RGBAImage &image, const SceneInlineVector &axis, const UITint &tint) {
	const Common::Rect clip = viewport();
	for (uint i = start; i < end; i += 3) {
		const auto &a = vertices[mesh.indices[i]];
		const auto &b = vertices[mesh.indices[i + 1]];
		const auto &c = vertices[mesh.indices[i + 2]];
		if (a.z <= 0 || b.z <= 0 || c.z <= 0)
			continue;
		// The sign is two-sided. Cull its rear triangles, retaining mirrored sprites.
		const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		if ((axis.x * axis.y >= 0) ? area >= 0 : area <= 0)
			continue;
		UIRaster::triangle(frame, clip, image, a, b, c, tint);
	}
}

Common::Rect screenBounds(const Camera &camera, const AgentPose &pose, const SceneInlineVector &low,
                          const SceneInlineVector &high) {
	float x1 = kScreenWidth, y1 = kScreenHeight, x2 = 0, y2 = 0;
	for (float x : {low.x, high.x}) {
		for (float y : {low.y, high.y}) {
			Math::Vector3d point(x, y, 0);
			pose.rotation.transform(point);
			UIVertex v;
			if (!camera.project(point + pose.position, v))
				return Common::Rect();
			x1 = MIN(x1, v.x);
			x2 = MAX(x2, v.x);
			y1 = MIN(y1, v.y);
			y2 = MAX(y2, v.y);
		}
	}
	y1 = MAX((float)kTop, y1);
	y2 = MIN((float)(kTop + kViewportHeight), y2);
	if (x2 <= x1 || y2 <= y1)
		return Common::Rect();
	return Common::Rect((int)x1, (int)y1, (int)ceil(x2), (int)ceil(y2));
}

} // End of anonymous namespace

bool MenuView::loadCursor(const ResourceStore &store, const char *name, Cursor &cursor, Diagnostic &error) {
	PropertySet props;
	if (!PropertySetReader::load(store, name, props, error))
		return false;
	const auto *texture = get(props, "Cursor Texture", PropertyValue::kTextureHandle);
	cursor.size = scalar(props, "Cursor Size", 0);
	cursor.x = scalar(props, "Cursor Offset X", 0);
	cursor.y = scalar(props, "Cursor Offset Y", 0);
	if (!texture || !(cursor.size > 0 && cursor.size <= 256) || fabs(cursor.x) > 256 || fabs(cursor.y) > 256)
		return fail(error, name, "Invalid cursor texture or metrics");
	if (!readImage(store, texture->string, cursor.image, error))
		return false;
	if (cursor.image.width > 256 || cursor.image.height > 256)
		return fail(error, name, "Cursor exceeds texture limit");
	return true;
}

bool MenuView::drawLoading(const ResourceStore &store, const Common::String &name,
                           Graphics::Surface &frame, Diagnostic &error) {
	if (frame.w != kScreenWidth || frame.h != kScreenHeight || frame.format != Graphics::PixelFormat::createFormatRGBA32())
		return fail(error, name, "Invalid loading display surface");
	RGBAImage image;
	if (!readImage(store, name, image, error))
		return false;
	frame.fillRect(frame.getRect(), frame.format.RGBToColor(0, 0, 0));
	quad(frame, viewport(), image, 0, kTop, kScreenWidth, kViewportHeight, UITint());
	return true;
}

void MenuView::drawCursor(Graphics::Surface &frame, int x, int y, bool active) const {
	const Cursor &cursor = _cursors[active ? 1 : 0];
	quad(frame, Common::Rect(frame.w, frame.h), cursor.image, x + cursor.x, y - cursor.y,
	     cursor.size, cursor.size, UITint());
}

bool MenuView::drawItemCursor(const ResourceStore &store, const PropertySet &props, Graphics::Surface &frame,
                              int x, int y, Diagnostic &error) {
	const auto *texture = get(props, "Cursor Texture", PropertyValue::kTextureHandle);
	const float size = scalar(props, "Cursor Size", 0);
	const float dx = scalar(props, "Cursor Offset X", 0);
	const float dy = scalar(props, "Cursor Offset Y", 0);
	if (!texture || texture->string.empty() || !(size > 0 && size <= 256 && fabs(dx) <= 256 && fabs(dy) <= 256))
		return fail(error, "cursor", "Invalid item cursor texture or metrics");
	if (_itemTexture != texture->string) {
		RGBAImage image;
		if (!readImage(store, texture->string, image, error))
			return false;
		if (image.width > 256 || image.height > 256)
			return fail(error, texture->string, "Item cursor exceeds texture limit");
		_itemImage = Common::move(image);
		_itemTexture = texture->string;
	}
	UITint tint;
	if (const auto *c = get(props, "Cursor Color", PropertyValue::kColor))
		tint = UITint(c->components[0], c->components[1], c->components[2], c->components[3]);
	quad(frame, Common::Rect(frame.w, frame.h), _itemImage, x + dx, y - dy, size, size, tint);
	return true;
}

bool MenuView::loadMesh(const ResourceStore &store, const PropertySet &props, const SceneInlineTransform &local,
                        Layer &layer, Diagnostic &error) {
	const auto *mesh = get(props, "D3D Mesh", PropertyValue::kD3DMeshHandle);
	if (!mesh || mesh->string.empty())
		return fail(error, layer.name, "Missing UI mesh");
	const auto *overrides = get(props, "Render Texture Overrides", PropertyValue::kTextureOverrides);
	if (!overrides && local.textureOverrides.empty()) {
		for (uint i = 0; i < _materials.size(); ++i) {
			if (!_materials[i].overridden && _materials[i].mesh.filename.equalsIgnoreCase(mesh->string)) {
				layer.material = i;
				break;
			}
		}
	}
	if (layer.material < 0) {
		Material material;
		Common::Array<WorldBatch> batches;
		if (!readMenuMesh(store, mesh->string, material.mesh, batches, error))
			return false;
		material.overridden = overrides || !local.textureOverrides.empty();
		for (const auto &batch : batches) {
			Common::String texture = overrides ? batch.texture(0, overrides->textureOverrides) : batch.textures[0];
			for (const auto &pair : local.textureOverrides)
				if (texture.equalsIgnoreCase(pair.source))
					texture = pair.replacement;
			if (material.surfaces.empty())
				material.mesh.texture = texture;
			Surface surface;
			surface.endIndex = batch.startIndex + batch.triangleCount * 3;
			if (texture.empty() || !readImage(store, texture, surface.image, error))
				return false;
			if (surface.image.pixels.size() > kImageBudget - _imageBytes)
				return fail(error, layer.name, "Menu texture budget exceeded");
			_imageBytes += surface.image.pixels.size();
			material.surfaces.push_back(Common::move(surface));
		}
		layer.material = _materials.size();
		_materials.push_back(Common::move(material));
	}
	const auto *order = get(props, "Render Layer", PropertyValue::kInt);
	layer.order = local.hasLayer ? local.layer : (order ? order->integer : 0);
	layer.alpha = local.alpha >= 0 ? local.alpha : scalar(props, "Render Constant Alpha", -1);
	if (layer.alpha < 0)
		layer.alpha = 1;
	layer.scale = local.hasGlobalScale ? local.renderGlobalScale : scalar(props, "Render Global Scale", 1);
	layer.axis.x = layer.axis.y = layer.axis.z = 1;
	if (local.hasAxisScale)
		layer.axis = local.axisScale;
	else if (const auto *axis = get(props, "Render Axis Scale", PropertyValue::kVector3))
		layer.axis = vector(axis->components);
	if (!(layer.scale > 0 && layer.scale <= 100 && layer.alpha <= 1) ||
	    fabs(layer.axis.x) > 100 || fabs(layer.axis.y) > 100 || fabs(layer.axis.z) > 100)
		return fail(error, layer.name, "Invalid menu scale or opacity");
	for (const auto &binding : local.materialGroups) {
		if (!binding.texture.equalsIgnoreCase(_materials[layer.material].mesh.texture))
			continue;
		for (uint i = 0; i < _lights.size(); ++i) {
			if (_lights[i].group.equalsIgnoreCase(binding.group)) {
				layer.light = i;
				break;
			}
		}
	}
	return true;
}

bool MenuView::loadIdle(const ResourceStore &store, const SceneAgent &record, const PropertySet &props,
                        const SceneInlineTransform &local, Layer &layer, Diagnostic &error) {
	const uint64 idleKey = key("Walk Animation - Idle");
	const auto *walk = get(props, idleKey, PropertyValue::kAnimOrChore);
	if (!walk && local.idleChore.empty())
		return true;
	PropertySet overrides;
	if (!SceneInlineReader::overrides(record, overrides, error))
		return false;
	// An explicit empty pair or .anm replaces the inherited chore.
	if (const auto *entry = get(overrides, idleKey, PropertyValue::kAnimOrChore))
		walk = entry;
	if (!walk || walk->secondary.empty())
		return true;
	const auto &name = walk->secondary;
	const bool texture = name.equalsIgnoreCase("fx_candleflamenowick_idle.chore");
	if ((texture && !_materials[layer.material].mesh.texture.equalsIgnoreCase("fx_candleflamenowick.d3dtx")) ||
	    (name.equalsIgnoreCase("ui_menu_content_idlecandlelight.chore") &&
	     !layer.name.equalsIgnoreCase("ui_menu_content_backgroundHilight")))
		return fail(error, layer.name, "Menu idle target does not match its owner");

	for (uint i = 0; i < _idles.size(); ++i) {
		if (_idles[i].name.equalsIgnoreCase(name)) {
			layer.idle = i;
			break;
		}
	}
	if (layer.idle < 0) {
		Idle idle;
		ChoreDefinition chore;
		if (!ChoreReader::load(store, name, chore, error) || !idle.animation.parse(chore, error))
			return false;
		idle.name = name;
		idle.texture = texture;
		layer.idle = _idles.size();
		_idles.push_back(Common::move(idle));
	}

	// The flame inherits the animator. The other effects list it separately.
	PropertySet animator;
	for (const auto &resource : record.propertyResources) {
		if (resource.equalsIgnoreCase("module_walk_animator.prop") &&
		    !PropertySetReader::load(store, resource, animator, error))
			return false;
	}
	auto setting = [&](const char *property, PropertyValue::Type type) {
		const auto *v = get(overrides, property, type);
		if (!v)
			v = get(props, property, type);
		return v ? v : get(animator, property, type);
	};
	if (!layer.idleClock.configure(setting("Idle Scale Range", PropertyValue::kRange),
	                               setting("Idle Force Start", PropertyValue::kFloat), key(layer.name.c_str())))
		return fail(error, layer.name, "Invalid menu idle timing");
	return true;
}

bool MenuView::loadText(const PropertySet &props, const SceneInlineTransform &local, Layer &layer, Diagnostic &error) {
	const auto *order = get(props, "Text Render Layer", PropertyValue::kInt);
	layer.order = local.hasTextLayer ? local.textLayer : (order ? order->integer : 0);
	const auto *low = get(props, "Extents Min", PropertyValue::kVector3);
	const auto *high = get(props, "Extents Max", PropertyValue::kVector3);
	const auto *selectable = get(props, "Game Selectable", PropertyValue::kBool);
	if (low && high && selectable) {
		layer.hasExtents = true;
		layer.selectable = selectable->integer != 0;
		layer.low = vector(low->components);
		layer.high = vector(high->components);
	}
	const auto *font = get(props, "Text Font", PropertyValue::kFontHandle);
	if (!font && local.textFont.empty()) {
		// Mesh-only buttons must be tested at the painted layer, above
		// their larger selectable parent regions.
		const auto *meshOrder = get(props, "Render Layer", PropertyValue::kInt);
		layer.order = local.hasLayer ? local.layer : (meshOrder ? meshOrder->integer : 0);
		return true;
	}
	const auto *screen = get(props, 0x2b3f4258551c074fULL, PropertyValue::kVector2);
	if (!screen || !(screen->components[0] >= 320 && screen->components[0] <= 8192))
		return fail(error, layer.name, "Missing menu text resolution");
	layer.font = local.textFont.empty() ? font->string : local.textFont;
	if (const auto *dialog = get(props, "Text Dialog File", PropertyValue::kDialogResourceHandle))
		layer.dialog = dialog->string;
	if (const auto *resource = get(props, "Text Dialog Text Resource", PropertyValue::kString))
		layer.label = resource->string;
	if (!local.textKey.empty())
		layer.label = local.textKey;
	if (const auto *text = get(props, "Text String", PropertyValue::kString))
		layer.literal = text->string;
	if (const auto *vertical = get(props, "Text Alignment Vertical", PropertyValue::kTextAlignment))
		layer.vertical = vertical->integer;
	if (local.verticalAlignment)
		layer.vertical = local.verticalAlignment;
	layer.width = scalar(props, "Text Width", 0);
	layer.kerning = scalar(props, "Text Kerning", 1);
	layer.leading = scalar(props, "Text Leading", 1);
	layer.textScale = local.hasTextScale ? local.textScale : scalar(props, "Text Scale", 1);
	layer.scale = kScreenWidth / screen->components[0];
	layer.shadowHeight = scalar(props, "Text Shadow Height", 0);
	if (local.hasTextColor)
		layer.color = local.textColor;
	else if (const auto *value = get(props, "Text Color", PropertyValue::kColor))
		layer.color = color(value->components);
	if (const auto *shadow = get(props, "Text Shadow Color", PropertyValue::kColor))
		layer.shadow = color(shadow->components);
	else
		layer.shadow.a = 0;
	if (local.textAlignment)
		layer.alignment = local.textAlignment;
	else if (const auto *alignment = get(props, "Text Alignment Horizontal", PropertyValue::kTextAlignment))
		layer.alignment = alignment->integer;
	if (!(layer.textScale > 0 && layer.textScale <= 20 && fabs(layer.shadowHeight) <= 100 &&
	      layer.kerning > 0 && layer.kerning < 10 && layer.leading > 0 && layer.leading < 10))
		return fail(error, layer.name, "Invalid menu text metrics");
	return true;
}

bool MenuView::updateText(const ScriptScheduler &scheduler, Layer &layer, Diagnostic &error) {
	const auto *props = scheduler.agentProperties(_scene, layer.agent);
	const auto *content = props ? get(*props, "Text String", PropertyValue::kString) : nullptr;
	const auto *resource = props ? get(*props, "Text Dialog Text Resource", PropertyValue::kString) : nullptr;
	const auto &literal = content ? content->string : layer.literal;
	const auto &label = resource ? resource->string : layer.label;
	if (props) {
		if (const auto *tint = get(*props, "Text Color", PropertyValue::kColor))
			layer.color = color(tint->components);
	}
	if (literal == layer.currentText && label == layer.currentLabel)
		return true;

	Common::String text = literal;
	if (text.empty() && !label.empty() && !UITextReader::lookup(*_store, layer.dialog, label, text, error))
		return false;
	RGBAImage image;
	uint count = 1;
	if (!text.empty()) {
		FontDefinition face;
		if (!FontReader::load(*_store, layer.font, face, error))
			return false;
		Common::Array<FontLine> lines;
		if (!layoutText(text, face.glyphs, layer.width, layer.kerning, lines))
			return fail(error, layer.name, "Invalid menu text layout");
		Common::String wrapped;
		for (uint i = 0; i < lines.size(); ++i) {
			if (i)
				wrapped += '\n';
			wrapped += text.substr(lines[i].first, lines[i].end - lines[i].first);
		}
		count = lines.size();
		if (!wrapped.empty() && !face.renderText(wrapped, layer.alignment, image, error))
			return false;
	}
	const uint bytes = _imageBytes - layer.text.pixels.size();
	if (image.pixels.size() > kImageBudget - bytes)
		return fail(error, layer.name, "Menu text budget exceeded");
	_imageBytes = bytes + image.pixels.size();
	layer.text = Common::move(image);
	layer.lines = count;
	layer.currentText = literal;
	layer.currentLabel = label;
	return true;
}

bool MenuView::loadAgent(const ResourceStore &store, const SceneAgent &record, uint index,
                         const SceneInlineTransform &local, Diagnostic &error) {
	// Inline values take precedence over the agent's inherited properties.
	// A single button can contribute a mesh, a label and a hit region.
	PropertySet props;
	if (!SceneInlineReader::overrides(record, props, error))
		return false;
	for (const auto &resource : record.propertyResources) {
		PropertySet base;
		if (!PropertySetReader::load(store, resource, base, error))
			return false;
		for (const auto &entry : base.entries)
			if (!props.entries.contains(entry._key))
				props.entries[entry._key] = entry._value;
	}
	const auto *mesh = get(props, "D3D Mesh", PropertyValue::kD3DMeshHandle);
	if (mesh && !mesh->string.empty()) {
		Layer layer;
		layer.name = record.name;
		layer.agent = index;
		if (!loadMesh(store, props, local, layer, error) || !loadIdle(store, record, props, local, layer, error))
			return false;
		_layers.push_back(Common::move(layer));
	}
	const auto *selectable = get(props, "Game Selectable", PropertyValue::kBool);
	if (!local.textFont.empty() || get(props, "Text Font", PropertyValue::kFontHandle) ||
	    (selectable && selectable->integer)) {
		Layer layer;
		layer.name = record.name;
		layer.agent = index;
		if (!loadText(props, local, layer, error))
			return false;
		_layers.push_back(Common::move(layer));
	}
	return true;
}

bool MenuView::load(const ResourceStore &store, const ScriptScheduler &scheduler, uint scene, Diagnostic &error) {
	error.clear();
	if (scene >= scheduler.scenes().size() || !scheduler.scenes()[scene].active ||
	    scheduler.scenes()[scene].name != "ui_menu")
		return fail(error, "ui_menu", "Expected an active menu scene");

	MenuView staged;
	staged._scene = scene;
	staged._store = &store;
	const auto &agents = scheduler.scenes()[scene].definition.agents;
	Common::Array<SceneInlineTransform> locals;
	locals.resize(agents.size());
	for (uint i = 0; i < agents.size(); ++i) {
		const auto &agent = agents[i];
		auto &local = locals[i];
		if (!SceneInlineReader::parse(agent, local, error)) {
			error.resource = agent.name;
			return false;
		}
		if (agent.name == "cam_menu") {
			staged._camera = i;
			staged._fieldOfView = local.fieldOfView;
		}
		for (const auto &group : local.lightGroups) {
			Light light;
			light.name = agent.name;
			light.group = group;
			light.color = local.lightColor;
			staged._lights.push_back(light);
		}
	}
	if (!(staged._fieldOfView > 1 && staged._fieldOfView <= 160))
		return fail(error, "cam_menu", "Missing menu camera or invalid field of view");
	for (uint i = 0; i < agents.size(); ++i)
		if (!staged.loadAgent(store, agents[i], i, locals[i], error))
			return false;
	if (!staged.loadCursor(store, "cursor_off.prop", staged._cursors[0], error) ||
	    !staged.loadCursor(store, "cursor_on.prop", staged._cursors[1], error))
		return false;
	Common::sort(staged._layers.begin(), staged._layers.end(), [](const Layer &a, const Layer &b) {
		if (a.order != b.order)
			return a.order < b.order;
		if ((a.material < 0) != (b.material < 0))
			return a.material >= 0;
		return a.agent < b.agent;
	});
	*this = Common::move(staged);
	return true;
}

Common::String MenuView::pick(int x, int y, Common::String *under) const {
	if (under)
		under->clear();
	Common::String hit;
	for (uint i = _layers.size(); i > 0; --i) {
		const Layer &layer = _layers[i - 1];
		if (!layer.bounds.contains(x, y))
			continue;
		if (!under)
			return layer.name;
		if (hit.empty())
			hit = layer.name;
		else if (hit != layer.name) {
			*under = layer.name;
			break;
		}
	}
	return hit;
}

bool MenuView::draw(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error) {
	error.clear();
	if (frame.w != kScreenWidth || frame.h != kScreenHeight || frame.format != Graphics::PixelFormat::createFormatRGBA32())
		return fail(error, "ui_menu", "Expected the game RGBA surface");
	if (_scene >= scheduler.scenes().size() || !scheduler.scenes()[_scene].active ||
	    scheduler.scenes()[_scene].name != "ui_menu")
		return fail(error, "ui_menu", "Inactive menu scene");
	frame.fillRect(Common::Rect(frame.w, frame.h), frame.format.RGBToColor(0, 0, 0));
	for (auto &layer : _layers)
		layer.bounds = Common::Rect();
	MenuValue value;
	if (scheduler.scenes()[_scene].hidden ||
	    (scheduler.menuSample("ui_menu.scene", key("Runtime: Visible"), value) && !value.boolean))
		return true;
	AgentPose pose;
	if (!scheduler.worldPose(_scene, _camera, pose, error))
		return false;
	Camera camera;
	camera.origin = pose.position;
	camera.inverse = pose.rotation.inverse();
	const float fov = scheduler.menuSample("cam_menu", key("Field of View"), value) ? value.components[0] : _fieldOfView;
	if (!(fov > 1 && fov <= 160))
		return fail(error, "cam_menu", "Animated field of view out of range");
	camera.focal = kViewportHeight * 0.5f / tan(fov * 0.75f * M_PI / 360.0);

	for (auto &layer : _layers) {
		if (scheduler.isAgentHidden(layer.name))
			continue;
		MenuIdleSample sample;
		float alpha = layer.alpha;
		if (layer.idle >= 0) {
			const auto &idle = _idles[layer.idle];
			const float t = layer.idleClock.elapsed(scheduler.scenes()[_scene].elapsed, idle.animation.duration());
			if (!idle.animation.sample(t, sample))
				return fail(error, layer.name, "Invalid menu idle time");
			if (!idle.texture)
				alpha = sample.alpha;
		}
		SparkPose motion(layer.agent, sample);
		if (!scheduler.worldPose(_scene, layer.agent, pose, error, sample.transform ? &motion : nullptr))
			return false;
		if (layer.hasExtents && scheduler.agentSelectable(layer.name, layer.selectable))
			layer.bounds = screenBounds(camera, pose, layer.low, layer.high);
		if (layer.material >= 0) {
			UITint tint;
			if (layer.light >= 0) {
				const auto &light = _lights[layer.light];
				const auto c = scheduler.menuSample(light.name, key("Light Color"), value) ?
				               color(value.components) : light.color;
				tint = UITint(c.r, c.g, c.b);
			}
			tint.a = scheduler.menuSample(layer.name, key("Render Constant Alpha"), value) ?
			         value.components[0] : alpha;
			SceneInlineVector axis = layer.axis;
			if (layer.idle >= 0 && scheduler.menuSample(layer.name, key("Render Axis Scale"), value))
				axis = vector(value.components);
			const auto &material = _materials[layer.material];
			const auto vertices = projectMesh(camera, pose, material.mesh, layer.scale, axis, sample.offsetU);
			uint start = 0;
			for (const auto &surface : material.surfaces) {
				drawSurface(frame, vertices, material.mesh, start, surface.endIndex, surface.image, axis, tint);
				start = surface.endIndex;
			}
		}
		if (!layer.font.empty() && !updateText(scheduler, layer, error))
			return false;
		if (layer.text.width) {
			UIVertex center;
			if (!camera.project(pose.position, center))
				continue;
			const float scale = layer.scale * (scheduler.menuSample(layer.name, key("Text Scale"), value) ?
			                                  value.components[0] : layer.textScale);
			SceneInlineVector stretch;
			stretch.x = stretch.y = stretch.z = 1;
			if (scheduler.menuSample(layer.name, key("Non-Proportional Text Scale"), value))
				stretch = vector(value.components);
			else
				scheduler.textScale(_scene, layer.agent, stretch);
			const float w = layer.text.width * scale * stretch.x * layer.kerning;
			const float h = layer.text.height * scale * stretch.y / layer.lines;
			const float x = center.x - (layer.alignment == 2 ? w * 0.5f : layer.alignment == 4 ? w : 0);
			const auto &s = layer.shadow;
			const auto &c = layer.color;
			const float height = h * (1 + layer.leading * (layer.lines - 1));
			const float topY = center.y - (layer.vertical == 8 ? 0 : layer.vertical == 32 ? height : height * 0.5f);
			for (uint line = 0; line < layer.lines; ++line) {
				const float y = topY + h * line * layer.leading;
				const float top = float(line) / layer.lines;
				const float bottom = float(line + 1) / layer.lines;
				if (s.a > 0)
					quad(frame, viewport(), layer.text, x, y + layer.shadowHeight * scale, w, h,
					     UITint(s.r, s.g, s.b, s.a), top, bottom);
				quad(frame, viewport(), layer.text, x, y, w, h, UITint(c.r, c.g, c.b, c.a), top, bottom);
			}
		}
	}
	return true;
}

} // End of namespace Telltale
