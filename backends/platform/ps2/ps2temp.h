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

// #define __USE_LIBMC__
#include <string.h>
#include "backends/fs/ps2/ps2-fs-factory.h"

enum PS2Device {
	CD_DEV = 0,   // cdfs: (cdfs.irx) / cdrom0: (BIOS, boot path only)
	HD_DEV,       // pfs0: (APA/PFS hard disk)
	USB_DEV,      // mass: / massN: -- any BDM block device (USB, MX4SIO, iLink, ATA exFAT/FAT32)
	HOST_DEV,     // host: (ps2link / PCSX2 host filesystem)
	MC_DEV,       // mc0: / mc1:
	MMCE_DEV,     // mmce0: / mmce1: (mmceman.irx)
	ERR_DEV = -1
};

// BDM covers more than USB; keep the old name for existing call sites.
#define MASS_DEV USB_DEV

inline PS2Device _getDev(const char *s) {
	if (!s || !*s)
		return ERR_DEV;

	if (strncmp(s, "cdrom", 5) == 0 || strncmp(s, "cdfs", 4) == 0)
		return CD_DEV;
	else if (strncmp(s, "pfs", 3) == 0 || strncmp(s, "hdd", 3) == 0)
		return HD_DEV;
	else if (strncmp(s, "mass", 4) == 0)
		return USB_DEV;
	else if (strncmp(s, "host", 4) == 0)
		return HOST_DEV;
	else if (strncmp(s, "mmce", 4) == 0)
		return MMCE_DEV;
	else if (strncmp(s, "mc", 2) == 0)
		return MC_DEV;
	else
		return ERR_DEV;
}

inline PS2Device _getDev(Common::String& cs) {
	const char *s = cs.c_str();
	return _getDev(s);
}

inline PS2Device _getDev(Common::FSNode& n) {
	const char *s = n.getPath().c_str();
	return _getDev(s);
}
