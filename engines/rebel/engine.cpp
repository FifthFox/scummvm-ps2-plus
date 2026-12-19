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
 * ScummVM-PS2+: the slim ScummEngine / ScummEngine_v7 behind the standalone
 * Rebel Assault engine. Setup and the game loop follow
 * ScummEngine_v7::setupScumm() and ScummEngine::go() in current ScummVM
 * (engines/scumm/scumm.cpp) for GID_REBEL1 / GID_REBEL2.
 */

#include "common/config-manager.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/archive.h"
#include "common/savefile.h"
#include "common/substream.h"

#include "engines/util.h"
#include "graphics/cursorman.h"

#include "rebel/scumm_v7.h"
#include "rebel/file.h"
#include "rebel/sound.h"
#include "rebel/insane/rebel1/rebel.h"
#include "rebel/insane/rebel2/rebel.h"
#include "rebel/insane/rebel2/mac_archive.h"
#include "rebel/smush/rebel/smush_player_ra1.h"
#include "rebel/smush/rebel/smush_player_ra2.h"

namespace Rebel {

// Mac Rebel Assault II keeps its data in SCUMM Mac container files: a
// big-endian (offset, length) header pointing at an index of 40-byte entries
// (start, size, 32-byte name). Upstream's insane/rebel2/mac_archive.cpp reads
// them through the modern ScummFile::openSubFile, which this engine's slim
// ScummFile does not have, so this self-contained reader is used instead.
namespace {

class Rebel2MacBundle : public Common::Archive {
public:
	explicit Rebel2MacBundle(const Common::String &filename) : _filename(filename) {}

	bool load() {
		Common::File file;
		if (!file.open(_filename))
			return false;
		const uint32 fileSize = file.size();
		if (fileSize < 8)
			return false;
		const uint32 offset = file.readUint32BE();
		const uint32 length = file.readUint32BE();
		if (!length || length % 40 || (uint64)offset + length > fileSize || !file.seek(offset))
			return false;
		for (uint32 i = 0; i < length / 40; ++i) {
			Entry e;
			e.start = file.readUint32BE();
			e.size = file.readUint32BE();
			char name[33];
			if (file.read(name, 32) != 32)
				return false;
			name[32] = 0;
			if (!name[0] || (uint64)e.start + e.size > fileSize)
				return false;
			e.name = name;
			_entries.push_back(e);
		}
		return !file.err();
	}

	virtual bool hasFile(const Common::String &name) const {
		return find(name) != 0;
	}

	virtual int listMembers(Common::ArchiveMemberList &list) const {
		for (uint i = 0; i < _entries.size(); ++i)
			list.push_back(Common::ArchiveMemberPtr(new Common::GenericArchiveMember(_entries[i].name, const_cast<Rebel2MacBundle *>(this))));
		return _entries.size();
	}

	virtual const Common::ArchiveMemberPtr getMember(const Common::String &name) const {
		const Entry *e = find(name);
		if (!e)
			return Common::ArchiveMemberPtr();
		return Common::ArchiveMemberPtr(new Common::GenericArchiveMember(e->name, const_cast<Rebel2MacBundle *>(this)));
	}

	virtual Common::SeekableReadStream *createReadStreamForMember(const Common::String &name) const {
		const Entry *e = find(name);
		if (!e)
			return 0;
		Common::File *file = new Common::File();
		if (!file->open(_filename)) {
			delete file;
			return 0;
		}
		return new Common::SeekableSubReadStream(file, e->start, e->start + e->size, DisposeAfterUse::YES);
	}

private:
	struct Entry {
		Common::String name;
		uint32 start, size;
	};

	// Members are looked up by file name only: the game asks for DOS paths
	// such as "SYSTM/GAME_E.TRS", the bundle stores "GAME_E.TRS".
	const Entry *find(const Common::String &path) const {
		const char *base = strrchr(path.c_str(), '/');
		base = base ? base + 1 : path.c_str();
		for (uint i = 0; i < _entries.size(); ++i)
			if (_entries[i].name.equalsIgnoreCase(base))
				return &_entries[i];
		return 0;
	}

