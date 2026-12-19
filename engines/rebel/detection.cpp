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
 * ScummVM-PS2+: detection and MetaEngine for the standalone Rebel Assault
 * engine (game ids "rebel1" and "rebel2", as in current ScummVM).
 *
 * Upstream identifies these games through the SCUMM MD5 tables (Mac Rebel
 * Assault by its resource fork). Data copied to a FAT/exFAT stick loses its
 * resource forks and the ScummVM 1.7.0 detector hashes only 5000 bytes, so
 * releases are recognised here by their file layout, the same files that
 * upstream's gameFilenamesTable and directoryGlobs list.
 */

#include "base/plugins.h"
#include "common/config-manager.h"
#include "common/fs.h"
#include "common/gui_options.h"
#include "common/savefile.h"
#include "common/system.h"
#include "engines/metaengine.h"
#include "graphics/thumbnail.h"

#include "rebel/scumm_v7.h"
#include "rebel/insane/saveload.h"

namespace Rebel {

struct SaveSlotLess {
	bool operator()(const SaveStateDescriptor &a, const SaveStateDescriptor &b) const {
		return a.getSaveSlot() < b.getSaveSlot();
	}
};

static const PlainGameDescriptor kRebelGames[] = {
	{ "rebel1", "Star Wars: Rebel Assault" },
	{ "rebel2", "Star Wars: Rebel Assault II: The Hidden Empire" },
	{ 0, 0 }
};

struct RebelRelease {
	const char *gameid;
	const char *variant;          // key into the upstream release tables
	const char *extra;            // shown in the launcher
	byte id;
	uint32 features;
	Common::Platform platform;
	const char *detectFile;       // file or directory in the game folder
	const char *dataDir;          // directory that must also exist (or null)
};

/*
 * Variant strings are the keys of insane/rebel1/releases.cpp and
 * insane/rebel2/releases.cpp. Other upstream demos can be added the same way.
 */
static const RebelRelease kReleases[] = {
	{ "rebel1", "", "",    GID_REBEL1, GF_TESTING, Common::kPlatformDOS,       "ASSAULT.EXE",           "OPEN" },
	{ "rebel1", "", "Mac", GID_REBEL1, GF_TESTING, Common::kPlatformMacintosh, "Rebel Assault PowerPC", "REBEL" },
	{ "rebel1", "", "Mac", GID_REBEL1, GF_TESTING, Common::kPlatformMacintosh, "Rebel Assault",         "REBEL" },
	{ "rebel2", "", "",    GID_REBEL2, GF_TESTING, Common::kPlatformDOS,       "REBEL2.EXE",            "SYSTM" },
	{ "rebel2", "Mac", "Mac", GID_REBEL2, GF_TESTING, Common::kPlatformMacintosh, "Rebel Assault II Data 1", 0 },
	{ "rebel2", "Demo v1.0", "Mac Demo", GID_REBEL2, GF_DEMO | GF_TESTING, Common::kPlatformMacintosh, "Rebel Assault II Demo Data", 0 },
	{ 0, 0, 0, 0, 0, Common::kPlatformUnknown, 0, 0 }
};

static bool hasEntry(const Common::FSList &fslist, const char *name) {
	for (Common::FSList::const_iterator f = fslist.begin(); f != fslist.end(); ++f)
		if (f->getName().equalsIgnoreCase(name) ||
				f->getName().equalsIgnoreCase(Common::String(name) + ";1"))
			return true;
	return false;
}

static const RebelRelease *detectRelease(const Common::FSList &fslist, const char *gameid) {
	for (const RebelRelease *r = kReleases; r->gameid; ++r) {
		if (gameid && strcmp(gameid, r->gameid))
			continue;
		if (hasEntry(fslist, r->detectFile) && (!r->dataDir || hasEntry(fslist, r->dataDir)))
			return r;
	}
	return 0;
}

} // End of namespace Rebel

using namespace Rebel;

class RebelMetaEngine : public MetaEngine {
public:
	virtual const char *getName() const {
		return "Rebel Assault";
	}

	virtual const char *getOriginalCopyright() const {
		return "Star Wars: Rebel Assault (C) LucasArts";
	}

	virtual GameList getSupportedGames() const {
		GameList games;
		for (const PlainGameDescriptor *g = kRebelGames; g->gameid; ++g)
			games.push_back(GameDescriptor(*g));
		return games;
	}

	virtual GameDescriptor findGame(const char *gameid) const {
		for (const PlainGameDescriptor *g = kRebelGames; g->gameid; ++g)
			if (!scumm_stricmp(gameid, g->gameid))
				return GameDescriptor(*g);
		return GameDescriptor();
	}

	virtual GameList detectGames(const Common::FSList &fslist) const {
		GameList detected;
		for (const PlainGameDescriptor *g = kRebelGames; g->gameid; ++g) {
			const RebelRelease *r = detectRelease(fslist, g->gameid);
			if (!r)
				continue;
			GameDescriptor dg(r->gameid, g->description, Common::EN_ANY, r->platform,
				GUIO1(GUIO_NOMIDI), kTestingGame);
			dg.updateDesc(*r->extra ? r->extra : 0);
			detected.push_back(dg);
		}
		return detected;
	}

