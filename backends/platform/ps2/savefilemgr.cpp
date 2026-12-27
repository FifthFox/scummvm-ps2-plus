/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */

// ScummVM-PS2+: platform glue mixes PS2SDK/newlib headers with ScummVM headers
#define FORBIDDEN_SYMBOL_ALLOW_ALL


#define FORBIDDEN_SYMBOL_EXCEPTION_printf

#include "common/config-manager.h"
#include "common/zlib.h"

// #include "backends/saves/compressed/compressed-saves.h"

#ifdef __USE_LIBMC__
	#include <libmc.h>
#endif

#include "asyncfio.h"
#include "savefilemgr.h"
#include "systemps2.h"
#include "Gs2dScreen.h"
#include "ps2temp.h"
#include "ps2debug.h"

extern AsyncFio fio;

Ps2SaveFileManager::Ps2SaveFileManager(OSystem_PS2 *system, Gs2dScreen *screen) {
	// _system = system;
	_screen = screen;
}

Ps2SaveFileManager::~Ps2SaveFileManager() {

}

// ScummVM-PS2+: 1.7.0 had no default save path. With "savepath" unset the
// root node was used, getChild() failed, and every save (including
// autosaves) ended in "Failed to save game state". Default to the memory
// card (mapped below to mc0:ScummVM/<game>/<slot>.sav). Without a usable
// (present and formatted) card, use SAVES/ next to the ELF on writable media.
Common::String Ps2SaveFileManager::getSavePath() {
	Common::String path = ConfMan.get("savepath");
	if (!path.empty())
		return path;

	// ScummVMM: a folder "Saves" in the game's own folder is used without
	// setting a save path, so a set of saves can travel with the game.
	if (ConfMan.getActiveDomain() && ConfMan.hasKey("path", ConfMan.getActiveDomainName())) {
		Common::String dir = ConfMan.get("path", ConfMan.getActiveDomainName());
		const PS2Device gameDev = _getDev(dir);
		if (gameDev == USB_DEV || gameDev == HD_DEV || gameDev == MMCE_DEV || gameDev == HOST_DEV) {
			if (dir.lastChar() != '/' && dir.lastChar() != ':')
				dir += '/';
			dir += "Saves/";
			Common::FSNode saves(dir);
			if (saves.exists() && saves.isDirectory())
				return dir;
		}
	}

	if (_defaultSavePath.empty()) {
		OSystem_PS2 *sys = (OSystem_PS2 *)g_system;
		const char *boot = sys->getBootPath();
		PS2Device dev = _getDev(boot);
		if (sys->mcPresent() || !(dev == USB_DEV || dev == HD_DEV || dev == MMCE_DEV || dev == HOST_DEV)) {
			_defaultSavePath = "mc0:ScummVM/";
		} else {
			Common::String dir = Common::String(boot) + "SAVES";
			fio.mkdir(dir.c_str()); // fails harmlessly if it exists
			_defaultSavePath = dir + "/";
		}
		sioprintf("Default save path: %s\n", _defaultSavePath.c_str());
	}
	return _defaultSavePath;
}


bool Ps2SaveFileManager::mcCheck(const char *path) {
	// Common::FSNode dir(Common::String(path), 1); // FIXED in gcc 3.4.x
	const Common::String str(path);
	Common::FSNode dir(str);

	// int res;

	dbg_printf("mcCheck\n");

	if (!dir.exists()) {
		dbg_printf("! exist -> create : ");
#ifdef __USE_LIBMC__
		dbg_printf("%s\n", path+4);
		// WaitSema(_sema);
		mcSync(0, NULL, NULL);
		mcMkDir(0 /*port*/, 0 /*slot*/,	path+4);
		mcSync(0, NULL, &res);
		dbg_printf("sync : %d\n", res);
		// SignalSema(_sema);
#else
		dbg_printf("%s\n", path);
		fio.mkdir(path);
#endif
	}

	// TODO: res;
	return true;
}

void Ps2SaveFileManager::mcSplit(char *full, char *game, char *ext) {
	// TODO
}

