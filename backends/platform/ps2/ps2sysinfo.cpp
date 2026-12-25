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
// Once the tester has agreed to the start-up notice, it writes, as EV lines in PROF-<DEVICE>.TXT, the build, the
// console (model, MechaCon, BIOS, DVD player, CPU and GS revisions), the
// memory cards and the storage device, so logs from different consoles and
// devices can be told apart. The IOP side (modules, block devices,
// USB IDs) comes from ps2info.irx (iop/ps2info) in BDM builds, and
// from mmceman's devctl calls in MMCE builds. Unique IDs (console ID, i.LINK
// ID, GUID, volume serial), volume labels and the time of day are left out on purpose, so logs are safe to share.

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
#include "gui/dialog.h"
#include "gui/gui-manager.h"
#include "gui/message.h"
#include "gui/widget.h"
#include "gui/widgets/edittext.h"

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
	// The date only: the time of day is nobody's business but the tester's.
	TimeDate t;
	g_system->getTimeAndDate(t);
	PS2PROF_EVENT("date: %04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
	// tester=<name> under [scummvm] in ScummVM.ini names the tester
	// (a Discord name, or "anonymous"); see TESTING.md.
	const Common::String tester = ConfMan.get("tester", Common::ConfigManager::kApplicationDomain);
	PS2PROF_EVENT("tester: %s", tester.empty() ? "(not set)" : tester.c_str());
}

// Model name from the MechaCon, e.g. "SCPH-70012": S-command 0x17, 8 bytes
// at a time from offsets 0 and 8, each reply led by a status byte. Sent
// directly because sceCdRM reported success here without filling its buffer:
// on an SCPH-39001 and an SCPH-70012 it "returned" the last clock reading.
static bool readModel(char model[17], u8 status[2]) {
	static u8 out[16] __attribute__((aligned(64)));
	memset(model, 0, 17);
	for (int i = 0; i < 2; i++) {
		const u8 in[1] = { (u8)(i * 8) };
		memset(out, 0, sizeof(out));
		status[i] = 0xff;
		if (sceCdApplySCmd(0x17, in, sizeof(in), out) != 1)
			return false;
		status[i] = out[0];
		if (out[0] & 0x80)
			return false;
		memcpy(model + i * 8, out + 1, 8);
	}
	return true;
}

