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

/*
 * ScummVM-PS2+: ScummEngine_v7 for the standalone Rebel Assault engine.
 * This is the class the engine plugin instantiates: it sets up the screen and
 * hands control to InsaneRebel1 / InsaneRebel2, as ScummEngine_v7 does upstream.
 */

#ifndef REBEL_SCUMM_V7_H
#define REBEL_SCUMM_V7_H

#include "rebel/scumm.h"

namespace Rebel {

class ScummEngine_v7 : public ScummEngine {
public:
	ScummEngine_v7(OSystem *syst, const GameSettings &game, Common::Language language);
	~ScummEngine_v7() override;

	bool _smushVideoShouldFinish;
	bool _smushActive;

	Insane *_insane;
	SmushPlayer *_splayer;

	Insane *getInsane() { return _insane; }
	bool isSmushActive() { return _smushActive; }

	void translateText(const byte *text, byte *trans_buff, int transBufferSize) override;

	// Engine
	Common::Error run() override;
	bool hasFeature(EngineFeature f) const override;
	void syncSoundSettings() override;
	Common::Error loadGameState(int slot) override;
	bool canLoadGameStateCurrently() override;
	Common::Error saveGameState(int slot, const Common::String &desc) override;
	bool canSaveGameStateCurrently() override;

private:
	void registerDefaults();
	void addDataSubdirectories();
};

} // End of namespace Rebel

#endif