Common::InSaveFile *Ps2SaveFileManager::openForLoading(const Common::String &filename) {
	Common::FSNode savePath(getSavePath());
	Common::SeekableReadStream *sf;

	if (!savePath.exists() || !savePath.isDirectory())
		return NULL;

	// _screen->wantAnim(true);

	if (_getDev(savePath) == MC_DEV) {
	// if (strncmp(savePath.getPath().c_str(), "mc0:", 4) == 0) {
		char path[32];

		// FIXME : hack for indy4 iq-points
		if (filename == "iq-points") {
			mcCheck("mc0:ScummVM/indy4");
			sprintf(path, "mc0:ScummVM/indy4/iq-points");
		}
		// FIXME : hack for bs1 saved games
		else if (filename == "SAVEGAME.INF") {
			mcCheck("mc0:ScummVM/sword1");
			sprintf(path, "mc0:ScummVM/sword1/SAVEGAME.INF");
		}
		else {
			char temp[32];
			dbg_printf("MC : filename = %s\n", filename.c_str());
			strcpy(temp, filename.c_str());

			// mcSplit(temp, game, ext);
			char *game = strdup(strtok(temp, "."));
			char *ext = strdup(strtok(NULL, "*"));
			sprintf(path, "mc0:ScummVM/%s", game); // per game path

			// mcCheck(path); // needed on load ?
			sprintf(path, "mc0:ScummVM/%s/%s.sav", game, ext);

			free(game);
			free(ext);
		}


		Common::FSNode file(path);

		if (!file.exists())
			return NULL;

		sf = file.createReadStream();

	} else {
		Common::FSNode file = savePath.getChild(filename);

		if (!file.exists())
			return NULL;

		sf = file.createReadStream();
	}

	// _screen->wantAnim(false);

	return Common::wrapCompressedReadStream(sf);
}

Common::OutSaveFile *Ps2SaveFileManager::openForSaving(const Common::String &filename, bool compress) {
	Common::FSNode savePath(getSavePath());
	Common::WriteStream *sf;

	dbg_printf("openForSaving : %s\n", filename.c_str());

	if (!savePath.exists() || !savePath.isDirectory())
		return NULL;

	_screen->wantAnim(true);

	if (_getDev(savePath) == MC_DEV) {
	// if (strncmp(savePath.getPath().c_str(), "mc0:", 4) == 0) {
		char path[32];

		// FIXME : hack for indy4 iq-points
		if (filename == "iq-points") {
			mcCheck("mc0:ScummVM/indy4");
			sprintf(path, "mc0:ScummVM/indy4/iq-points");
		}
		// FIXME : hack for bs1 saved games
		else if (filename == "SAVEGAME.INF") {
			mcCheck("mc0:ScummVM/sword1");
			sprintf(path, "mc0:ScummVM/sword1/SAVEGAME.INF");
		}
		else {
			char temp[32];
			strcpy(temp, filename.c_str());

			// mcSplit(temp, game, ext);
			char *game = strdup(strtok(temp, "."));
			char *ext = strdup(strtok(NULL, "*"));
			sprintf(path, "mc0:ScummVM/%s", game); // per game path
			mcCheck(path);
			sprintf(path, "mc0:ScummVM/%s/%s.sav", game, ext);

			free(game);
			free(ext);
		}

		Common::FSNode file(path);
		sf = file.createWriteStream();
	} else {
		Common::FSNode file = savePath.getChild(filename);
		sf = file.createWriteStream();
	}

	_screen->wantAnim(false);
	return compress ? Common::wrapCompressedWriteStream(sf) : sf;
}

bool Ps2SaveFileManager::removeSavefile(const Common::String &filename) {
	Common::FSNode savePath(getSavePath());
	Common::FSNode file;

	if (!savePath.exists() || !savePath.isDirectory())
		return false;

	if (_getDev(savePath) == MC_DEV) {
	// if (strncmp(savePath.getPath().c_str(), "mc0:", 4) == 0) {
		char path[32], temp[32];
		strcpy(temp, filename.c_str());

		// mcSplit(temp, game, ext);
		char *game = strdup(strtok(temp, "."));
		char *ext = strdup(strtok(NULL, "*"));
		sprintf(path, "mc0:ScummVM/%s", game); // per game path
		mcCheck(path);
		sprintf(path, "mc0:ScummVM/%s/%s.sav", game, ext);
		file = Common::FSNode(path);
		free(game);
		free(ext);
	} else {
		file = savePath.getChild(filename);
	}

	if (!file.exists() || file.isDirectory())
		return false;

	fio.remove(file.getPath().c_str());

	return true;
}

