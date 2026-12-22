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

// ScummVMM: machine report for the profiler log (PROFILE=1 builds only).
// At start-up it writes, as EV lines in PROF-<DEVICE>.TXT, the build, the
// console (model, MechaCon, BIOS, DVD player, CPU and GS revisions), the
// memory cards and the storage device, so logs from different consoles and
// devices can be told apart. The IOP side (modules, block devices, volume
// labels, USB IDs) comes from ps2info.irx (iop/ps2info) in BDM builds, and
// from mmceman's devctl calls in MMCE builds. Unique IDs (console ID, i.LINK
// ID, GUID) are left out on purpose, so logs are safe to share.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "backends/platform/ps2/ps2sysinfo.h"

#ifdef PS2PLUS_PROFILE

#include <kernel.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <libcdvd.h>
#include <libmc.h>
#include <rom0_info.h>

#include "ps2plus_config.h"
#include "base/version.h"
#include "common/config-manager.h"
#include "common/system.h"
#include "backends/platform/ps2/asyncfio.h"
#include "backends/platform/ps2/ps2prof.h"

extern AsyncFio fio;

// mmceman devctl commands (ps2-mmce/mmceman, mmce_cmds.h)
enum {
	MMCE_CMD_PING = 1,
	MMCE_CMD_GET_CARD = 3,
	MMCE_CMD_GET_CHANNEL = 5
};

// bdmfs_fatfs ioctl2 (usbhdfsd-common.h): returns the file's fragment count
#define USBMASS_IOCTL_GET_FRAGLIST 0x0005

// Reads a small text file (rom0:ROMVER and the like). Returns its length.
static int readSmallFile(const char *path, char *buf, int size) {
	int fd = fio.open(path, O_RDONLY);
	if (fd < 0)
		return -1;
	fio.read(fd, buf, size - 1);
	int n = fio.sync(fd);
	fio.close(fd);
	if (n < 0)
		n = 0;
	buf[n] = '\0';
	// stop at the first line break; replace anything unprintable
	for (int i = 0; i < n; i++) {
		if (buf[i] == '\r' || buf[i] == '\n' || buf[i] == '\0') {
			n = i;
			break;
		}
		if (buf[i] < 0x20 || buf[i] > 0x7e)
			buf[i] = '?';
	}
	while (n > 0 && buf[n - 1] == ' ')
		n--;
	buf[n] = '\0';
	return n;
}

static const char *regionName(char c) {
	switch (c) {
	case 'J': return "Japan";
	case 'A': return "Americas";
	case 'E': return "Europe/PAL";
	case 'H': return "Asia";
	case 'C': return "China";
	default:  return "unknown region";
	}
}

