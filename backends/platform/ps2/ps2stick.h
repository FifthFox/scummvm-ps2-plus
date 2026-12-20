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

#ifndef PS2STICK_H
#define PS2STICK_H

// ScummVM-PS2+: by default the left analog stick moves the mouse pointer at
// a speed set by how far it is pushed. Games that read a joystick position
// (Rebel Assault's flight and aiming) call ps2RequestStickAxes() every frame
// while they want one: the stick then stops moving the pointer and sends
// EVENT_JOYAXIS_MOTION (axis 0 = X, 1 = Y, -32767..32767, 0 inside the
// dead zone) instead. The request lapses 250 ms after the last call, so the
// pointer comes back in menus and in ScummVM's own dialogs.
void ps2RequestStickAxes();

#endif
