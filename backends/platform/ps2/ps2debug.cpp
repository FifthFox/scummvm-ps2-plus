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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "ps2debug.h"
#include <stdio.h>
#include <stdarg.h>
#include <sio.h>

// ScummVM-PS2+: boot/driver diagnostics go to both the EE SIO port (shown in
// PCSX2's EE console, and on real hardware via a SIO adapter) and stdout
// (forwarded by ps2link, or shown in PCSX2's IOP console).
void sioprintf(const char *zFormat, ...) {
	va_list ap;
	char resStr[1024];

	va_start(ap, zFormat);
	vsnprintf(resStr, sizeof(resStr), zFormat, ap);
	va_end(ap);

	printf("%s", resStr);

	for (const char *pos = resStr; *pos; pos++) {
		if (*pos == '\n')
			sio_putc('\r'); // SIO terminal needs explicit CRLF
		sio_putc(*pos);
	}
}
