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
 * ScummVM-PS2+: the parts of the Insane base class that the Rebel Assault
 * subclasses use. Upstream these live in insane/ft/ (Full Throttle), which
 * this engine does not build. Bodies follow upstream insane/ft/insane.cpp
 * and insane/ft/insane_scenes.cpp; the Full Throttle scene machinery is
 * left out, since its state never leaves its initial values for Rebel.
 */

#include "rebel/scumm_v7.h"
#include "rebel/nut_renderer.h"
#include "rebel/insane/insane.h"

namespace Rebel {

Insane::Insane() {
	_vm = nullptr;
	_player = nullptr;
	_speed = 12;
	_insaneIsRunning = false;

	_sceneData1Loaded = 0;
	_keyboardDisable = 0;
	_needSceneSwitch = false;
	_smush_isSanFileSetup = false;
	_val115_ = false;
	memset(_iactBits, 0, sizeof(_iactBits));

	_smush_roadrashRip = nullptr;
	_smush_roadrsh2Rip = nullptr;
	_smush_roadrsh3Rip = nullptr;
	_smush_goglpaltRip = nullptr;
	_smush_tovista1Flu = nullptr;
	_smush_tovista2Flu = nullptr;
	_smush_toranchFlu = nullptr;
	_smush_minedrivFlu = nullptr;
	_smush_minefiteFlu = nullptr;
	_smush_bencutNut = nullptr;
	_smush_bensgoggNut = nullptr;
	_smush_iconsNut = nullptr;
	_smush_icons2Nut = nullptr;
}

Insane::~Insane() {
	free(_smush_roadrashRip);
	free(_smush_roadrsh2Rip);
	free(_smush_roadrsh3Rip);
	free(_smush_goglpaltRip);
	free(_smush_tovista1Flu);
	free(_smush_tovista2Flu);
	free(_smush_toranchFlu);
	free(_smush_minedrivFlu);
	free(_smush_minefiteFlu);

	delete _smush_bencutNut;
	delete _smush_bensgoggNut;
	delete _smush_iconsNut;
	delete _smush_icons2Nut;
}

void Insane::setSmushPlayer(SmushPlayer *player) {
	_player = player;
}

void Insane::procPreRendering(byte *renderBitmap) {
	// Upstream also switches Full Throttle scenes here; for Rebel
	// _needSceneSwitch and _sceneData1Loaded are never set.
	_smush_isSanFileSetup = 0;
	_val115_ = (_sceneData1Loaded != 0);
}

void Insane::procPostRendering(byte *renderBitmap, int32 codecparam, int32 setupsan12,
		int32 setupsan13, int32 curFrame, int32 maxFrame) {
}

void Insane::procIACT(byte *renderBitmap, int32 codecparam, int32 setupsan12,
		int32 setupsan13, Common::SeekableReadStream &b, int32 size, int32 flags,
		int16 par1, int16 par2, int16 par3, int16 par4) {
}

void Insane::procSKIP(int32 subSize, Common::SeekableReadStream &b) {
}

int32 Insane::processMouse() {
	return _vm->VAR(_vm->VAR_LEFTBTN_HOLD) ? 1 : 0;
}

bool Insane::isBitSet(int n) {
	assert(n < 0x200);
	return (_iactBits[n] != 0);
}

void Insane::setBit(int n) {
	assert(n < 0x200);
	_iactBits[n] = 1;
}

void Insane::clearBit(int n) {
	assert(n < 0x80);
	_iactBits[n] = 0;
}

} // End of namespace Rebel