// ScummVMM: most games save as <game>.s00, all in one folder. Some have the
// number before the dot (Myst: myst-000.mys), so on the memory card every slot
// gets a folder of its own, and a pattern like myst-???.mys has to be looked up
// in all of them. Without this no save was listed, and each new one went into
// the "free" first slot, over the previous one.
static void mcListNumberedSaves(const Common::String &pattern, Common::StringArray &results) {
	const char *dot = strchr(pattern.c_str(), '.');
	const Common::String folders(pattern.c_str(), dot);

	Common::FSNode root("mc0:ScummVM/");
	Common::FSList games;
	if (!root.getChildren(games, Common::FSNode::kListDirectoriesOnly))
		return;

	for (Common::FSList::const_iterator game = games.begin(); game != games.end(); ++game) {
		if (!game->getName().matchString(folders, true))
			continue;

		Common::FSList files;
		if (!game->getChildren(files, Common::FSNode::kListFilesOnly))
			continue;

		for (Common::FSList::const_iterator file = files.begin(); file != files.end(); ++file) {
			Common::String name = file->getName();
			if (!name.matchString("*.sav", true))
				continue;

			// back to the name the game used
			name = game->getName() + "." + Common::String(name.c_str(), name.size() - 4);
			if (name.matchString(pattern, true))
				results.push_back(name);
		}
	}
}

Common::StringArray Ps2SaveFileManager::listSavefiles(const Common::String &gamePattern) {
	// ScummVMM: Myst's pattern has # for a digit, which matchString() in 1.7.0
	// does not know, so its saves were not found on any device
	Common::String pattern(gamePattern);
	for (uint i = 0; i < pattern.size(); i++)
		if (pattern[i] == '#')
			pattern.setChar('?', i);

	Common::FSNode savePath(getSavePath());
	Common::String _dir;
	Common::String search;
	bool _mc = (_getDev(savePath) == MC_DEV);
 		// (strncmp(savePath.getPath().c_str(), "mc0:", 4) == 0);
	char *game=0, path[32], temp[32];

	if (!savePath.exists() || !savePath.isDirectory())
		return Common::StringArray();

	dbg_printf("listSavefiles = %s\n", pattern.c_str());

	if (_mc) {
		const char *dot = strchr(pattern.c_str(), '.');
		if (dot && strcspn(pattern.c_str(), "?*") < (size_t)(dot - pattern.c_str())) {
			Common::StringArray numbered;
			mcListNumberedSaves(pattern, numbered);
			return numbered;
		}

		strcpy(temp, pattern.c_str());

		// mcSplit(temp, game, ext);
		game = strdup(strtok(temp, "."));
		sprintf(path, "mc0:ScummVM/%s", game); // per game path
		mcCheck(path);

		sprintf(path, "mc0:ScummVM/%s/", game);
		_dir = Common::String(path);
		search = Common::String("*.sav");
	}
	else {
		_dir = Common::String(savePath.getPath());
		search = pattern;
	}

	Common::FSDirectory dir(_dir);
	Common::ArchiveMemberList savefiles;
	Common::StringArray results;

	dbg_printf("dir = %s --- reg = %s\n", _dir.c_str(), search.c_str());

	if (dir.listMatchingMembers(savefiles, search) > 0) {
		for (Common::ArchiveMemberList::const_iterator file = savefiles.begin(); file != savefiles.end(); ++file) {
			if (_mc) { // convert them back in ScummVM names
				// ScummVMM: leave out the game's other files. Atlantis keeps a
				// temporary atlantis.c99, which was listed as slot 99 and
				// pushed the real saves below 99 empty lines.
				const Common::String member = (*file)->getName();
				const Common::String name = Common::String(game) + "." + Common::String(member.c_str(), member.size() - 4);
				if (name.matchString(pattern, true))
					results.push_back(name);
				dbg_printf(" --> found = %s -> %s\n", member.c_str(), name.c_str());
			}
			else {
				results.push_back((*file)->getName());
				dbg_printf(" --> found = %s\n", (*file)->getName().c_str());
			}
		}
	}

	free(game);

	return results;
}