	virtual Common::Error createInstance(OSystem *syst, Engine **engine) const {
		const Common::String gameid = ConfMan.get("gameid");

		Common::FSList fslist;
		Common::FSNode dir(ConfMan.get("path"));
		if (!dir.isDirectory())
			return Common::kPathNotDirectory;
		if (!dir.getChildren(fslist, Common::FSNode::kListAll))
			return Common::kNoGameDataFoundError;

		const RebelRelease *r = detectRelease(fslist, gameid.c_str());
		if (!r)
			return Common::kNoGameDataFoundError;

		GameSettings game;
		memset(&game, 0, sizeof(game));
		game.gameid = r->gameid;
		game.variant = r->variant;
		game.id = r->id;
		game.version = 7;
		game.features = r->features;
		game.platform = r->platform;
		game.guioptions = "";

		Common::Language lang = Common::EN_ANY;
		if (ConfMan.hasKey("language"))
			lang = Common::parseLanguage(ConfMan.get("language"));

		*engine = new ScummEngine_v7(syst, game, lang);
		return Common::kNoError;
	}

	virtual bool hasFeature(MetaEngineFeature f) const {
		return f == kSupportsListSaves || f == kSupportsLoadingDuringStartup ||
			f == kSupportsDeleteSave || f == kSavesSupportMetaInfo ||
			f == kSavesSupportPlayTime || f == kSavesSupportCreationDate;
	}

	// Upstream's game options (engines/scumm/metaengine.cpp), shown as
	// checkboxes in the launcher's Edit Game > Engine tab.
	virtual const ExtraGuiOptions getExtraGuiOptions(const Common::String &target) const {
		static const ExtraGuiOption kRebel1Options[] = {
			{ "Unlock all levels", "All levels will be available without requiring passwords", "rebel1_unlock_all", false },
			// ScummVM-PS2+: these two are also toggled in game (L2 / Select).
			{ "No damage", "Disable player damage (L2 toggles this in game)", "rebel1_no_damage", false },
			{ "Invert Y axis", "Flip vertical controls (Select toggles this in game)", "rebel1_y_flip", false }
		};
		static const ExtraGuiOption kRebel2Options[] = {
			{ "Unlock all levels", "All levels will be available without requiring passwords", "rebel2_unlock_all", false },
			{ "No damage", "Disable player damage (L2 toggles this in game)", "rebel2_no_damage", false },
			{ "Yoda mode", "Enable original Yoda mode shortcuts, including movie mode and auto play", "rebel2_yoda_mode", false },
			{ "Invert Y axis", "Flip vertical controls (Select toggles this in game)", "rebel2_y_flip", false }
		};

		ExtraGuiOptions options;

		// base/main.cpp asks with an empty target to register defaults for
		// every option; ConfMan.getDomain() asserts on an empty name.
		if (target.empty()) {
			for (uint i = 0; i < ARRAYSIZE(kRebel1Options); i++)
				options.push_back(kRebel1Options[i]);
			for (uint i = 0; i < ARRAYSIZE(kRebel2Options); i++)
				options.push_back(kRebel2Options[i]);
			return options;
		}

		Common::String gameid = target;
		const Common::ConfigManager::Domain *domain = ConfMan.getDomain(target);
		if (domain && domain->contains("gameid"))
			gameid = domain->getVal("gameid");

		if (gameid == "rebel1") {
			for (uint i = 0; i < ARRAYSIZE(kRebel1Options); i++)
				options.push_back(kRebel1Options[i]);
		} else if (gameid == "rebel2") {
			for (uint i = 0; i < ARRAYSIZE(kRebel2Options); i++)
				options.push_back(kRebel2Options[i]);
		}
		return options;
	}

	virtual int getMaximumSaveSlot() const { return 99; }

	virtual SaveStateList listSaves(const char *target) const {
		Common::SaveFileManager *saveFileMan = g_system->getSavefileManager();
		Common::StringArray files = saveFileMan->listSavefiles(Common::String(target) + ".s??");
		SaveStateList saves;
		for (Common::StringArray::const_iterator f = files.begin(); f != files.end(); ++f) {
			const int slot = atoi(f->c_str() + f->size() - 2);
			Common::InSaveFile *in = saveFileMan->openForLoading(*f);
			if (!in)
				continue;
			Common::String desc;
			SaveStateMetaInfos infos;
			if (readInsaneSavegameHeader(in, &desc, infos))
				saves.push_back(SaveStateDescriptor(slot, desc));
			delete in;
		}
		Common::sort(saves.begin(), saves.end(), SaveSlotLess());
		return saves;
	}

	virtual void removeSaveState(const char *target, int slot) const {
		g_system->getSavefileManager()->removeSavefile(ScummEngine::makeSavegameName(target, slot, false));
	}

	virtual SaveStateDescriptor querySaveMetaInfos(const char *target, int slot) const {
		const Common::String name = ScummEngine::makeSavegameName(target, slot, false);
		Common::InSaveFile *in = g_system->getSavefileManager()->openForLoading(name);
		if (!in)
			return SaveStateDescriptor();
		Common::String desc;
		SaveStateMetaInfos infos;
		const bool ok = readInsaneSavegameHeader(in, &desc, infos);
		delete in;
		if (!ok)
			return SaveStateDescriptor();

		SaveStateDescriptor d(slot, desc);
		d.setSaveDate(infos.date & 0xFFFF, (infos.date >> 16) & 0xFF, (infos.date >> 24) & 0xFF);
		d.setSaveTime((infos.time >> 8) & 0xFF, infos.time & 0xFF);
		d.setPlayTime(infos.playtime * 1000);
		return d;
	}
};

#if PLUGIN_ENABLED_DYNAMIC(REBEL)
	REGISTER_PLUGIN_DYNAMIC(REBEL, PLUGIN_TYPE_ENGINE, RebelMetaEngine);
#else
	REGISTER_PLUGIN_STATIC(REBEL, PLUGIN_TYPE_ENGINE, RebelMetaEngine);
#endif
