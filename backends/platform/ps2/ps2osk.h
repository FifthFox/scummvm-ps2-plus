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

// ScummVM-PS2+: on-screen keyboard for the PS2 pad.
//
// A grid keyboard drawn on the backend's printf layer (320x200, on top of
// game and GUI). While it is open the pad drives it instead of the pointer:
// D-pad / left stick move, Cross types the highlighted key, and the typed
// characters are sent as ordinary key events, so it works anywhere ScummVM
// or a game reads the keyboard. It opens by itself when ScummVM or a game
// requests OSystem::kFeatureVirtualKeyboard (launcher text fields, save
// names, Rebel Assault passcodes / pilot names) and with L3 or R3.

#ifndef __PS2OSK_H__
#define __PS2OSK_H__

#include "common/scummsys.h"
#include "common/events.h"
#include "common/queue.h"

class Gs2dScreen;

class Ps2Osk {
public:
	Ps2Osk(Gs2dScreen *screen);
	~Ps2Osk(void);

	bool isActive(void) const { return _active; }
	void open(bool atTop);
	void close(void);

	// Feed the current pad state while active. 'pressed' holds the buttons
	// that went down since the last call.
	void handlePad(uint16 buttons, uint16 pressed, int16 joyh, int16 joyv, uint32 now);
	// Key events produced by the keyboard, one at a time.
	bool pollEvent(Common::Event *event);
	// Re-upload the keyboard image (after something else used the layer).
	void redraw(void);
#ifdef PS2PLUS_WATCHDOG
	void debugDump(void); // dev builds: keyboard image to the log
#endif

private:
	void move(int dx, int dy);
	void activate(void);
	void pushKey(Common::KeyCode keycode, uint16 ascii, byte flags);
	void typeChar(char c);
	int specialAt(int col) const;

	Gs2dScreen *_screen;
	uint8 *_buf;
	bool _active;
	bool _atTop;
	bool _shift;
	int _row, _col;
	uint16 _heldDirs;
	uint32 _nextRepeat;
	Common::Queue<Common::Event> _events;
};

#endif // __PS2OSK_H__