static void logBuild(void) {
	PS2PROF_EVENT("build: %s, %s build, profiler, built %s", gScummVMFullVersion, PS2PLUS_STORAGE_NAME, __DATE__);
	// The console clock dates the run in the tester log.
	TimeDate t;
	g_system->getTimeAndDate(t);
	PS2PROF_EVENT("date: %04d-%02d-%02d %02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
	// tester=<name> under [scummvm] in ScummVM.ini names the tester
	// (a Discord name, or "anonymous"); see TESTING.md.
	const Common::String tester = ConfMan.get("tester", Common::ConfigManager::kApplicationDomain);
	PS2PROF_EVENT("tester: %s", tester.empty() ? "(not set)" : tester.c_str());
}

static void logConsole(void) {
	// Model name from the MechaCon, e.g. "SCPH-70012"
	char model[32];
	u32 stat = 0;
	memset(model, 0, sizeof(model));
	const char *modelStr = "unknown";
	if (sceCdRM(model, &stat) == 1 && !(stat & 0x80) && model[0]) {
		model[sizeof(model) - 1] = '\0';
		modelStr = model;
	}

	// MechaCon version: libcdvd returns the reply without its status byte,
	// so [0].[1] is the version (PCSX2 reports 6.02); [2] and [3] are kept raw.
	u8 mv[4] = { 0, 0, 0, 0 };
	char mvStr[48];
	stat = 0;
	if (sceCdMV(mv, &stat) == 1 && !(stat & 0x80))
		snprintf(mvStr, sizeof(mvStr), "%u.%02u (raw %02x %02x %02x %02x)", mv[0], mv[1], mv[0], mv[1], mv[2], mv[3]);
	else
		strcpy(mvStr, "unknown");

	// rom0:ROMVER, e.g. "0220EC20060210": version 2.20, region E, C(onsumer), date
	char romver[20];
	memset(romver, 0, sizeof(romver));
	GetRomName(romver);
	char biosStr[64];
	if (strlen(romver) >= 14)
		snprintf(biosStr, sizeof(biosStr), "%c.%c%c, %s (%c), type %c, %.4s-%.2s-%.2s", romver[1], romver[2], romver[3],
		         regionName(romver[4]), romver[4], romver[5], romver + 6, romver + 10, romver + 12);
	else
		snprintf(biosStr, sizeof(biosStr), "\"%s\"", romver);

	PS2PROF_EVENT("console: model %s, MechaCon %s, BIOS %s (ROMVER %s)", modelStr, mvStr, biosStr, romver);

	char dvd[32], osd[32];
	if (readSmallFile("rom1:DVDVER", dvd, sizeof(dvd)) <= 0)
		strcpy(dvd, "none");
	if (readSmallFile("rom0:OSDVER", osd, sizeof(osd)) <= 0)
		strcpy(osd, "none");

	unsigned int prid, fcr0;
	__asm__ __volatile__("mfc0 %0, $15" : "=r"(prid));
	__asm__ __volatile__("cfc1 %0, $0" : "=r"(fcr0));
	unsigned int gsCsr = (unsigned int)(*(volatile u64 *)0x12001000 >> 16);

	PS2PROF_EVENT("console: DVD player %s, OSD %s, EE PRId 0x%04x, FPU 0x%04x, GS id 0x%02x rev 0x%02x",
	              dvd, osd, prid & 0xffff, fcr0 & 0xffff, (gsCsr >> 8) & 0xff, gsCsr & 0xff);
}

static void logMemoryCards(void) {
	static bool mcReady = false;
	if (!mcReady) {
		if (mcInit(MC_TYPE_MC) < 0) {
			PS2PROF_EVENT("memory cards: libmc init failed");
			return;
		}
		mcReady = true;
	}
	for (int port = 0; port < 2; port++) {
		int type = 0, freeKb = 0, format = 0, res = 0;
		// The first call after start-up reports a newly inserted card (-1)
		// without its details, so ask twice.
		for (int tries = 0; tries < 2; tries++) {
			mcGetInfo(port, 0, &type, &freeKb, &format);
			mcSync(0, NULL, &res);
			if (res == 0)
				break;
		}
		if (res < -2 || type == 0) {
			PS2PROF_EVENT("memory card slot %d: none", port + 1);
			continue;
		}
		const char *typeStr = type == 2 ? "PS2" : type == 1 ? "PS1" : type == 3 ? "PDA" : "unknown";
		PS2PROF_EVENT("memory card slot %d: %s card, %s, %d KB free (result %d)", port + 1, typeStr,
		              format ? "formatted" : "not formatted", freeKb, res);
	}
}

#ifdef PS2PLUS_PS2INFO
// The IOP-side report from ps2info.irx: one EV line per line of text.
static void logIopReport(void) {
	// 64-byte aligned like Ps2File's buffers: fileXio reads land by DMA
	static char buf[3072] __attribute__((aligned(64)));
	int fd = fio.open("ps2info:", O_RDONLY);
	if (fd < 0) {
		PS2PROF_EVENT("iop report: ps2info not loaded (%d)", fd);
		return;
	}
	SyncDCache(buf, buf + sizeof(buf));
	fio.read(fd, buf, sizeof(buf) - 1);
	int n = fio.sync(fd);
	fio.close(fd);
	InvalidDCache(buf, buf + sizeof(buf));
	if (n <= 0) {
		PS2PROF_EVENT("iop report: empty (%d, fd %d)", n, fd);
		return;
	}
	buf[n] = '\0';
	if (!buf[0]) {
		const unsigned char *u = (const unsigned char *)buf;
		PS2PROF_EVENT("iop report: %d bytes, but blank: %02x %02x %02x %02x ... [100] %02x %02x %02x %02x", n,
		              u[0], u[1], u[2], u[3], u[100], u[101], u[102], u[103]);
	}
	char *line = buf;
	while (*line) {
		char *end = strchr(line, '\n');
		if (end)
			*end = '\0';
		if (*line)
			PS2PROF_EVENT("%s", line);
		if (!end)
			break;
		line = end + 1;
	}
}
#endif

#ifdef PS2PLUS_STORAGE_MMCE
static void logMmce(void) {
	static const char *const products[] = { "unknown", "SD2PSX", "MemCard PRO2", "PicoMemcard+", "PicoMemcardZero" };
	for (int unit = 0; unit < 2; unit++) {
		char dev[8];
		snprintf(dev, sizeof(dev), "mmce%d:", unit);
		int ping = fio.devctl(dev, MMCE_CMD_PING, NULL, 0, NULL, 0);
		if (ping < 0) {
			PS2PROF_EVENT("mmce slot %d: none", unit + 1);
			continue;
		}
		int id = (ping >> 8) & 0xff;
		int card = fio.devctl(dev, MMCE_CMD_GET_CARD, NULL, 0, NULL, 0);
		int channel = fio.devctl(dev, MMCE_CMD_GET_CHANNEL, NULL, 0, NULL, 0);
		PS2PROF_EVENT("mmce slot %d: %s (product %d), revision %d, protocol %d, card %d, channel %d", unit + 1,
		              id < 5 ? products[id] : "unknown", id, ping & 0xff, (ping >> 16) & 0xff, card, channel);
	}
}
#endif

void ps2sysinfoLogMachine(void) {
	logBuild();
	logConsole();
	logMemoryCards();
#ifdef PS2PLUS_PS2INFO
	logIopReport();
#endif
#ifdef PS2PLUS_STORAGE_MMCE
	logMmce();
#endif
}

void ps2sysinfoLogGame(void) {
	const Common::String &target = ConfMan.getActiveDomainName();
	PS2PROF_EVENT("game: target %s, gameid %s, \"%s\", platform %s, language %s, extra \"%s\", path %s",
	              target.c_str(), ConfMan.get("gameid").c_str(), ConfMan.get("description").c_str(),
	              ConfMan.get("platform").c_str(), ConfMan.get("language").c_str(),
	              ConfMan.get("extra").c_str(), ConfMan.get("path").c_str());
}

int ps2sysinfoFragments(const char *name, int fd) {
	if (strncmp(name, "mass", 4) != 0)
		return -1;
	// Once per file: games reopen the same file many times.
	static unsigned int seen[128];
	static int seenCount = 0;
	unsigned int h = 5381;
	for (const char *c = name; *c; c++)
		h = h * 33 + (unsigned char)*c;
	for (int i = 0; i < seenCount; i++)
		if (seen[i] == h)
			return -1;
	if (seenCount < (int)(sizeof(seen) / sizeof(seen[0])))
		seen[seenCount++] = h;
	return fio.ioctl2(fd, USBMASS_IOCTL_GET_FRAGLIST, NULL, 0, NULL, 0);
}

#endif // PS2PLUS_PROFILE
