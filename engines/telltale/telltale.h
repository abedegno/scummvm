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

#ifndef TELLTALE_TELLTALE_H
#define TELLTALE_TELLTALE_H

#include "engines/engine.h"

struct ADGameDescription;

namespace Telltale {

class TelltaleEngine : public Engine {
public:
	TelltaleEngine(OSystem *system, const ADGameDescription *desc);
	~TelltaleEngine() override;

	Common::Error run() override;
	bool hasFeature(EngineFeature feature) const override;
	bool canSaveGameStateCurrently(Common::U32String *message = nullptr) override;
	bool canLoadGameStateCurrently(Common::U32String *message = nullptr) override;
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave = false) override;
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override;

private:
	struct SaveContext;
	SaveContext *_saves = nullptr;
	const ADGameDescription *_gameDescription = nullptr;

	Common::Error playGame(const Common::FSNode &root);
	Common::Error previewLegal(const Common::FSNode &root);
};

} // End of namespace Telltale

#endif
