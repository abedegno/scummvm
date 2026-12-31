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
#include "telltale/display.h"
#include "telltale/fonts.h"
#include "telltale/hud_view.h"
#include "telltale/script_scheduler.h"
#include "telltale/ui_raster.h"
#include "telltale/ui_text.h"
#include "telltale/world_texture.h"
#include "telltale/world_view.h"

namespace Telltale {
namespace {

const uint64 kMaterialGroups = 0x75b067212f5922a9ULL;
const uint64 kLightGroups = 0x430f07ce012c7fdaULL;
const uint64 kTextResolution = 0x2b3f4258551c074fULL;
const float kNear = .03f;

Common::Rect viewport() {
	return Common::Rect(0, kActiveTop, kScreenWidth, kActiveTop + kActiveHeight);
}

bool fail(Diagnostic &error, const Common::String &resource, const char *reason) {
	error.code = "hud_view";
	error.resource = resource;
	error.detail = reason;
	return false;
}

uint64 key(const char *name) {
	return Preferences::hash(name, strlen(name));
}

const PropertyValue *get(const PropertySet &props, uint64 id, PropertyValue::Type type) {
	const auto it = props.entries.find(id);
	return it != props.entries.end() && it->_value.type == type ? &it->_value : nullptr;
}

float scalar(const PropertySet &props, const char *name, float fallback) {
	const auto *v = get(props, key(name), PropertyValue::kFloat);
	return v ? v->components[0] : fallback;
}

int32 integer(const PropertySet &props, const char *name, PropertyValue::Type type, int32 fallback = 0) {
	const auto *v = get(props, key(name), type);
	return v ? v->integer : fallback;
}

bool hitPlane(const PropertyValue *lo, const PropertyValue *hi) {
	return lo && hi && lo->components[2] == 0 && hi->components[2] == 0 &&
	       lo->components[0] < hi->components[0] && lo->components[1] < hi->components[1];
}

bool hudScene(const ScriptScheduler::SceneRegistration &scene) {
	return scene.active && (scene.name == "ui_main" || scene.name == "ui_overlay" ||
	                        scene.name == "ui_subtitle" || scene.name == "ui_titlecards" ||
	                        scene.name == "ui_joymouse" || scene.name == "fx_overlay" ||
	                        scene.name == "ui_examine" || scene.name == "ui_dialog" ||
	                        scene.name == "ui_chapterscreen" || scene.name == "ui_credits" ||
	                        scene.name == "ui_creditsText" || scene.name.equalsIgnoreCase("ui_dialogbox"));
}

} // End of anonymous namespace

const PropertySet &HudView::Scene::properties(const ScriptScheduler &scheduler, uint agent) const {
	const auto *props = scheduler.agentProperties(index, agent);
	return props ? *props : defaults[agent];
}

bool HudView::load(const ResourceStore &store, const ScriptScheduler &scheduler, Diagnostic &error) {
	error.clear();
	HudView staged;
	staged._store = &store;
	if (!staged.refresh(scheduler, error))
		return false;
	*this = Common::move(staged);
	return true;
}

bool HudView::hasVisibleScene(const ScriptScheduler &scheduler, const Common::String &name) const {
	for (const auto &scene : scheduler.scenes())
		if (hudScene(scene) && !scene.hidden && (name.empty() || scene.name.equalsIgnoreCase(name)))
			return true;
	return false;
}

bool HudView::refresh(const ScriptScheduler &scheduler, Diagnostic &error) {
	// Registrations and script-created agents are appended. Removed scenes
	// become inactive. Store indices and names, never references into the VM.
	const auto &registrations = scheduler.scenes();
	uint count = 0;
	for (const auto &entry : registrations)
		if (hudScene(entry))
			++count;
	bool changed = _scenes.size() != count;
	for (const auto &scene : _scenes) {
		if (scene.index >= registrations.size() || !registrations[scene.index].active ||
		    registrations[scene.index].name != scene.name ||
		    registrations[scene.index].definition.agents.size() != scene.names.size()) {
			changed = true;
			break;
		}
		const auto &agents = registrations[scene.index].definition.agents;
		for (uint i = 0; i < agents.size(); ++i)
			if (agents[i].name != scene.names[i])
				changed = true;
	}
	if (!changed)
		return true;
	if (count > 10)
		return fail(error, "HUD", "Too many active display scenes");

	Common::Array<Scene> scenes;
	for (uint i = 0; i < registrations.size(); ++i) {
		if (!hudScene(registrations[i]))
			continue;
		scenes.emplace_back();
		auto &scene = scenes.back();
		scene.index = i;
		scene.name = registrations[i].name;
		if (!readScene(scheduler, scene, error))
			return false;
	}
	Common::sort(scenes.begin(), scenes.end(), [](const Scene &a, const Scene &b) {
		return a.priority != b.priority ? a.priority < b.priority : a.index < b.index;
	});
	_scenes = Common::move(scenes);
	_masks.clear();
	return true;
}

bool HudView::readScene(const ScriptScheduler &scheduler, Scene &scene, Diagnostic &error) {
	using Value = PropertyValue;
	const auto &definition = scheduler.scenes()[scene.index].definition;
	const auto &agents = definition.agents;
	if (agents.size() > (scene.name == "ui_examine" ? 128u : 64u))
		return fail(error, scene.name, "Display agent limit exceeded");
	scene.defaults.resize(agents.size());
	for (uint i = 0; i < agents.size(); ++i) {
		const auto &agent = agents[i];
		scene.names.push_back(agent.name);
		// Scripts only load properties on demand. Preserve inline precedence
		// for unreferenced controls, lights and cameras.
		if (!scheduler.agentProperties(scene.index, i)) {
			auto &values = scene.defaults[i];
			if (!SceneInlineReader::overrides(agent, values, error)) {
				error.resource = agent.name;
				return false;
			}
			for (const auto &file : agent.propertyResources) {
				PropertySet inherited;
				if (!PropertySetReader::load(*_store, file, inherited, error))
					return false;
				for (const auto &entry : inherited.entries)
					if (!values.entries.contains(entry._key))
						values.entries[entry._key] = entry._value;
			}
		}
		const auto &props = scene.properties(scheduler, i);
		if (props.entries.size() > 256)
			return fail(error, agent.name, "Display property limit exceeded");
		if (agent.name.equalsIgnoreCase(definition.filename)) {
			scene.priority = integer(props, "Scene Render Priority", Value::kInt);
			continue;
		}
		if (const auto *fov = get(props, key("Field of View"), Value::kFloat)) {
			// Composite examination scenes hold several alternative views.
			// Without an explicit camera push the first camera is the default.
			if (scene.camera >= 0 && scene.name == "ui_examine")
				continue;
			if (scene.camera >= 0 || !(fov->components[0] >= 1 && fov->components[0] <= 160))
				return fail(error, agent.name, "Expected a single display camera with a valid field of view");
			scene.camera = i;
			continue;
		}
		if (const auto *groups = get(props, kLightGroups, Value::kStringSet)) {
			const auto *rgb = get(props, key("Light Color"), Value::kColor);
			if (!rgb || groups->strings.size() > 16)
				return fail(error, agent.name, "Invalid display light");
			if (integer(props, "Light Type", Value::kLightType) == 2)
				for (const auto &group : groups->strings)
					scene.lights[group] = i;
			continue;
		}
		const auto *mesh = get(props, key("D3D Mesh"), Value::kD3DMeshHandle);
		if (scene.name == "fx_overlay") {
			// The FX scene also owns unrelated wipes and title backdrops.
			const auto *groups = get(props, kMaterialGroups, Value::kStringMap);
			if (mesh && !mesh->string.empty() && integer(props, "Camera Facing", Value::kBool) &&
			    groups && !groups->keys.empty()) {
				if (scene.layers.size() >= 4)
					return fail(error, scene.name, "Too many display masks");
				scene.layers.push_back({i, integer(props, "Render Layer", Value::kInt), false});
			}
			continue;
		}
		const auto *lo = get(props, key("Extents Min"), Value::kVector3);
		const auto *hi = get(props, key("Extents Max"), Value::kVector3);
		if (agent.name == "ui_main_inventoryTrigger" && !hitPlane(lo, hi))
			return fail(error, agent.name, "Invalid inventory trigger plane");
		if ((mesh && !mesh->string.empty()) || hitPlane(lo, hi))
			scene.layers.push_back({i, integer(props, "Render Layer", Value::kInt), false});
		if (get(props, key("Text Font"), Value::kFontHandle))
			scene.layers.push_back({i, integer(props, "Text Render Layer", Value::kInt), true});
	}
	if (scene.camera < 0)
		return fail(error, scene.name, "Missing display camera");
	if (scheduler.scenes()[scene.index].animatedOverlay) {
		scene.models.reset(new WorldView());
		if (!scene.models->load(*_store, scheduler, scene.index, error))
			return false;
	}
	Common::sort(scene.layers.begin(), scene.layers.end(), [](const Layer &a, const Layer &b) {
		if (a.order != b.order)
			return a.order < b.order;
		if (a.text != b.text)
			return !a.text;
		return a.agent < b.agent;
	});
	return true;
}

bool HudView::decode(const TextureDefinition &file, RGBAImage &image, Diagnostic &error) {
	if (uint64(file.width) * file.height * 4 > 32 * 1024 * 1024 - _bytes)
		return fail(error, file.filename, "HUD image budget exceeded");
	if (!TextureReader::decodeRGBA(file, image.pixels, error))
		return false;
	image.width = file.width;
	image.height = file.height;
	_bytes += image.pixels.size();
	return true;
}

const HudView::Face *HudView::face(const Common::String &name, Diagnostic &error) {
	const auto it = _fonts.find(name);
	if (it != _fonts.end())
		return &it->_value;
	if (_fonts.size() >= 8) {
		fail(error, name, "HUD font limit exceeded");
		return nullptr;
	}
	FontDefinition font;
	Face decoded;
	if (!FontReader::load(*_store, name, font, error) || !decode(font.atlas, decoded.image, error))
		return nullptr;
	decoded.height = font.lineHeight;
	for (uint i = 0; i < ARRAYSIZE(font.glyphs); ++i)
		decoded.glyphs[i] = font.glyphs[i];
	auto &cached = _fonts[name];
	cached = Common::move(decoded);
	return &cached;
}

const RGBAImage *HudView::texture(const Common::String &name, Diagnostic &error) {
	const auto it = _images.find(name);
	if (it != _images.end())
		return &it->_value;
	if (_images.size() >= 64) {
		fail(error, name, "HUD texture limit exceeded");
		return nullptr;
	}
	TextureDefinition file;
	RGBAImage image;
	if (!TextureReader::load(*_store, name, file, error) || !decode(file, image, error))
		return nullptr;
	auto &cached = _images[name];
	cached = Common::move(image);
	return &cached;
}

bool HudView::Mask::project(const WorldMesh &mesh, const Common::String &material, const RGBAImage &image,
                            const Math::Vector3d &origin, const Math::Vector3d &scale, float projection) {
	if (file == mesh.filename && texture == material && position == origin && axis == scale && focal == projection)
		return true;

	UIVertex points[4];
	const Common::Rect clip = viewport();
	Common::Rect rect;
	const float factor = projection / origin.z();
	for (uint i = 0; i < ARRAYSIZE(points); ++i) {
		const auto &v = mesh.vertices[i];
		// The +Z face looks back at the camera. Its local X runs right,
		// while camera X runs left. Axis signs mirror the other corners.
		const float x = (kScreenWidth + 1) * .5f - (origin.x() - v.x * scale.x()) * factor;
		const float y = (kScreenHeight + 1) * .5f - (origin.y() + v.y * scale.y()) * factor;
		if (v.z != 0 || !(fabsf(x) <= (1 << 20) && fabsf(y) <= (1 << 20)))
			return false;
		points[i] = {x, y, origin.z(), v.u, v.v};
		const int px = CLIP<int>(ceilf(x - .5f), clip.left, clip.right);
		const int py = CLIP<int>(ceilf(y - .5f), clip.top, clip.bottom);
		const Common::Rect corner(px, py, px, py);
		if (i == 0)
			rect = corner;
		else
			rect.extend(corner);
	}
	file = mesh.filename;
	texture = material;
	position = origin;
	axis = scale;
	focal = projection;
	bounds = rect;
	shade.clear();
	if (bounds.isEmpty())
		return true;

	// Rasterize onto black once. The animated opacity and light remain
	// independent of the filtered, premultiplied texture.
	for (auto &point : points) {
		point.x -= bounds.left;
		point.y -= bounds.top;
	}
	pixels.resize(bounds.width() * bounds.height() * 4);
	memset(pixels.data(), 0, pixels.size());
	Graphics::Surface target;
	target.init(bounds.width(), bounds.height(), bounds.width() * 4, pixels.data(), Graphics::PixelFormat::createFormatRGBA32());
	const auto &idx = mesh.indices;
	for (uint i = 0; i < idx.size(); i += 3)
		UIRaster::triangle(target, Common::Rect(target.w, target.h), image,
		                   points[idx[i]], points[idx[i + 1]], points[idx[i + 2]], UITint());
	return true;
}

void HudView::Mask::subtract(Graphics::Surface &frame, const Math::Vector3d &light, float alpha) {
	if (bounds.isEmpty())
		return;
	const Math::Vector3d color = light * alpha;
	if (shade.empty() || tint != color) {
		tint = color;
		byte table[3][256];
		for (int c = 0; c < 3; ++c)
			for (int i = 0; i < 256; ++i)
				table[c][i] = (byte)MIN(255.f, i * tint.getValue(c) + .5f);
		shade.resize(pixels.size(), 0);
		for (uint i = 0; i < pixels.size(); i += 4)
			for (int c = 0; c < 3; ++c)
				shade[i + c] = table[c][pixels[i + c]];
	}
	const byte *src = shade.data();
	const int stride = bounds.width() * 4;
	for (int y = bounds.top; y < bounds.bottom; ++y, src += stride) {
		byte *dst = (byte *)frame.getBasePtr(bounds.left, y);
		for (int i = 0; i < stride; ++i)
			dst[i] = MAX(0, dst[i] - src[i]);
	}
}

bool HudView::drawMesh(const ScriptScheduler &scheduler, Graphics::Surface &frame, const Scene &scene, uint agent,
                       const AgentPose &pose, float focal, Diagnostic &error) {
	using Value = PropertyValue;
	const auto &props = scene.properties(scheduler, agent);
	const auto &name = scene.names[agent];
	const auto *source = get(props, key("D3D Mesh"), Value::kD3DMeshHandle);
	if (!source || source->string.empty())
		return true;
	float alpha = scalar(props, "Render Constant Alpha", -1);
	float scale = scalar(props, "Render Global Scale", 1);
	Math::Vector3d axis(1, 1, 1);
	if (const auto *v = get(props, key("Render Axis Scale"), Value::kVector3))
		axis = Math::Vector3d(v->components);

	// The title fades live on the dialog itself, while message fades run on
	// independent controllers that retain their last sample after completion.
	float elapsed;
	uint32 id;
	const auto *dialog = scheduler.playingDialog(elapsed, id);
	MenuValue sample;
	auto animated = [&](const char *property) {
		const uint64 symbol = key(property);
		return (dialog && dialog->sample(name, symbol, elapsed, sample)) ||
		       scheduler.timelineSample(scene.index, agent, symbol, sample);
	};
	if (animated("Render Constant Alpha") && sample.type == MenuValue::kFloat)
		alpha = sample.components[0];
	if (animated("Render Global Scale") && sample.type == MenuValue::kFloat)
		scale = sample.components[0];
	if (animated("Render Axis Scale") && sample.type == MenuValue::kVector)
		axis = Math::Vector3d(sample.components);
	if (alpha == -1)
		alpha = 1;
	if (alpha < 0 || alpha > 4 || scale < 0 || scale > 100 ||
	    fabs(axis.x()) > 100 || fabs(axis.y()) > 100 || fabs(axis.z()) > 100)
		return fail(error, name, "Invalid display opacity or scale");
	if (!alpha || !scale)
		return true;
	axis *= scale;

	const bool maskOnly = scene.name == "fx_overlay";
	const auto &file = source->string;
	if (!_meshes.contains(file)) {
		if (_meshes.size() >= 32)
			return fail(error, file, "HUD mesh limit exceeded");
		WorldMesh mesh;
		if (!mesh.load(*_store, file, error, maskOnly ? WorldMesh::kVignette : WorldMesh::kDisplay))
			return false;
		if (!mesh.palettes.empty() || mesh.vertices.size() > 4096 || mesh.indices.size() > 16384 ||
		    mesh.batches.size() > 16)
			return fail(error, file, "Expected a small static display mesh");
		_meshes[file] = Common::move(mesh);
	}
	const WorldMesh &mesh = _meshes[file];
	const bool vignette = mesh.batches.front().materialMode == 9;
	if (maskOnly && !vignette)
		return fail(error, name, "Incompatible display material");
	if (vignette && pose.position.z() < kNear)
		return true;
	if (!vignette) {
		_vertices.resize(mesh.vertices.size());
		for (uint i = 0; i < mesh.vertices.size(); ++i) {
			const auto &v = mesh.vertices[i];
			Math::Vector3d point(v.x * axis.x(), v.y * axis.y(), v.z * axis.z());
			pose.rotation.transform(point);
			point += pose.position;
			_vertices[i] = WorldPoint(point.x(), point.y(), point.z(), v.u, v.v);
			_vertices[i].alpha = alpha * v.alpha;
		}
	}
	const auto *overrides = get(props, key("Render Texture Overrides"), Value::kTextureOverrides);
	const auto *groups = get(props, kMaterialGroups, Value::kStringMap);
	for (const auto &batch : mesh.batches) {
		const auto &original = batch.textures[0];
		const auto material = overrides ? batch.texture(0, overrides->textureOverrides) : original;
		// Texture tracks refer to the source material even when an actor
		// replaces its image with a decal.
		WorldTexture textureLayer;
		if (dialog) {
			for (uint i = 0; i < dialog->targets().size(); ++i) {
				if (dialog->targets()[i].name.equalsIgnoreCase(name)) {
					textureLayer.layer(*dialog, i, Preferences::hash(original.c_str(), original.size()), elapsed);
					break;
				}
			}
		}
		const auto resolved = textureLayer.name.empty() ? scheduler.textureOverride(name, material) : textureLayer.name;
		const auto *image = texture(resolved, error);
		if (!image)
			return false;
		Math::Vector3d color(1, 1, 1);
		if (groups) {
			for (uint i = 0; i < groups->keys.size(); ++i) {
				if (!groups->keys[i].equalsIgnoreCase(original) || !scene.lights.contains(groups->strings[i]))
					continue;
				const uint index = scene.lights[groups->strings[i]];
				const auto &light = scene.properties(scheduler, index);
				const auto *rgb = get(light, key("Light Color"), Value::kColor);
				if (!rgb)
					return fail(error, name, "Missing display light color");
				color = Math::Vector3d(rgb->components);
				float strength = scalar(light, "Light Intensity", 1);
				if (dialog && dialog->sample(scene.names[index], key("Light Color"), elapsed, sample) && sample.type == MenuValue::kColor)
					color = Math::Vector3d(sample.components);
				if (dialog && dialog->sample(scene.names[index], key("Light Intensity"), elapsed, sample) && sample.type == MenuValue::kFloat)
					strength = sample.components[0];
				color *= strength;
			}
		}
		if (vignette) {
			for (uint i = 0; i < 3; ++i)
				if (!(color.getValue(i) >= 0 && color.getValue(i) <= 64))
					return fail(error, name, "Invalid display mask lighting");
			auto &mask = _masks[agent];
			if (!mask.project(mesh, resolved, *image, pose.position, axis, focal))
				return fail(error, name, "Invalid display mask projection");
			mask.subtract(frame, color, alpha);
			continue;
		}
		for (uint i = batch.minVertex; i <= batch.maxVertex; ++i) {
			textureLayer.map(mesh.vertices[i], _vertices[i]);
			_vertices[i].red = color.x();
			_vertices[i].green = color.y();
			_vertices[i].blue = color.z();
		}
		// The message backdrop reuses a map with a tiled center and a
		// transparent border. Its animated alpha applies to both batches.
		WorldPaint paint;
		paint.blend = WorldPaint::blendFor(batch.materialMode);
		paint.tile = batch.materialMode == 0;
		paint.ignoreAlpha = batch.materialMode == 0;
		paint.writeDepth = false;
		const uint16 *indices = &mesh.indices[batch.startIndex];
		for (uint i = 0; i < batch.triangleCount; ++i, indices += 3)
			_raster.triangle(*image, paint, _vertices[indices[0]], _vertices[indices[1]], _vertices[indices[2]]);
	}
	return true;
}

namespace {

void drawGlyph(Graphics::Surface &frame, const RGBAImage &atlas, const Common::Rect &glyph,
               float x, float y, float w, float h, const UITint &tint) {
	const float u0 = float(glyph.left) / atlas.width, u1 = float(glyph.right) / atlas.width;
	const float v0 = float(glyph.top) / atlas.height, v1 = float(glyph.bottom) / atlas.height;
	const UIVertex a{x, y, 1, u0, v0}, b{x + w, y, 1, u1, v0};
	const UIVertex c{x + w, y + h, 1, u1, v1}, d{x, y + h, 1, u0, v1};
	UIRaster::triangle(frame, viewport(), atlas, a, b, c, tint);
	UIRaster::triangle(frame, viewport(), atlas, a, c, d, tint);
}

UITint color(const PropertyValue &v) {
	return UITint(v.components[0], v.components[1], v.components[2], v.components[3]);
}

} // End of anonymous namespace

bool HudView::drawText(const ScriptScheduler &scheduler, Graphics::Surface &frame, const Scene &scene, uint agent,
                       const Math::Vector3d &position, float focal, bool externalParent, Diagnostic &error) {
	using Value = PropertyValue;
	if (position.z() < kNear)
		return true;
	const auto &props = scene.properties(scheduler, agent);
	const auto &name = scene.names[agent];
	const auto *content = get(props, key("Text String"), Value::kString);
	const auto *resource = get(props, key("Text Dialog Text Resource"), Value::kString);
	Common::String text = content ? content->string : Common::String();
	Common::String label = resource ? resource->string : Common::String();
	float elapsed;
	uint32 id;
	const auto *clip = scheduler.playingDialog(elapsed, id);
	MenuValue sample;
	if (clip && clip->sample(name, key("Text Dialog Text Resource"), elapsed, sample) && sample.type == MenuValue::kString) {
		label = sample.string;
		text.clear();
	}
	if (text.empty() && !label.empty()) {
		const auto *dialog = get(props, key("Text Dialog File"), Value::kDialogResourceHandle);
		if (!dialog || dialog->string.empty())
			return fail(error, name, "Missing display text dialog");
		// A single text agent can display several credit entries. Keep
		// the localized label while that key is held across frames.
		const Common::String cacheKey = dialog->string + "/" + label;
		if (!_labels.contains(cacheKey)) {
			if (!UITextReader::lookup(*_store, dialog->string, label, text, error))
				return false;
			if (_labels.size() >= 256)
				_labels.clear();
			_labels[cacheKey] = text;
		} else {
			text = _labels[cacheKey];
		}
	}
	// The separate fullscreen fade actor has no string. The game compositor
	// applies that overlay once, after combining every visible scene.
	if (text.empty())
		return true;
	const auto *font = get(props, key("Text Font"), Value::kFontHandle);
	const auto *resolution = get(props, kTextResolution, Value::kVector2);
	const float scale = scalar(props, "Text Scale", 1);
	const float kerning = scalar(props, "Text Kerning", 1);
	const float leading = scalar(props, "Text Leading", 1);
	const float width = scalar(props, "Text Width", 0);
	const float shadowHeight = scalar(props, "Text Shadow Height", 0);
	const int32 horizontal = integer(props, "Text Alignment Horizontal", Value::kTextAlignment, 2);
	const int32 vertical = integer(props, "Text Alignment Vertical", Value::kTextAlignment);
	const int32 maxLines = integer(props, "Text Max Lines To Display", Value::kInt);
	if (!font || !resolution || resolution->components[0] < 320 || resolution->components[0] > 8192 ||
	    resolution->components[1] < 180 || resolution->components[1] > 8192 || text.size() > 64 * 1024 ||
	    width < 0 || width > 256 || maxLines < 0 || maxLines > 128 ||
	    !(scale > 0 && scale <= 20 && kerning > 0 && kerning < 10 && leading > 0 && leading < 10) ||
	    fabs(shadowHeight) > 100 || (horizontal != 1 && horizontal != 2 && horizontal != 4) ||
	    (vertical != 0 && vertical != 8 && vertical != 16 && vertical != 32))
		return fail(error, name, "Invalid display text or metrics");
	const auto *typeface = face(font->string, error);
	if (!typeface)
		return false;
	Common::Array<FontLine> lines;
	if (!layoutText(text, typeface->glyphs, width, kerning, lines, 1024))
		return fail(error, name, "Missing glyph or excessive display text");
	const uint size = maxLines ? (uint)maxLines : lines.size();
	const uint pages = (lines.size() + size - 1) / size;
	const uint page = name == "ui_subtitle" ? scheduler.subtitlePage(pages) : 0;
	if (page >= pages)
		return true;
	const uint start = page * size;
	const uint count = MIN(size, lines.size() - start);
	const float lineLeading = lineSpacing(leading, externalParent);
	const float pixel = scale * kScreenWidth / resolution->components[0];
	SceneInlineVector stretch;
	stretch.x = stretch.y = stretch.z = 1;
	if (scheduler.textScale(scene.index, agent, stretch) &&
	    !(stretch.x >= 0 && stretch.x <= 20 && stretch.y >= 0 && stretch.y <= 20))
		return fail(error, name, "Invalid animated text scale");
	// A button can collapse its caption while keeping the hit plane active.
	if (!stretch.x || !stretch.y)
		return true;
	const float advance = pixel * kerning * stretch.x;
	const float height = typeface->height * pixel * stretch.y;
	const float total = height * (1 + (count - 1) * lineLeading);
	const float x = (kScreenWidth + 1) * .5f - focal * position.x() / position.z();
	float y = (kScreenHeight + 1) * .5f - focal * position.y() / position.z();
	y -= vertical == 8 ? 0 : vertical == 32 ? total : total * .5f;

	const auto *rgb = get(props, key("Text Color"), Value::kColor);
	const auto *shade = get(props, key("Text Shadow Color"), Value::kColor);
	UITint tint = rgb ? color(*rgb) : UITint();
	if (((clip && clip->sample(name, key("Text Color"), elapsed, sample)) ||
	     scheduler.timelineSample(scene.index, agent, key("Text Color"), sample)) && sample.type == MenuValue::kColor)
		tint = UITint(sample.components[0], sample.components[1], sample.components[2], sample.components[3]);
	if (tint.a <= 0)
		return true;
	if (integer(props, "Text Background", Value::kBool)) {
		const auto *bg = get(props, key("Text Background Color"), Value::kColor);
		if (!bg)
			return fail(error, name, "Missing display background color");
		RGBAImage white;
		white.width = white.height = 1;
		white.pixels.resize(4, 255);
		drawGlyph(frame, white, Common::Rect(1, 1), 0, kActiveTop, kScreenWidth, kActiveHeight, color(*bg));
	}
	for (bool shadow : {true, false}) {
		if (shadow && !shade)
			continue;
		UITint ink = shadow ? color(*shade) : tint;
		if (shadow)
			ink.a *= tint.a;
		const float offset = shadow ? shadowHeight * pixel : 0;
		for (uint i = 0; i < count; ++i) {
			const auto &line = lines[start + i];
			const float w = line.width * advance;
			const float left = x - (horizontal == 2 ? w * .5f : horizontal == 4 ? w : 0);
			uint pen = 0;
			for (uint j = line.first; j < line.end; ++j) {
				const auto &glyph = typeface->glyphs[(byte)text[j]];
				if (text[j] != ' ') {
					const float gx = left + pen * advance + offset;
					const float gy = y + i * height * lineLeading + offset;
					const float widthPixels = glyph.width() * advance;
					drawGlyph(frame, typeface->image, glyph, gx, gy, widthPixels, height, ink);
					if (!shadow && name == "ui_subtitle" && gx + widthPixels > 0 && gx < kScreenWidth &&
					    gy + height > kActiveTop && gy < kActiveTop + kActiveHeight)
						_drawnSubtitle = scheduler.subtitleId();
				}
				pen += glyph.width();
			}
		}
	}
	return true;
}

float HudView::lineSpacing(float leading, bool externallyPinned) {
	return externallyPinned ? MAX(1.0f, leading) : leading;
}

bool HudView::drawScene(const ScriptScheduler &scheduler, Graphics::Surface &frame, const Scene &scene,
                        Diagnostic &error) {
	using Value = PropertyValue;
	const auto &stack = scheduler.scenes()[scene.index].cameraStack;
	const uint view = stack.empty() ? uint(scene.camera) : stack.back();
	AgentPose camera;
	if (view >= scene.names.size())
		return fail(error, scene.name, "Invalid display camera");
	if (!scheduler.worldPose(scene.index, view, camera, error))
		return false;
	camera.rotation = camera.rotation.inverse();
	float fov = scalar(scene.properties(scheduler, view), "Field of View", 0);
	float elapsed;
	uint32 id;
	const auto *dialog = scheduler.playingDialog(elapsed, id);
	MenuValue sample;
	if (((dialog && dialog->sample(scene.names[view], key("Field of View"), elapsed, sample)) ||
	     scheduler.timelineSample(scene.index, view, key("Field of View"), sample)) && sample.type == MenuValue::kFloat)
		fov = sample.components[0];
	if (!(fov >= 1 && fov <= 160))
		return fail(error, scene.name, "Invalid display field of view");
	const float focal = kActiveHeight * .5f / tan(fov * .75f * M_PI / 360.0);
	if (scene.models && !scene.models->draw(*_store, scheduler, frame, error))
		return false;
	bool prepared = false;
	for (const auto &layer : scene.layers) {
		const uint i = layer.agent;
		if (scheduler.isAgentHidden(scene.index, i))
			continue;
		AgentPose pose;
		bool externalParent = false;
		if (!scheduler.worldPose(scene.index, i, pose, error)) {
			if (error.code != "agent_pose.external_parent")
				return false;
			if (!layer.text) {
				// An overlay can include effects attached to a different UI
				// scene. They have no local pose until their parent is present.
				error.clear();
				continue;
			}
			// Some screen text is parented to an external pin that is not part
			// of the local overlay. Keep the authored local chain and use its
			// accumulated pose as the screen-space anchor.
			if (!scheduler.hudTextPose(scene.index, i, pose, error))
				return false;
			externalParent = true;
		}
		pose.position -= camera.position;
		camera.rotation.transform(pose.position);
		pose.rotation = camera.rotation * pose.rotation;
		if (layer.text) {
			if (!drawText(scheduler, frame, scene, i, pose.position, focal, externalParent, error))
				return false;
			continue;
		}
		const auto &name = scene.names[i];
		const auto &props = scene.properties(scheduler, i);
		const bool trigger = name == "ui_main_inventoryTrigger";
		const bool selectable = integer(props, "Game Selectable", Value::kBool) != 0;
		const auto *lo = get(props, key("Extents Min"), Value::kVector3);
		const auto *hi = get(props, key("Extents Max"), Value::kVector3);
		if (trigger && !hitPlane(lo, hi))
			return fail(error, name, "Invalid inventory trigger plane");
		if (scene.name != "fx_overlay" && hitPlane(lo, hi) && (trigger || scheduler.agentSelectable(name, selectable))) {
			_hits.emplace_back();
			auto &hit = _hits.back();
			hit.name = name;
			hit.trigger = trigger;
			hit.low = Math::Vector3d(lo->components);
			hit.high = Math::Vector3d(hi->components);
			hit.focal = focal;
			hit.camera.rotation = pose.rotation.inverse();
			hit.camera.position = pose.position * -1.f;
			hit.camera.rotation.transform(hit.camera.position);
		}
		const auto *mesh = get(props, key("D3D Mesh"), Value::kD3DMeshHandle);
		if (scene.models || !mesh || mesh->string.empty())
			continue;
		if (!prepared && scene.name != "fx_overlay") {
			if (!_raster.begin(frame, viewport(), focal, kNear))
				return fail(error, name, "Invalid display surface or projection");
			prepared = true;
		}
		if (!drawMesh(scheduler, frame, scene, i, pose, focal, error))
			return false;
	}
	return true;
}

bool HudView::render(const ScriptScheduler &scheduler, Graphics::Surface &frame, Pass pass, Diagnostic &error) {
	error.clear();
	_modal = false;
	_drawnSubtitle = 0;
	_hits.clear();
	if (!_store || !frame.getPixels() || frame.w != kScreenWidth || frame.h != kScreenHeight ||
	    frame.format != Graphics::PixelFormat::createFormatRGBA32() || frame.pitch < kScreenWidth * 4 ||
	    int64(frame.pitch) * frame.h > 0x7fffffff)
		return fail(error, "HUD", "Expected a loaded display and the game RGBA surface");
	if (!refresh(scheduler, error))
		return false;
	for (const auto &scene : _scenes) {
		const bool dialog = scene.name.equalsIgnoreCase("ui_dialogbox");
		const bool title = scene.name == "ui_titlecards" || scene.name == "fx_overlay";
		if (scheduler.scenes()[scene.index].hidden || title != (pass == kTitles) ||
		    (pass == kMenu && !dialog && scene.name != "ui_overlay"))
			continue;
		// The dialog input map owns the pointer even outside its buttons.
		if (dialog) {
			_modal = true;
			_hits.clear();
		}
		if (!drawScene(scheduler, frame, scene, error)) {
			_hits.clear();
			return false;
		}
	}
	return true;
}

bool HudView::draw(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error) {
	return drawTitles(scheduler, frame, error) && drawOverlay(scheduler, frame, error);
}

bool HudView::drawTitles(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error) {
	return render(scheduler, frame, kTitles, error);
}

bool HudView::drawOverlay(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error) {
	return render(scheduler, frame, kOverlay, error);
}

bool HudView::drawMenu(const ScriptScheduler &scheduler, Graphics::Surface &frame, Diagnostic &error) {
	return render(scheduler, frame, kMenu, error);
}

Common::String HudView::pick(int x, int y) const {
	return hitTest(x, y, false);
}

Common::String HudView::triggerAt(int x, int y) const {
	return hitTest(x, y, true);
}

Common::String HudView::hitTest(int x, int y, bool trigger) const {
	if (x < 0 || x >= kScreenWidth || y < kActiveTop || y >= kActiveTop + kActiveHeight)
		return {};
	// A nonselectable trigger can overlap a clickable control. Intersect
	// the authored planes in local space, independently of render scaling.
	for (uint i = _hits.size(); i; --i) {
		const auto &hit = _hits[i - 1];
		if (hit.trigger != trigger)
			continue;
		Math::Vector3d ray(kScreenWidth / 2 - x, kScreenHeight / 2 - y, hit.focal);
		hit.camera.rotation.transform(ray);
		if (fabs(ray.z()) < .00001f)
			continue;
		const float t = -hit.camera.position.z() / ray.z();
		if (t * hit.focal < kNear)
			continue;
		const auto point = hit.camera.position + ray * t;
		if (point.x() >= hit.low.x() && point.x() <= hit.high.x() &&
		    point.y() >= hit.low.y() && point.y() <= hit.high.y())
			return hit.name;
	}
	return {};
}

} // End of namespace Telltale
