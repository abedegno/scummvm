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

#include "graphics/surface.h"

#include "telltale/fonts.h"
#include "telltale/legal_card.h"
#include "telltale/preferences.h"
#include "telltale/property_sets.h"
#include "telltale/ui_text.h"

namespace Telltale {
namespace {

bool fail(Diagnostic &error, const Common::String &agent, const char *detail) {
	error.code = "legal_card";
	error.resource = agent;
	error.detail = detail;
	return false;
}

bool loadLayer(const ResourceStore &store, const SceneDefinition &scene, const char *suffix,
               float pixelsPerUnit, CardLayer &layer, Diagnostic &error) {
	const Common::String name = Common::String("ui_legal_") + suffix;
	for (const SceneAgent &agent : scene.agents) {
		if (agent.name != name)
			continue;
		SceneInlineTransform transform;
		TextureDefinition texture;
		const Common::String filename = Common::String("ui_titlecard_") + suffix + ".d3dtx";
		if (!SceneInlineReader::parse(agent.inlineBytes, transform, error) ||
		    !TextureReader::load(store, filename, texture, error) ||
		    !TextureReader::decodeRGBA(texture, layer.pixels, error))
			return false;
		if (transform.renderGlobalScale <= 0 || transform.renderGlobalScale > 4)
			return fail(error, agent.name, "Unsupported title card scale");
		layer.scale = transform.renderGlobalScale * pixelsPerUnit / 100.0f;
		layer.position = transform.position;
		layer.width = texture.width;
		layer.height = texture.height;
		return true;
	}
	return fail(error, name, "Missing title card agent");
}

bool loadText(const ResourceStore &store, const SceneDefinition &scene, CardLayer &layer, Diagnostic &error) {
	for (const SceneAgent &agent : scene.agents) {
		if (agent.name != "ui_legal_legaltext")
			continue;
		SceneInlineTransform transform;
		PropertySet props;
		if (agent.propertyResources.size() != 1)
			return fail(error, agent.name, "Expected one text property set");
		if (!SceneInlineReader::parse(agent.inlineBytes, transform, error) ||
		    !PropertySetReader::load(store, agent.propertyResources[0], props, error))
			return false;

		const auto dialog = props.entries.find(Preferences::hash("Text Dialog File", 16));
		const auto font = props.entries.find(Preferences::hash("Text Font", 9));
		const auto screen = props.entries.find(0x2b3f4258551c074fULL);
		if (dialog == props.entries.end() || dialog->_value.type != PropertyValue::kDialogResourceHandle ||
		    font == props.entries.end() || font->_value.type != PropertyValue::kFontHandle ||
		    screen == props.entries.end() || screen->_value.type != PropertyValue::kVector2 ||
		    !(transform.textScale > 0 && transform.textScale <= 4) ||
		    !(screen->_value.components[0] >= 320 && screen->_value.components[0] <= 8192)) {
			return fail(error, agent.name, "Invalid text properties");
		}
		Common::String notice;
		FontDefinition face;
		const Common::String &name = transform.textFont.empty() ? font->_value.string : transform.textFont;
		if (!UITextReader::lookup(store, dialog->_value.string, transform.textKey, notice, error) ||
		    !FontReader::load(store, name, face, error) || !face.renderCentered(notice, layer, error))
			return false;
		layer.position = transform.position;
		layer.scale = transform.textScale * LegalCard::kWidth / screen->_value.components[0];
		return true;
	}
	return fail(error, "ui_legal_legaltext", "Missing legal text agent");
}

// The four legal meshes use 100 source texels per world unit before their global scale.
void drawLayer(Graphics::Surface &frame, const CardLayer &layer, const SceneInlineVector &camera,
               float pixelsPerUnit, bool inspect) {
	const float scale = inspect ? 1.0f : layer.scale;
	const int width = (int)(layer.width * scale + 0.5f);
	const int height = (int)(layer.height * scale + 0.5f);
	const float dx = inspect ? 0 : camera.x - layer.position.x;
	const float dy = inspect ? 0 : camera.y - layer.position.y;
	if (dx < -100 || dx > 100 || dy < -100 || dy > 100 || !width || !height)
		return;
	const int left = (int)((frame.w - width) * 0.5f + dx * pixelsPerUnit + 0.5f);
	const int top = (int)((frame.h - height) * 0.5f + dy * pixelsPerUnit + 0.5f);
	for (int y = MAX(0, -top); y < MIN(height, frame.h - top); ++y) {
		const uint startY = y * layer.height / height;
		const uint endY = MAX(startY + 1, (y + 1) * layer.height / height);
		for (int x = MAX(0, -left); x < MIN(width, frame.w - left); ++x) {
			const uint startX = x * layer.width / width;
			const uint endX = MAX(startX + 1, (x + 1) * layer.width / width);
			// Average premultiplied samples so transparent texels do not bleed into edges.
			uint64 rgb[3] = {};
			uint alpha = 0;
			for (uint v = startY; v < endY; ++v) {
				const byte *src = layer.pixels.data() + 4 * (v * layer.width + startX);
				for (uint u = startX; u < endX; ++u, src += 4) {
					alpha += src[3];
					for (int c = 0; c < 3; ++c)
						rgb[c] += src[c] * src[3];
				}
			}
			const uint64 weight = 255ULL * (endY - startY) * (endX - startX);
			byte *dst = (byte *)frame.getBasePtr(left + x, top + y);
			for (int c = 0; c < 3; ++c)
				dst[c] = (rgb[c] + dst[c] * (weight - alpha) + weight / 2) / weight;
		}
	}
}

} // End of anonymous namespace

bool LegalCard::load(const ResourceStore &store, const SceneDefinition &scene, Diagnostic &error) {
	SceneInlineTransform camera;
	float pixelsPerUnit = 0;
	for (const SceneAgent &agent : scene.agents) {
		if (agent.name == "cam_legal") {
			PropertySet properties;
			if (agent.propertyResources.size() != 1)
				return fail(error, agent.name, "Expected one camera property set");
			if (!SceneInlineReader::parse(agent.inlineBytes, camera, error) ||
			    !PropertySetReader::load(store, agent.propertyResources[0], properties, error))
				return false;
			const auto fov = properties.entries.find(Preferences::hash("Field of View", 13));
			if (fov == properties.entries.end() || fov->_value.type != PropertyValue::kFloat)
				break;
			const double degrees = fov->_value.components[0];
			if (!(degrees > 0 && degrees < 180 && camera.position.z < 0))
				break;
			// Same vertical field of view as the UI scripts, with a 16:9 viewport.
			const double halfHeight = -camera.position.z * tan(degrees * 0.75 * M_PI / 360.0);
			pixelsPerUnit = kWidth * 9.0 / (32.0 * halfHeight);
			break;
		}
	}
	if (!(pixelsPerUnit >= 1 && pixelsPerUnit <= 100))
		return fail(error, "cam_legal", "Invalid legal scene camera");

	LegalCard staged;
	static const char *const names[] = {"logoLucasArts", "logoTelltaleGames", "logotypeLucasArts", "logotypeTelltaleGames"};
	static_assert(ARRAYSIZE(names) == kArtworkCount, "Incorrect artwork count");
	for (uint i = 0; i < ARRAYSIZE(names); ++i) {
		if (!loadLayer(store, scene, names[i], pixelsPerUnit, staged._artwork[i], error))
			return false;
	}
	if (!loadText(store, scene, staged._notice, error))
		return false;
	staged._camera = camera.position;
	staged._pixelsPerUnit = pixelsPerUnit;
	*this = Common::move(staged);
	return true;
}

void LegalCard::draw(Graphics::Surface &frame, uint page, byte background) const {
	assert(page <= kArtworkCount);
	assert(frame.w == kWidth && frame.h == kHeight && frame.format == Graphics::PixelFormat::createFormatRGBA32());
	frame.fillRect(Common::Rect(kWidth, kHeight), frame.format.RGBToColor(background, background, background));
	if (page == 0) {
		for (const CardLayer &layer : _artwork)
			drawLayer(frame, layer, _camera, _pixelsPerUnit, false);
		drawLayer(frame, _notice, _camera, _pixelsPerUnit, false);
	} else {
		const CardLayer &layer = _artwork[page - 1];
		drawLayer(frame, layer, _camera, _pixelsPerUnit, true);
	}
}

} // End of namespace Telltale
