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

#ifndef __PS2INPUT_H__
#define __PS2INPUT_H__

#include "common/system.h"
#include "common/keyboard.h"

class OSystem_PS2;
class Ps2Pad;
class Ps2Osk;

namespace Common {
struct Event;
}

class Ps2Input {
public:
	Ps2Input(OSystem_PS2 *system, bool mouseLoaded, bool kbdLoaded);
	~Ps2Input(void);
	void newRange(uint16 minx, uint16 miny, uint16 maxx, uint16 maxy);
	bool pollEvent(Common::Event *event);
	void warpTo(uint16 x, uint16 y);
	// ScummVM-PS2+: on-screen keyboard (ps2osk.h)
	void setOskVisible(bool visible);
	bool isOskVisible(void) const;
	void redrawOsk(void);
	// ScummVM-PS2+: called from the 10 ms timer thread to catch quick taps.
	void samplePad(void);
private:
	void readPadLatched(uint16 *buttons, int16 *joyh, int16 *joyv);
	bool pollOsk(Common::Event *event);
	bool movePointer(uint16 buttons, int16 joyh, int16 joyv, bool quickDpad, uint32 time);
	int mapKey(int key, int mod);
	bool getKeyEvent(Common::Event *event, uint16 buttonCode, bool down);
	OSystem_PS2 *_system;
	Ps2Pad *_pad;

	uint16 _minx, _maxx, _miny, _maxy;

	uint16 _posX, _posY;
	uint16 _mButtons;
	uint16 _padLastButtons;
	uint32 _lastPadCheck;
	int16 _stickAxisX, _stickAxisY; // last positions sent while ps2RequestStickAxes() is active
	uint16 _dirLast;             // movePointer(): D-pad at the last call
	uint32 _dirSince;            // when it was pressed
	float _fracX, _fracY;        // parts of a pixel still to move
	volatile uint16 _padLatch;   // presses seen by samplePad(), not yet taken
	uint16 _padSampleLast;       // samplePad()'s previous reading
	uint16 _padTaps;             // missed taps, reported as held until seen

	bool _mouseLoaded, _kbdLoaded;
	Ps2Osk *_osk;
	bool _oskWasActive;
	uint16 _oskPassthrough; // held when the keyboard opened: release goes to the game/GUI
	uint16 _oskSwallow;     // held when the keyboard closed: ignored until released
	bool _startUpPending;   // Start is sent as a tap: its key-up goes out next poll
	int _keyFlags;
	static const Common::KeyCode _padCodes[16], _padFlags[16];
	static const Common::KeyCode _usbToSdlk[0x100];
};

#endif // __PS2INPUT_H__
