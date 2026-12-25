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

// ScummVMM: machine report for the profiler log (see ps2sysinfo.cpp).
#ifndef PS2PLUS_PS2SYSINFO_H
#define PS2PLUS_PS2SYSINFO_H

#ifdef PS2PLUS_PROFILE
#include "common/str.h"

// For the launcher: the tester's name, or "log off" if the tester said no.
Common::String ps2sysinfoTesterLabel(void);
// Start-up notice: says what the log records and asks the tester to agree.
// Only a "yes" starts the log, beginning with the machine report (build,
// console, memory cards, storage device). Needs the GUI to be up.
void ps2sysinfoAskConsent(void);
// The game being started (target, gameid, platform, path...).
void ps2sysinfoLogGame(void);
// Fragment count of a file just opened on a FAT/exFAT device, the first
// time each file is opened; -1 otherwise.
int ps2sysinfoFragments(const char *name, int fd);
// Temperature from the MechaCon's sensor in tenths of a degree C, or
// PS2SYSINFO_NO_TEMP if this console gives no reading. Cheap enough for
// every 30 s; logged once in the machine report.
#define PS2SYSINFO_NO_TEMP (-10000)
int ps2sysinfoTemperature(void);
#endif

#endif
