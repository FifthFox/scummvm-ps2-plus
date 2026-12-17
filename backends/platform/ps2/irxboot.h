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

#ifndef __IRXBOOT_H__
#define __IRXBOOT_H__

#include "common/scummsys.h"

// ScummVM-PS2+ (Stage 1b): IOP modules are embedded into the ELF at build time
// (bin2c from $PS2SDK/iop/irx/) and selected per STORAGE= profile by
// Makefile.ps2, which emits the ordered list as PS2PLUS_IRX_LIST in
// ps2plus_config.h. Nothing is read from the boot device.

enum IrxPurpose {
	NOTHING = 0,
	CD_DRIVER,      // cdfs.irx            -> cdfs:
	HDD_DRIVER,     // ps2hdd/ps2fs        -> pfs0:
	MASS_DRIVER,    // *_bd + bdm + fatfs  -> mass:
	MMCE_DRIVER,    // mmceman             -> mmce0:/mmce1:
	MOUSE_DRIVER,
	KBD_DRIVER,
	SOUND_DRIVER,   // audsrv
	NET_DRIVER
};

enum IrxFlags {
	IRX_REQUIRED = 0,
	IRX_OPTIONAL = 1     // failure is reported but boot continues
};

struct IrxResult {
	const char *name;
	IrxPurpose purpose;
	int flags;
	int eeResult;        // SifExecModuleBuffer() return value
	int iopResult;       // module's _start() return value
};

#define IRX_MAX_MODULES 32

// Resets the IOP (unless PS2PLUS_NO_IOP_RESET is defined) and applies the
// sbv patches needed to execute modules from EE memory.
void resetIop(void);

// Executes every embedded module of the active profile, in order.
// Fills results[] and returns the number of modules attempted.
int loadEmbeddedIrx(IrxResult *results, int maxResults);

// Profile description, e.g. "usb".
const char *irxProfileName(void);

#endif // __IRXBOOT_H__
