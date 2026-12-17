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
 * ScummVM-PS2+: slim ScummEngine for the standalone Rebel Assault engine.
 *
 * In current ScummVM, Rebel Assault 1 & 2 live inside the SCUMM engine and
 * use only a small part of ScummEngine (screen, mixer, input, files, saves).
 * This header provides exactly that part, under the names the upstream code
 * expects, so engines/rebel/insane and engines/rebel/smush stay close to
 * upstream. Nothing here runs SCUMM scripts.
 */

#ifndef REBEL_SCUMM_H
#define REBEL_SCUMM_H

#include "rebel/compat.h"

#include "common/events.h"
#include "common/language.h"
#include "common/platform.h"
#include "common/random.h"
#include "common/rect.h"
#include "common/savefile.h"
#include "common/str.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/debug.h"
#include "common/debug-channels.h"

#include "engines/engine.h"
#include "graphics/surface.h"
#include "graphics/palette.h"
#include "audio/mixer.h"

#include "rebel/file.h"

namespace Rebel {

class ScummFile;
class BaseScummFile;
class Sound;
class MacGui;
class IMuseDigital;
class Insane;
class SmushPlayer;

enum {
	DEBUG_GENERAL = 1 << 0,
	DEBUG_SMUSH   = 1 << 1,
	DEBUG_INSANE  = 1 << 2
};

enum GameId {
	GID_UNUSED = 0,
	GID_FT,
	GID_DIG,
	GID_CMI,
	GID_REBEL1,
	GID_REBEL2
};

enum GameFeatures {
	GF_DEMO        = 1 << 0,
	GF_TESTING     = 1 << 1,
	GF_16BIT_COLOR = 1 << 2
};

/** The subset of upstream GameSettings that the Rebel code reads. */
struct GameSettings {
	const char *gameid;
	const char *variant;
	const char *preferredTag;
	byte id;
	byte version;
	byte heversion;
	int midi;
	uint32 features;
	Common::Platform platform;
	const char *guioptions;
};

enum ScummAction {
	kScummActionNone,
	kScummActionInsaneDownLeft,
	kScummActionInsaneDown,
	kScummActionInsaneDownRight,
	kScummActionInsaneLeft,
	kScummActionInsaneRight,
	kScummActionInsaneUpLeft,
	kScummActionInsaneUp,
	kScummActionInsaneUpRight,
	kScummActionInsaneAttack,
	kScummActionInsaneSwitch,
	kScummActionInsaneCheat,
	kScummActionInsaneBack,
	kScummActionInsaneSkip,

	kScummActionCount
};

enum ScummBackendAction {
	kScummBackendActionRebel1AxisUp = 11000,
	kScummBackendActionRebel1AxisDown,
	kScummBackendActionRebel1AxisLeft,
	kScummBackendActionRebel1AxisRight,
	kScummBackendActionRebel2AxisUp,
	kScummBackendActionRebel2AxisDown,
	kScummBackendActionRebel2AxisLeft,
	kScummBackendActionRebel2AxisRight
};

enum VirtScreenNumber {
	kMainVirtScreen = 0,
	kTextVirtScreen = 1,
	kVerbVirtScreen = 2,
	kBannerVirtScreen = 3
};

/** Upstream VirtScreen, reduced to what the SMUSH player touches. */
struct VirtScreen : Graphics::Surface {
	VirtScreenNumber number;
	uint16 topline;
	uint16 xstart;
	bool hasTwoBuffers;
	byte *backBuf;

	VirtScreen() : number(kMainVirtScreen), topline(0), xstart(0), hasTwoBuffers(false), backBuf(0) {}

	byte *getPixels(int x, int y) {
		return (byte *)Graphics::Surface::getBasePtr(xstart + x, y);
	}
	const byte *getPixels(int x, int y) const {
		return (const byte *)Graphics::Surface::getBasePtr(xstart + x, y);
	}
	byte *getBackPixels(int x, int y) {
		return backBuf + y * pitch + (xstart + x) * format.bytesPerPixel;
	}
};

/** Save metadata read from the shared Insane save header. */
struct SaveStateMetaInfos {
	uint32 date;
	uint16 time;
	uint32 playtime;
};

/** Only _numStrips is read (and restored) by the SMUSH player. */
struct Gdi {
	int _numStrips;
	Gdi() : _numStrips(40) {}
};

class ScummEngine : public ::Engine {
public:
	using ::Engine::_saveFileMan;   // public upstream, protected in 1.7.0

	ScummEngine(OSystem *syst, const GameSettings &game, Common::Language language);
	virtual ~ScummEngine();

	// --- Game ----------------------------------------------------------
	GameSettings _game;
	Common::Language _language;
	Common::RandomSource _rnd;

	// --- Screen --------------------------------------------------------
	int _screenWidth, _screenHeight;
	VirtScreen _virtscr[4];
	Gdi _gdiStorage;
	Gdi *_gdi;
	Graphics::Surface *_macScreen;     // always null: no Mac hi-res screen
	int _macScreenDrawOffset;
	MacGui *_macGui;                   // always null
	bool _useGammaCorrection;
	bool _fullRedraw;

	void markRectAsDirty(VirtScreenNumber virt, int left, int right, int top, int bottom, int dirtybit = 0);
	void markRectAsDirty(VirtScreenNumber virt, const Common::Rect &rect, int dirtybit = 0) {
		markRectAsDirty(virt, rect.left, rect.right, rect.top, rect.bottom, dirtybit);
	}
	void setDirtyColors(int min, int max) {}
	void mac_drawBufferToScreen(const byte *buffer, int pitch, int x, int y, int width, int height) {}

	// --- Text (CJK is never active on the PS2 build) ------------------
	bool _useCJKMode;
	int _2byteWidth, _2byteHeight;
	byte _newLineCharacter;
	byte *get2byteCharPtr(int idx) { return 0; }
	virtual void translateText(const byte *text, byte *trans_buff, int transBufferSize);

	// --- Sound ---------------------------------------------------------
	Sound *_sound;
	IMuseDigital *_imuseDigital;       // always null: Rebel uses its own mixer
	void scummLoop_handleSound() {}

	// --- Input ---------------------------------------------------------
	Common::Point _mouse;
	bool _actionMap[kScummActionCount];
	int getActionState(ScummAction action) { return _actionMap[action] ? 1 : 0; }
	virtual void parseEvents();
	virtual void processInput();

	// SCUMM variables: the Rebel code only reads VAR_LEFTBTN_HOLD.
	byte VAR_LEFTBTN_HOLD;
	int32 _scummVars[256];
	int32 &VAR(int var) { return _scummVars[var & 0xFF]; }

	// --- Files ---------------------------------------------------------
	bool openFile(BaseScummFile &file, const Common::Path &filename, bool resourceFile = false);
	ScummFile *instantiateScummFile(bool indexPAKFiles = true);

	// --- Saves ---------------------------------------------------------
	byte _saveLoadFlag;
	Common::String makeSavegameName(int slot, bool temporary) const {
		return makeSavegameName(_targetName, slot, temporary);
	}
	static Common::String makeSavegameName(const Common::String &target, int slot, bool temporary);
	Common::SeekableReadStream *openSaveFileForReading(int slot, bool compat, Common::String &fileName);
	Common::WriteStream *openSaveFileForWriting(int slot, bool compat, Common::String &fileName);

	bool shouldQuit() const { return ::Engine::shouldQuit(); }
};

} // End of namespace Rebel

#endif