	Common::String _filename;
	Common::Array<Entry> _entries;
};

} // End of anonymous namespace

Common::Archive *createRebel2MacArchive(const ScummEngine *vm, const Common::Path &filename) {
	Rebel2MacBundle *bundle = new Rebel2MacBundle(filename);
	if (bundle->load())
		return bundle;
	delete bundle;
	return nullptr;
}

// ---------------------------------------------------------------------------
// ScummEngine
// ---------------------------------------------------------------------------

ScummEngine::ScummEngine(OSystem *syst, const GameSettings &game, Common::Language language)
	: ::Engine(syst), _game(game), _language(language), _rnd("rebel"),
	  _screenWidth(320), _screenHeight(200), _gdi(&_gdiStorage), _macScreen(0),
	  _macScreenDrawOffset(20), _macGui(0), _useGammaCorrection(false), _fullRedraw(false),
	  _useCJKMode(false), _2byteWidth(0), _2byteHeight(0), _newLineCharacter(0),
	  _sound(0), _imuseDigital(0), VAR_LEFTBTN_HOLD(0xFF), _saveLoadFlag(0) {
	memset(_actionMap, 0, sizeof(_actionMap));
	memset(_scummVars, 0, sizeof(_scummVars));
	_virtscr[kMainVirtScreen].number = kMainVirtScreen;

	DebugMan.addDebugChannel(DEBUG_GENERAL, "general", "General debug level");
	DebugMan.addDebugChannel(DEBUG_SMUSH, "smush", "SMUSH video playback");
	DebugMan.addDebugChannel(DEBUG_INSANE, "insane", "INSANE game logic");
}

ScummEngine::~ScummEngine() {
	for (int i = 0; i < ARRAYSIZE(_virtscr); i++)
		_virtscr[i].free();
	delete _sound;
	DebugMan.clearAllDebugChannels();
}

void ScummEngine::markRectAsDirty(VirtScreenNumber virt, int left, int right, int top, int bottom, int dirtybit) {
	// The SMUSH player pushes whole frames to the backend, so there is no
	// strip-based dirty tracking to maintain.
}

void ScummEngine::translateText(const byte *text, byte *trans_buff, int transBufferSize) {
	// Strings may carry a "/ID/" translation prefix (FT/DIG style). Rebel
	// Assault has no translation tables, so drop the prefix and copy.
	if (text[0] == '/') {
		const byte *p = text + 1;
		while (*p && *p != '/')
			p++;
		if (*p == '/')
			text = p + 1;
	}
	Common::strlcpy((char *)trans_buff, (const char *)text, transBufferSize);
}

/*
 * The upstream keymapper turns keys and gamepad input into custom engine
 * actions. ScummVM 1.7.0 has no keymapper, so translate the same default
 * bindings (see engines/scumm/metaengine.cpp upstream) here. On the PS2 the
 * D-pad moves the pointer and Cross/Circle are the mouse buttons, which is
 * what Rebel Assault's aiming and menus use.
 */
static ScummAction keyToAction(Common::KeyCode key) {
	switch (key) {
	case Common::KEYCODE_KP1: case Common::KEYCODE_END:      return kScummActionInsaneDownLeft;
	case Common::KEYCODE_KP2: case Common::KEYCODE_DOWN:     return kScummActionInsaneDown;
	case Common::KEYCODE_KP3: case Common::KEYCODE_PAGEDOWN: return kScummActionInsaneDownRight;
	case Common::KEYCODE_KP4: case Common::KEYCODE_LEFT:     return kScummActionInsaneLeft;
	case Common::KEYCODE_KP6: case Common::KEYCODE_RIGHT:    return kScummActionInsaneRight;
	case Common::KEYCODE_KP7: case Common::KEYCODE_INSERT:   return kScummActionInsaneUpLeft;
	case Common::KEYCODE_KP8: case Common::KEYCODE_UP:       return kScummActionInsaneUp;
	case Common::KEYCODE_KP9: case Common::KEYCODE_PAGEUP:   return kScummActionInsaneUpRight;
	case Common::KEYCODE_RETURN: case Common::KEYCODE_KP_ENTER: return kScummActionInsaneAttack;
	case Common::KEYCODE_TAB:       return kScummActionInsaneSwitch;
	case Common::KEYCODE_ESCAPE:    return kScummActionInsaneSkip;
	case Common::KEYCODE_BACKSPACE: return kScummActionInsaneBack;
	default:                        return kScummActionNone;
	}
}

void ScummEngine::parseEvents() {
	Common::Event event;
	Common::EventManager *eventMan = _system->getEventManager();

	while (eventMan->pollEvent(event)) {
		switch (event.type) {
		case Common::EVENT_KEYDOWN:
		case Common::EVENT_KEYUP: {
			const ScummAction action = keyToAction(event.kbd.keycode);
			if (action != kScummActionNone)
				_actionMap[action] = (event.type == Common::EVENT_KEYDOWN);
			break;
		}
		case Common::EVENT_MOUSEMOVE:
			_mouse = event.mouse;
			break;
		case Common::EVENT_LBUTTONDOWN:
			_mouse = event.mouse;
			VAR(VAR_LEFTBTN_HOLD) = 1;
			break;
		case Common::EVENT_LBUTTONUP:
			_mouse = event.mouse;
			VAR(VAR_LEFTBTN_HOLD) = 0;
			break;
		default:
			break;
		}
	}
}

void ScummEngine::processInput() {
	if (_mouse.x < 0)
		_mouse.x = 0;
	if (_mouse.x > _screenWidth - 1)
		_mouse.x = _screenWidth - 1;
	if (_mouse.y < 0)
		_mouse.y = 0;
	if (_mouse.y > _screenHeight - 1)
		_mouse.y = _screenHeight - 1;
}

bool ScummEngine::openFile(BaseScummFile &file, const Common::Path &filename, bool resourceFile) {
	if (file.isOpen())
		file.close();
	return file.open(filename);
}

ScummFile *ScummEngine::instantiateScummFile(bool indexPAKFiles) {
	return new ScummFile(this);
}

Common::String ScummEngine::makeSavegameName(const Common::String &target, int slot, bool temporary) {
	return target + Common::String::format(".%c%02d", temporary ? 'c' : 's', slot);
}

Common::SeekableReadStream *ScummEngine::openSaveFileForReading(int slot, bool compat, Common::String &fileName) {
	fileName = makeSavegameName(slot, compat);
	return _saveFileMan->openForLoading(fileName);
}

Common::WriteStream *ScummEngine::openSaveFileForWriting(int slot, bool compat, Common::String &fileName) {
	fileName = makeSavegameName(slot, compat);
	return _saveFileMan->openForSaving(fileName);
}

// ---------------------------------------------------------------------------
// ScummEngine_v7
// ---------------------------------------------------------------------------

ScummEngine_v7::ScummEngine_v7(OSystem *syst, const GameSettings &game, Common::Language language)
	: ScummEngine(syst, game, language), _smushVideoShouldFinish(false), _smushActive(false),
	  _insane(0), _splayer(0) {
	registerDefaults();
}

ScummEngine_v7::~ScummEngine_v7() {
	delete _splayer;
	delete _insane;
}

void ScummEngine_v7::translateText(const byte *text, byte *trans_buff, int transBufferSize) {
	ScummEngine::translateText(text, trans_buff, transBufferSize);
}

void ScummEngine_v7::registerDefaults() {
	// ScummVM 1.7.0's ConfMan.getBool() aborts on a missing key, so every
	// option the Rebel code reads needs a default.
	static const char *const kBoolKeys[] = {
		"subtitles", "speech_mute",
		"rebel1_unlock_all", "rebel1_no_damage", "rebel1_restored_content",
		"rebel1_y_flip", // ScummVM-PS2+: persisted Y-axis inversion
		"rebel2_unlock_all", "rebel2_no_damage", "rebel2_yoda_mode",
		"rebel2_y_flip", // ScummVM-PS2+
		"rebel2_restored_content", "rebel2_hires", 0
	};
	for (int i = 0; kBoolKeys[i]; i++)
		ConfMan.registerDefault(kBoolKeys[i], kBoolKeys[i][0] == 's' && kBoolKeys[i][1] == 'u');
	ConfMan.registerDefault("rebel1_rapid_fire", true);
	ConfMan.registerDefault("rebel2_rapid_fire", true);
}

void ScummEngine_v7::addDataSubdirectories() {
	const Common::FSNode gameDataDir(ConfMan.get("path"));

	// Mac Rebel Assault keeps its data below REBEL/ (as in upstream setup).
	if (_game.id == GID_REBEL1 && _game.platform == Common::kPlatformMacintosh) {
		SearchMan.addSubDirectoryMatching(gameDataDir, "REBEL", 0, 2);
		SearchMan.addSubDirectoryMatching(gameDataDir, "REBELMAC", 0, 2);
	}

}

Common::Error ScummEngine_v7::run() {
	addDataSubdirectories();

	// Both games render 8-bit palettized frames at 320x200.
	_screenWidth = 320;
	_screenHeight = 200;
	initGraphics(_screenWidth, _screenHeight, false);

	VirtScreen &vs = _virtscr[kMainVirtScreen];
	vs.create(_screenWidth, _screenHeight, Graphics::PixelFormat::createFormatCLUT8());
	vs.number = kMainVirtScreen;
	_gdi->_numStrips = _screenWidth / 8;

	_sound = new Sound();
	syncSoundSettings();

	// ScummVM-PS2+: RA2 never sets a pointer of its own and would keep the
	// launcher's; give both games the white arrow (RA1's menus use it too).
	CursorMan.setDefaultArrowCursor();

	if (_game.id == GID_REBEL1) {
		_insane = new InsaneRebel1(this);
		_splayer = new SmushPlayerRebel1(this, 0, _insane);
		((InsaneRebel1 *)_insane)->runGame();
	} else if (_game.id == GID_REBEL2) {
		_insane = new InsaneRebel2(this);
		_splayer = new SmushPlayerRebel2(this, 0, _insane);
		((InsaneRebel2 *)_insane)->runGame();
	} else {
		return Common::kUnsupportedGameidError;
	}

	return Common::kNoError;
}

bool ScummEngine_v7::hasFeature(EngineFeature f) const {
	return f == kSupportsRTL || f == kSupportsLoadingDuringRuntime ||
		(f == kSupportsSavingDuringRuntime && _game.id == GID_REBEL1);
}

void ScummEngine_v7::syncSoundSettings() {
	::Engine::syncSoundSettings();
}

Common::Error ScummEngine_v7::loadGameState(int slot) {
	if (_game.id == GID_REBEL1 && _insane)
		return ((InsaneRebel1 *)_insane)->loadGameState(slot);
	if (_game.id == GID_REBEL2 && _insane)
		return ((InsaneRebel2 *)_insane)->loadGameState(slot);
	return Common::kUnknownError;
}

bool ScummEngine_v7::canLoadGameStateCurrently() {
	if (_game.id == GID_REBEL1)
		return _insane && ((InsaneRebel1 *)_insane)->hasPlayableLevels();
	if (_game.id == GID_REBEL2)
		return _insane && !((InsaneRebel2 *)_insane)->_release.nonInteractiveVideos;
	return false;
}

Common::Error ScummEngine_v7::saveGameState(int slot, const Common::String &desc) {
	if (_game.id == GID_REBEL1 && _insane)
		return ((InsaneRebel1 *)_insane)->saveGameState(slot, desc);
	// RA2 writes pilot progress itself when a level is completed.
	return Common::kNoError;
}

bool ScummEngine_v7::canSaveGameStateCurrently() {
	// RA2 has no save interface: progress is saved when a level is completed.
	if (_game.id == GID_REBEL1)
		return _insane && ((InsaneRebel1 *)_insane)->hasPlayableLevels();
	return false;
}

} // End of namespace Rebel