static void logConsole(void) {
	char model[17];
	u8 mstat[2] = { 0xff, 0xff };
	u32 stat = 0;
	const char *modelStr = model;
	char modelBuf[80];
	bool ok = readModel(model, mstat) && strlen(model) >= 4;
	for (const char *c = model; *c && ok; c++)
		ok = (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == ' ';
	if (!ok) {
		// Not a plausible name: log the raw bytes instead.
		const u8 *m = (const u8 *)model;
		snprintf(modelBuf, sizeof(modelBuf), "unreadable (raw %02x %02x %02x %02x %02x %02x %02x %02x, status %02x %02x)",
		         m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], mstat[0], mstat[1]);
		modelStr = modelBuf;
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

// The MechaCon's temperature sensor: S-command 0x03, sub-command 0xEF, as
// ps2sdk's cdvdman_152_get_temperature sends it. The reply is a status
// byte, then a 16-bit reading whose top 14 bits count 1/32 degree C.
// MechaCons without the sensor refuse the command or give 0 or 0xffff.
// libcdvd serializes S-commands, so the profiler thread may call this.
static bool s_tempChecked = false, s_tempAvailable = false;

static bool readTemperature(int *tenths, u8 reply[3]) {
	static u8 out[16] __attribute__((aligned(64)));
	const u8 in[1] = { 0xEF };
	memset(out, 0, sizeof(out));
	if (sceCdApplySCmd(0x03, in, sizeof(in), out) != 1)
		return false;
	if (reply)
		memcpy(reply, out, 3);
	unsigned int raw = ((unsigned int)out[1] << 8) | out[2];
	if (out[0] != 0 || raw == 0 || raw == 0xffff)
		return false;
	int steps = (short)raw >> 2; // 1/32 degree C
	int t = (steps * 10 + (steps >= 0 ? 16 : -16)) / 32;
	if (t < -200 || t > 1500) // not a plausible reading
		return false;
	*tenths = t;
	return true;
}

static void fmtTenths(char *buf, int size, int t) {
	snprintf(buf, size, "%s%d.%d", t < 0 ? "-" : "", (t < 0 ? -t : t) / 10, (t < 0 ? -t : t) % 10);
}

static void logTemperature(void) {
	u8 reply[3] = { 0, 0, 0 };
	int t;
	s_tempChecked = true;
	s_tempAvailable = readTemperature(&t, reply);
	if (s_tempAvailable) {
		char buf[16];
		fmtTenths(buf, sizeof(buf), t);
		PS2PROF_EVENT("temperature: %s C at start-up (MechaCon sensor, reply %02x %02x %02x)",
		              buf, reply[0], reply[1], reply[2]);
	} else {
		PS2PROF_EVENT("temperature: not available on this console (reply %02x %02x %02x)",
		              reply[0], reply[1], reply[2]);
	}
}

int ps2sysinfoTemperature(void) {
	int t;
	if (!s_tempChecked || !s_tempAvailable || !readTemperature(&t, NULL))
		return PS2SYSINFO_NO_TEMP;
	return t;
}

static void logMachine(void) {
	logBuild();
	logConsole();
	logTemperature();
	logMemoryCards();
#ifdef PS2PLUS_PS2INFO
	logIopReport();
#endif
#ifdef PS2PLUS_STORAGE_MMCE
	logMmce();
#endif
}

// Asks for the name shown in the tester list. It sits at the top of the
// screen, above the on-screen keyboard, which it opens.
class TesterNameDialog : public GUI::Dialog {
public:
	TesterNameDialog() : GUI::Dialog(30, 6, 260, 82) {
		_x = (g_system->getOverlayWidth() - _w) / 2;
		new GUI::StaticTextWidget(this, 8, 8, _w - 16, kLineHeight, "Pick a name for the tester list", Graphics::kTextAlignCenter);
		new GUI::StaticTextWidget(this, 8, 21, _w - 16, kLineHeight, "(Discord name, not your real name)", Graphics::kTextAlignCenter);
		_edit = new GUI::EditTextWidget(this, 30, 37, 200, kLineHeight + 2, "", 0, 0, kDoneCmd);
		new GUI::StaticTextWidget(this, 8, 62, 160, kLineHeight, "Leave empty: anonymous", Graphics::kTextAlignCenter);
		new GUI::ButtonWidget(this, 174, 61, 72, 14, "OK", 0, kDoneCmd);
	}

	Common::String getName() const {
		Common::String name = _edit->getEditString();
		name.trim();
		while (name.size() > 32)
			name.deleteLastChar();
		return name.empty() ? Common::String("anonymous") : name;
	}

	void open() {
		GUI::Dialog::open();
		setFocusWidget(_edit);
		// The keyboard opens in the half of the screen without the pointer
		g_system->warpMouse(_x + 130, _y + 44);
		g_system->setFeatureState(OSystem::kFeatureVirtualKeyboard, true);
	}

	void close() {
		g_system->setFeatureState(OSystem::kFeatureVirtualKeyboard, false);
		GUI::Dialog::close();
	}

	void handleKeyDown(Common::KeyState state) {
		if (state.keycode == Common::KEYCODE_ESCAPE)
			close(); // keeps what was typed, like OK
		else
			GUI::Dialog::handleKeyDown(state);
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) {
		if (cmd == kDoneCmd)
			close();
		else
			GUI::Dialog::handleCommand(sender, cmd, data);
	}

private:
	enum { kDoneCmd = 'TNAM' };
	GUI::EditTextWidget *_edit;
};

// Raise this when the log starts to record something new: testers who agreed
// to the older list are then asked again. Keep the notice, README-release.txt
// and TESTING.md in step.
static const char *const kProfNoticeVersion = "2";

static bool s_agreed = false;

Common::String ps2sysinfoTesterLabel(void) {
	return s_agreed ? ConfMan.get("tester", Common::ConfigManager::kApplicationDomain) : Common::String("log off");
}

void ps2sysinfoAskConsent(void) {
	// A "yes" is remembered in ScummVM.ini; a "no" is not, so the next start
	// asks again.
	const Common::String &app = Common::ConfigManager::kApplicationDomain;
	bool agreed = ConfMan.get("prof_agreed", app) == kProfNoticeVersion;
	bool save = false;
	if (!agreed) {
		// Two pages, because the launcher screen is 320x200 and MessageDialog
		// cuts off lines that do not fit.
		GUI::MessageDialog what(
			"TEST BUILD: IT CAN KEEP A LOG\n"
			"The log would record:\n"
			"Console model, versions, temperature\n"
			"Memory cards, storage, controller\n"
			"Games, folders, files, speed, memory\n"
			"Menu keys, number of button presses\n"
			"The date, and a tester name you pick", "Next");
		if (what.runModal() == GUI::kMessageOK) {
			GUI::MessageDialog ask(
				"In Myst also: clicks, keys, places seen\n"
				"It leaves out the time of day, console\n"
				"ID, and drive label and serial number.\n"
				"The log stays on your device unless\n"
				"you send it. Full list: README.txt\n"
				"Without it, games run as normal.\n"
				"Keep a log?", "Yes", "No");
			agreed = ask.runModal() == GUI::kMessageOK;
		}
		if (agreed) {
			ConfMan.set("prof_agreed", kProfNoticeVersion, app);
			save = true;
		}
	}
	if (agreed && ConfMan.get("tester", app).empty()) {
		TesterNameDialog dialog;
		dialog.runModal();
		ConfMan.set("tester", dialog.getName(), app);
		save = true;
	}
	if (save)
		ConfMan.flushToDisk();
	s_agreed = agreed;
	ps2profSetConsent(agreed);
#ifdef PS2PLUS_WATCHDOG
	if (ConfMan.hasKey("dev_freeze_test"))
		ps2freezeTest(ConfMan.getInt("dev_freeze_test"));
#endif
	if (agreed)
		logMachine();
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
