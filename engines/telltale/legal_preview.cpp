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

#include "common/config-manager.h"
#include "common/events.h"
#include "common/system.h"
#include "engines/util.h"
#include "graphics/surface.h"

#include "telltale/legal_card.h"
#include "telltale/telltale.h"

namespace Telltale {
namespace {

bool writePreview(const Graphics::Surface &frame, const LegalCard &card) {
	Common::FSNode file(ConfMan.getPath("telltale_preview_output"));
	Common::ScopedPtr<Common::SeekableWriteStream> out(file.createExclusiveWriteStream());
	const uint size = frame.pitch * frame.h;
	if (!out || out->write(frame.getPixels(), size) != size)
		return false;
	for (uint i = 0; i < LegalCard::kArtworkCount; ++i) {
		const ByteBuffer &pixels = card.artwork(i);
		if (out->write(pixels.data(), pixels.size()) != pixels.size())
			return false;
	}
	out->finalize();
	return !out->err();
}

} // End of anonymous namespace

Common::Error TelltaleEngine::previewLegal(const Common::FSNode &root) {
	ResourceStore store;
	SceneDefinition scene;
	Diagnostic error;
	if (!store.open(root, ReadLimits(), error) || !SceneReader::load(store, "ui_legal", scene, error))
		return Common::Error(Common::kReadingFailed, error.detail);

	LegalCard card;
	if (!card.load(store, scene, error))
		return Common::Error(Common::kReadingFailed, error.detail);
	store.close();

	initGraphics(LegalCard::kWidth, LegalCard::kHeight, nullptr);
	const Graphics::PixelFormat format = _system->getScreenFormat();
	if (format.bytesPerPixel < 2)
		return Common::kUnsupportedColorMode;

	int page = 0;
	bool light = false;
	bool redraw = true;
	while (!shouldQuit()) {
		if (redraw) {
			Graphics::Surface frame;
			frame.create(LegalCard::kWidth, LegalCard::kHeight, Graphics::PixelFormat::createFormatRGBA32());
			card.draw(frame, page, light ? 192 : 0);

			Graphics::Surface *screen = frame.convertTo(format);
			_system->copyRectToScreen(screen->getPixels(), screen->pitch, 0, 0, LegalCard::kWidth, LegalCard::kHeight);
			_system->updateScreen();
			screen->free();
			delete screen;
			if (ConfMan.hasKey("telltale_preview_output")) {
				const bool saved = writePreview(frame, card);
				frame.free();
				return saved ? Common::kNoError : Common::kWritingFailed;
			}
			frame.free();
			redraw = false;
		}
		Common::Event event;
		while (_system->getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_SCREEN_CHANGED)
				redraw = true;
			if (event.type != Common::EVENT_KEYDOWN)
				continue;
			switch (event.kbd.keycode) {
			case Common::KEYCODE_ESCAPE:
				return Common::kNoError;
			case Common::KEYCODE_SPACE:
				light = !light;
				break;
			case Common::KEYCODE_LEFT:
				page = (page + LegalCard::kArtworkCount) % (LegalCard::kArtworkCount + 1);
				break;
			case Common::KEYCODE_RIGHT:
				page = (page + 1) % (LegalCard::kArtworkCount + 1);
				break;
			default:
				continue;
			}
			redraw = true;
		}
		_system->delayMillis(16);
	}
	return Common::kNoError;
}

} // End of namespace Telltale
