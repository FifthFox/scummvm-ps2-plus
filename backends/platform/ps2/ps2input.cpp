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

// ScummVM-PS2+: platform glue mixes PS2SDK/newlib headers with ScummVM headers
#define FORBIDDEN_SYMBOL_ALLOW_ALL


#define FORBIDDEN_SYMBOL_EXCEPTION_printf

#include <kernel.h>
#include <malloc.h>
#include <assert.h>
#include <libmouse.h>
#include <libkbd.h>
#include <math.h>
#include "backends/platform/ps2/ps2input.h"
#include "backends/platform/ps2/ps2pad.h"
#include "backends/platform/ps2/ps2osk.h"
#include "backends/platform/ps2/ps2stick.h"
#include "backends/platform/ps2/ps2prof.h"
#include "backends/platform/ps2/systemps2.h"
#include "common/events.h"
#include "common/system.h"
#ifdef PS2PLUS_WATCHDOG
#include "common/config-manager.h"
#include "backends/platform/ps2/ps2debug.h"
#endif

Ps2Input::Ps2Input(OSystem_PS2 *system, bool mouseLoaded, bool kbdLoaded) {
	_system = system;
	_mouseLoaded = mouseLoaded;
	_kbdLoaded = kbdLoaded;
	_pad = new Ps2Pad(system);
	_lastPadCheck = 0;
	_stickAxisX = _stickAxisY = 0;
	_posX = _posY = _mButtons = _padLastButtons = 0;
	_dirLast = 0;
	_dirSince = 0;
	_fracX = _fracY = 0.0f;
	_padLatch = _padSampleLast = _padTaps = 0;
	_minx = _miny = 0;
	_maxy = 239;
	_maxx = 319;
	_keyFlags = 0;
	_osk = NULL;
	_oskWasActive = false;
	_oskPassthrough = _oskSwallow = 0;
	_startUpPending = false;
	if (_mouseLoaded) {
		if (PS2MouseInit() >= 0) {
			PS2MouseSetReadMode(PS2MOUSE_READMODE_ABS);
			printf("PS2Mouse initialized\n");
		} else { // shouldn't happen if the drivers were correctly loaded
			printf("unable to initialize PS2Mouse!\n");
			_mouseLoaded = false;
		}
	}
	if (_kbdLoaded) {
		if (PS2KbdInit() >= 0) {
			PS2KbdSetReadmode(PS2KBD_READMODE_RAW);
			printf("PS2Kbd initialized\n");
		} else {
			printf("unable to initialize PS2Kbd!\n");
			_kbdLoaded = false;
		}
	}
}

Ps2Input::~Ps2Input(void) {
	delete _osk;
}

// ScummVM-PS2+: quick-tap latch ------------------------------------------
// The pad is only read when pollEvent() runs, which can be 100 ms apart
// while the GUI redraws. A tap that starts and ends between two reads was
// lost (e.g. the first press on the launcher's Start button). The timer
// thread samples the buttons every 10 ms and latches presses; a latched
// press the main thread never saw is reported as held for one read, so the
// game/GUI gets its down and then its up event.

void Ps2Input::samplePad(void) {
	uint16 buttons;
	if (!_pad->sampleButtons(&buttons))
		return;
	_padLatch |= buttons & ~_padSampleLast;
	_padSampleLast = buttons;
}

void Ps2Input::readPadLatched(uint16 *buttons, int16 *joyh, int16 *joyv) {
	_pad->readPad(buttons, joyh, joyv);
	asm volatile("di");
	const uint16 latched = _padLatch;
	_padLatch = 0;
	asm volatile("ei");
	_padTaps &= ~_padLastButtons;                          // taps already delivered
	_padTaps |= latched & ~_padLastButtons & ~*buttons;    // missed: pressed and released
	*buttons |= _padTaps;

#ifdef PS2PLUS_WATCHDOG
	// dev builds: dev_pad_keys=<script> in ScummVM.ini plays pad input from
	// dev_pad_delay ms after boot. Each step lasts 250 ms: U D L R X O T E s S
	// hold that button for the first 100 ms, x taps Cross for a single read,
	// w waits, @x,y; warps the pointer. u d l r hold a direction for the whole
	// step (repeat them for longer), g drags right (with
	// Cross), > and } push the stick right fully / a little.
	static Common::String script;
	static bool loaded = false;
	static uint pos = 0;
	static uint32 stepStart = 0, startAt = 0;
	static uint16 stepBits = 0;
	static uint32 stepHold = 100;
	static int16 stepStick = 0;
	if (!loaded && ConfMan.hasKey("dev_pad_keys")) {
		loaded = true;
		script = ConfMan.get("dev_pad_keys");
		startAt = ConfMan.hasKey("dev_pad_delay") ? (uint32)ConfMan.getInt("dev_pad_delay") : 0;
		sioprintf("dev_pad_keys: %s (from %u ms)\n", script.c_str(), startAt);
	}
	const uint32 now = _system->getMillis();
	if (loaded && now >= startAt && (pos < script.size() || stepBits)) {
		if (stepStart == 0 || now >= stepStart + 250) {
			stepStart = now;
			stepBits = 0;
			stepHold = 100;
			stepStick = 0;
			sioprintf("dev_pad_keys: pointer %d,%d\n", _posX, _posY);
			if (pos < script.size()) {
				const char c = script[pos++];
				static const char kCodes[] = "UDLRXOTEsS";
				static const uint16 kBits[] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CROSS,
					PAD_CIRCLE, PAD_TRIANGLE, PAD_START, PAD_SELECT, PAD_SQUARE };
				if (c == '@') {
					int x = 0, y = 0;
					while (pos < script.size() && script[pos] != ',')
						x = x * 10 + (script[pos++] - '0');
					pos++;
					while (pos < script.size() && script[pos] != ';')
						y = y * 10 + (script[pos++] - '0');
					pos++;
					warpTo(x, y);
					sioprintf("dev_pad_keys: warp %d,%d at %u ms\n", x, y, now);
				}
				if (c == 'x') { // quick tap: down on this read only
					stepBits = PAD_CROSS;
					stepHold = 1;
					sioprintf("dev_pad_keys: x (tap) at %u ms\n", now);
				}
				static const char kHeld[] = "udlr";
				for (int i = 0; kHeld[i]; i++)
					if (kHeld[i] == c) {
						stepBits = kBits[i];
						stepHold = 250;
					}
				if (c == 'g') { // drag: Cross and right held
					stepBits = PAD_CROSS | PAD_RIGHT;
					stepHold = 250;
				}
				if (c == '>' || c == '}')
					stepStick = (c == '>') ? 127 : 50;
				for (int i = 0; kCodes[i]; i++)
					if (kCodes[i] == c) {
						stepBits = kBits[i];
						sioprintf("dev_pad_keys: %c at %u ms\n", c, now);
					}
			}
		}
		if (now < stepStart + stepHold)
			*buttons |= stepBits;
		if (stepStick)
			*joyh = stepStick;
	}
#endif
}

// ScummVM-PS2+: on-screen keyboard -------------------------------------------

void Ps2Input::setOskVisible(bool visible) {
	if (visible) {
		if (!_osk)
			_osk = new Ps2Osk(_system->getScreen());
		if (_osk->isActive())
			return;
		// Open away from the pointer, which is usually on the text being edited.
		_osk->open(_posY > (_miny + _maxy) / 2);

		_oskPassthrough = _padLastButtons;
		_oskWasActive = true;
	} else if (_osk) {
		_osk->close();
	}
}

bool Ps2Input::isOskVisible(void) const {
	return _osk && _osk->isActive();
}

void Ps2Input::redrawOsk(void) {
	if (_osk)
		_osk->redraw();
}

// While the keyboard is open it owns the pad. Returns true with an event to
// deliver (a typed key, or the release of a button held when it opened).
bool Ps2Input::pollOsk(Common::Event *event) {
	uint16 buttons;
	int16 joyh, joyv;
	readPadLatched(&buttons, &joyh, &joyv);

#ifdef PS2PLUS_WATCHDOG
	// dev builds: dev_osk_keys=<script> in ScummVM.ini replays pad presses,
	// one every 250 ms: U D L R move, X cross, S square, O circle,
	// T triangle, E start, s select, P dump the keyboard image to the log.
	static Common::String devScript;
	static uint devPos = 0;
	static uint32 devNext = 0;
	static bool devLoaded = false;
	if (!devLoaded) {
		devLoaded = true;
		if (ConfMan.hasKey("dev_osk_keys"))
			devScript = ConfMan.get("dev_osk_keys");
	}
	if (devPos < devScript.size() && _system->getMillis() >= devNext) {
		devNext = _system->getMillis() + 250;
		static const char kCodes[] = "UDLRXSOTEs";
		static const uint16 kBits[] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CROSS,
			PAD_SQUARE, PAD_CIRCLE, PAD_TRIANGLE, PAD_START, PAD_SELECT };
		const char c = devScript[devPos++];
		if (c == 'P') {
			_osk->debugDump();
		} else {
			for (int i = 0; kCodes[i]; i++)
				if (kCodes[i] == c)
					buttons = kBits[i];
			_padLastButtons = 0;
		}
	} else if (devPos && devPos <= devScript.size()) {
		buttons = 0;
	}
#endif
	const uint16 pressed = buttons & ~_padLastButtons;
	const uint16 passReleased = _oskPassthrough & ~buttons;
	_oskPassthrough &= buttons;
	_padLastButtons = buttons;

	_osk->handlePad(buttons & ~_oskPassthrough, pressed, joyh, joyv, _system->getMillis());

	// Finish a click/key that started before the keyboard appeared (e.g.
	// Cross on a text field), so the GUI sees the matching release.
	if (passReleased & (PAD_CROSS | PAD_CIRCLE)) {
		event->type = (passReleased & PAD_CROSS) ? Common::EVENT_LBUTTONUP : Common::EVENT_RBUTTONUP;
		event->mouse.x = _posX;
		event->mouse.y = _posY;
		return true;
	}
	if (passReleased && getKeyEvent(event, passReleased, false))
		return true;

	return _osk->pollEvent(event);
}

void Ps2Input::newRange(uint16 minx, uint16 miny, uint16 maxx, uint16 maxy) {
	_minx = minx;
	_miny = miny;
	_maxx = maxx;
	_maxy = maxy;
	if (_mouseLoaded)
		PS2MouseSetBoundary(minx, maxx, miny, maxy);
	warpTo(_posX, _posY);
}

void Ps2Input::warpTo(uint16 x, uint16 y) {
	if ((x >= _minx) && (x <= _maxx) && (y >= _miny) && (y <= _maxy)) {
		_posX = x;
		_posY = y;
	} else {
		_posX = (x < _minx) ? (_minx) : ((x > _maxx) ? (_maxx) : (x));
		_posY = (y < _miny) ? (_miny) : ((y > _maxy) ? (_maxy) : (y));
	}
	if (_mouseLoaded)
		PS2MouseSetPosition(_posX, _posY);
}

#define JOY_THRESHOLD 30

// ps2RequestStickAxes(): see ps2stick.h
static volatile uint32 g_stickAxesUntil = 0;

void ps2RequestStickAxes() {
	g_stickAxesUntil = g_system->getMillis() + 250;
}

// pad stick value (-128..127, 0 = centre) to a joystick axis position
static int16 stickToAxis(int16 v) {
	if (ABS(v) <= JOY_THRESHOLD)
		return 0;
	// rescale so the dead zone's edge is 0 and full deflection is the maximum
	const int sign = (v < 0) ? -1 : 1;
	const int mag = MIN<int>(ABS(v), 127) - JOY_THRESHOLD;
	return (int16)(sign * (mag * Common::JOYAXIS_MAX / (127 - JOY_THRESHOLD)));
}

static bool axisMoved(int16 a, int16 b) {
	return ((a == 0) != (b == 0)) || ABS((int)a - (int)b) >= 512;
}
#define PAD_CHECK_TIME 20
#define STICK_CENTRE 12

int Ps2Input::mapKey(int key, int mod) { // copied from sdl backend
	if (key >= Common::KEYCODE_F1 && key <= Common::KEYCODE_F9) {
		return key - Common::KEYCODE_F1 + Common::ASCII_F1;
	} else if (key >= Common::KEYCODE_KP0 && key <= Common::KEYCODE_KP9) {
		return key - Common::KEYCODE_KP0 + '0';
	} else if (key >= Common::KEYCODE_UP && key <= Common::KEYCODE_PAGEDOWN) {
		return key;
	} else if (key >= 'a' && key <= 'z' && mod & Common::KBD_SHIFT) {
		return key & ~0x20;
	} else if (key >= Common::KEYCODE_NUMLOCK && key <= Common::KEYCODE_EURO) {
		return 0;
	}
	return key;
}

// ScummVMM: moves the pointer with the pad. The D-pad is for precise work: a tap
// is always exactly one pixel, and holding it creeps before it speeds up (it
// stays slow while Cross is held, i.e. when dragging). The left stick is for
// covering distance. Speeds are in pixels per second and grow with the width of
// the game's screen, so they do not depend on how often the game reads the pad.
// quickDpad: a game uses the stick as a joystick; the D-pad then moves at once.
bool Ps2Input::movePointer(uint16 buttons, int16 joyh, int16 joyv, bool quickDpad, uint32 time) {
	const uint16 dirs = buttons & PAD_DIR_MASK;
	const uint16 newDirs = dirs & ~_dirLast;
	if (dirs != _dirLast) {
		if (!dirs || !_dirLast)
			_dirSince = time;
		_dirLast = dirs;
	}

	int dx = 0, dy = 0;
	if (newDirs) {
		dx = ((newDirs & PAD_RIGHT) ? 1 : 0) - ((newDirs & PAD_LEFT) ? 1 : 0);
		dy = ((newDirs & PAD_DOWN) ? 1 : 0) - ((newDirs & PAD_UP) ? 1 : 0);
		_fracX = _fracY = 0.0f;
	}

	const uint32 elapsed = time - _lastPadCheck;
	if (elapsed >= PAD_CHECK_TIME) {
		_lastPadCheck = time;
		const float seconds = MIN<uint32>(elapsed, 60) / 1000.0f;
		const float width = (float)(_maxx - _minx + 1);
		if (ABS(joyh) < STICK_CENTRE) // sticks rarely rest exactly in the middle
			joyh = 0;
		if (ABS(joyv) < STICK_CENTRE)
			joyv = 0;
		const float stick = sqrtf((float)(joyh * joyh + joyv * joyv));
		if (stick > JOY_THRESHOLD) {
			const float push = MIN(1.0f, (stick - JOY_THRESHOLD) / (127 - JOY_THRESHOLD));
			const float speed = width * (0.12f + 0.68f * push);
			_fracX += joyh / stick * speed * seconds;
			_fracY += joyv / stick * speed * seconds;
		} else if (dirs && !newDirs) {
			const uint32 held = time - _dirSince;
			const float fast = width * 0.5f;
			float speed = 0.0f;
			if (quickDpad)
				speed = fast * MIN(1.0f, 0.3f + held / 350.0f);
			else if (held >= 250) {
				speed = 25.0f;
				if (held > 650)
					speed += (fast - speed) * MIN(1.0f, (held - 650) / 700.0f);
				if (buttons & PAD_CROSS)
					speed = MIN(speed, 50.0f);
			}
			_fracX += (((dirs & PAD_RIGHT) ? 1 : 0) - ((dirs & PAD_LEFT) ? 1 : 0)) * speed * seconds;
			_fracY += (((dirs & PAD_DOWN) ? 1 : 0) - ((dirs & PAD_UP) ? 1 : 0)) * speed * seconds;
		} else if (!dirs)
			_fracX = _fracY = 0.0f;
		const int wholeX = (int)_fracX, wholeY = (int)_fracY;
		_fracX -= wholeX;
		_fracY -= wholeY;
		dx += wholeX;
		dy += wholeY;
	}

	const uint16 newX = (uint16)CLIP<int>(_posX + dx, _minx, _maxx);
	const uint16 newY = (uint16)CLIP<int>(_posY + dy, _miny, _maxy);
	if (newX == _posX && newY == _posY)
		return false;
	_posX = newX;
	_posY = newY;
	return true;
}

bool Ps2Input::pollEvent(Common::Event *event) {
	bool checkPadMouse, checkPadKbd;
	checkPadMouse = checkPadKbd = _pad->padAlive();

	if (_mouseLoaded && (PS2MouseEnum() > 0)) { // usb mouse connected
		mouse_data mData;
		PS2MouseRead(&mData);
		if ((_posX != mData.x) || (_posY != mData.y)) {
			event->mouse.x = _posX = mData.x;
			event->mouse.y = _posY = mData.y;
			event->type = Common::EVENT_MOUSEMOVE;
            return true;
		}
		if (mData.buttons != _mButtons) {
			uint16 change = _mButtons ^ mData.buttons;
			_mButtons = mData.buttons;
			if (change & (PS2MOUSE_BTN1 | PS2MOUSE_BTN2)) {
				if (change & PS2MOUSE_BTN1)
					event->type = (_mButtons & PS2MOUSE_BTN1) ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
				else
					event->type = (_mButtons & PS2MOUSE_BTN2) ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP;
				event->mouse.x = _posX;
				event->mouse.y = _posY;
				return true;
			}
		}
		checkPadMouse = false;
	}
	if (_kbdLoaded) { // there's no way to tell if there's actually a keyboard connected
		PS2KbdRawKey key;
		if (PS2KbdReadRaw(&key) == 1) {
			if (_usbToSdlk[key.key]) {
				if ((_usbToSdlk[key.key] == Common::KEYCODE_LSHIFT) || (_usbToSdlk[key.key] == Common::KEYCODE_RSHIFT)) {
					if (key.state & 1)
						_keyFlags |= Common::KBD_SHIFT;
					else
						_keyFlags &= ~Common::KBD_SHIFT;
				} else if ((_usbToSdlk[key.key] == Common::KEYCODE_LCTRL) || (_usbToSdlk[key.key] == Common::KEYCODE_RCTRL)) {
					if (key.state & 1)
						_keyFlags |= Common::KBD_CTRL;
					else
						_keyFlags &= ~Common::KBD_CTRL;
				} else if ((_usbToSdlk[key.key] == Common::KEYCODE_LALT) || (_usbToSdlk[key.key] == Common::KEYCODE_RALT)) {
					if (key.state & 1)
						_keyFlags |= Common::KBD_ALT;
					else
						_keyFlags &= ~Common::KBD_ALT;
				}
				if (key.state & 1) // down
					event->type = Common::EVENT_KEYDOWN;
				else
					event->type = Common::EVENT_KEYUP;
				event->kbd.flags = 0;
				event->kbd.keycode = _usbToSdlk[key.key];
				event->kbd.ascii = mapKey(_usbToSdlk[key.key], _keyFlags);
				return true;
			} else
				printf("unknown keycode %02X - %02X\n", key.state, key.key);
		}
	}
	// ScummVM-PS2+: on-screen keyboard
	if (_osk && _osk->pollEvent(event))
		return true;
	if (_osk && _osk->isActive()) {
		if (_pad->padAlive() && pollOsk(event))
			return true;
		if (!_osk->isActive() && _osk->pollEvent(event))
			return true;
		if (_osk->isActive())
			return false;
	}
	if (_oskWasActive && !isOskVisible()) {
		// Buttons still held from the keyboard (Triangle, Cross...) must not
		// reach the game when they are released.
		_oskWasActive = false;
		_oskSwallow = _padLastButtons;
	}

	if (_startUpPending) {
		// ScummVMM: Start's F5 key-up follows its key-down straight away, so
		// a held Start does not repeat (which would close the menu it opened).
		_startUpPending = false;
		event->type = Common::EVENT_KEYUP;
		event->kbd.keycode = Common::KEYCODE_F5;
		event->kbd.flags = 0;
		event->kbd.ascii = mapKey(Common::KEYCODE_F5, 0);
		return true;
	}

	if (checkPadMouse || checkPadKbd) {
		// no usb mouse, simulate it using the pad
		uint16 buttons;
		int16 joyh, joyv;
		readPadLatched(&buttons, &joyh, &joyv);
#ifdef PS2PLUS_PROFILE
		{
			// ScummVMM: count new button presses and stick pushes, so the
			// tester log can leave out stretches with no one playing.
			static uint16 profLastButtons = 0;
			static bool profStickOut = false;
			const uint16 newly = buttons & ~profLastButtons;
			profLastButtons = buttons;
			unsigned int n = 0;
			for (uint16 b = newly; b; b &= b - 1)
				n++;
			const bool out = ABS(joyh) > JOY_THRESHOLD || ABS(joyv) > JOY_THRESHOLD;
			if (out && !profStickOut)
				n++;
			profStickOut = out;
			if (n)
				PS2PROF_COUNT(PROFC_INPUT, n);
		}
#endif
		// ScummVM-PS2+: L3 / R3 open the on-screen keyboard, except while a
		// game reads the stick as a joystick, where pressing it in by accident
		// during a flight would open the keyboard.
		const bool stickInUse = (int32)(g_stickAxesUntil - _system->getMillis()) > 0;
		if (!stickInUse && (buttons & ~_padLastButtons & ~_oskSwallow & (PAD_L3 | PAD_R3))) {
			_padLastButtons = buttons;
			setOskVisible(true);
			return false;
		}
		// Hide buttons held over from the keyboard, including their release.
		const uint16 swallowReleased = _oskSwallow & ~buttons;
		_oskSwallow &= buttons;
		_padLastButtons &= ~(swallowReleased | _oskSwallow);
		buttons &= ~_oskSwallow;
		uint16 btnChange = buttons ^ _padLastButtons;

		if (checkPadMouse) {
			if (btnChange & (PAD_CROSS | PAD_CIRCLE)) {
				const uint16 bit = (btnChange & PAD_CROSS) ? PAD_CROSS : PAD_CIRCLE;
				if (bit == PAD_CROSS)
					event->type = (buttons & PAD_CROSS) ?  Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
				else
					event->type = (buttons & PAD_CIRCLE) ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP;
				event->mouse.x = _posX;
				event->mouse.y = _posY;
				_padLastButtons = (_padLastButtons & ~bit) | (buttons & bit);
				return true;
			}
			uint32 time = _system->getMillis();
			const bool stickAxes = (int32)(g_stickAxesUntil - time) > 0;
#ifdef PS2PLUS_PROFILE
			static bool lastStickAxes = false;
			if (stickAxes != lastStickAxes) {
				lastStickAxes = stickAxes;
				PS2PROF_EVENT("pad: left stick %s", stickAxes ? "is a joystick (gameplay)" : "moves the pointer");
			}
#endif
			if (stickAxes) {
				const int16 ax = stickToAxis(joyh);
				const int16 ay = stickToAxis(joyv);
				if (axisMoved(ax, _stickAxisX) || axisMoved(ay, _stickAxisY)) {
					event->type = Common::EVENT_JOYAXIS_MOTION;
					if (axisMoved(ax, _stickAxisX)) {
						event->joystick.axis = Common::JOYSTICK_AXIS_LEFT_STICK_X;
						event->joystick.position = _stickAxisX = ax;
					} else {
						event->joystick.axis = Common::JOYSTICK_AXIS_LEFT_STICK_Y;
						event->joystick.position = _stickAxisY = ay;
					}
					return true;
				}
			} else
				_stickAxisX = _stickAxisY = 0;
			if (movePointer(buttons, stickAxes ? 0 : joyh, stickAxes ? 0 : joyv, stickAxes, time)) {
				event->type = Common::EVENT_MOUSEMOVE;
				event->mouse.x = _posX;
				event->mouse.y = _posY;
				return true;
			}
		}
		// Buttons without a key: a change left pending here would hide the
		// buttons after it from getKeyEvent().
		const uint16 noKey = PAD_DIR_MASK | PAD_L3 | PAD_R3;
		_padLastButtons = (_padLastButtons & ~noKey) | (buttons & noKey);
		btnChange &= ~noKey;
		if (checkPadKbd) {
			if (btnChange & PAD_START) {
				_padLastButtons = (_padLastButtons & ~PAD_START) | (buttons & PAD_START);
				if (buttons & PAD_START) {
					if (buttons & PAD_SELECT) {
						// ScummVMM: Select+Start opens ScummVM's menu in any
						// game, even where the game's scripts switch off F5.
						event->type = Common::EVENT_MAINMENU;
						PS2PROF_EVENT("pad: Select+Start (menu)");
					} else {
						// Start is F5: it opens the menu, and closes it again
						// (engines/dialogs.cpp). Sent as a tap, see above.
						event->type = Common::EVENT_KEYDOWN;
						event->kbd.keycode = Common::KEYCODE_F5;
						event->kbd.flags = 0;
						event->kbd.ascii = mapKey(Common::KEYCODE_F5, 0);
						_startUpPending = true;
						PS2PROF_EVENT("pad: Start pressed (F5)");
					}
					return true;
				}
				// Release: its key-up was already sent.
				btnChange &= ~PAD_START;
			}
			const uint16 bit = btnChange & -btnChange;
			if (getKeyEvent(event, bit, (bit & buttons) != 0)) {
				_padLastButtons = (_padLastButtons & ~bit) | (buttons & bit);
				return true;
			}
		}
	}
	return false;
}

bool Ps2Input::getKeyEvent(Common::Event *event, uint16 buttonCode, bool down) {
	// for simulating key presses with the pad
	if (buttonCode) {
		uint8 entry = 0;
		while (!(buttonCode & 1)) {
			entry++;
			buttonCode >>= 1;
		}
		if (_padCodes[entry]) {
			event->type = (down) ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP;
			event->kbd.keycode = _padCodes[entry];
			event->kbd.flags = _padFlags[entry];
			event->kbd.ascii = mapKey(_padCodes[entry], _padFlags[entry]);
			return true;
		}
	}
	return false;
}

const Common::KeyCode Ps2Input::_usbToSdlk[0x100] = {
	/* 00 */	Common::KEYCODE_INVALID,
	/* 01 */	Common::KEYCODE_INVALID,
	/* 02 */	Common::KEYCODE_INVALID,
	/* 03 */	Common::KEYCODE_INVALID,
	/* 04 */	Common::KEYCODE_a,
	/* 05 */	Common::KEYCODE_b,
	/* 06 */	Common::KEYCODE_c,
	/* 07 */	Common::KEYCODE_d,
	/* 08 */	Common::KEYCODE_e,
	/* 09 */	Common::KEYCODE_f,
	/* 0A */	Common::KEYCODE_g,
	/* 0B */	Common::KEYCODE_h,
	/* 0C */	Common::KEYCODE_i,
	/* 0D */	Common::KEYCODE_j,
	/* 0E */	Common::KEYCODE_k,
	/* 0F */	Common::KEYCODE_l,
	/* 10 */	Common::KEYCODE_m,
	/* 11 */	Common::KEYCODE_n,
	/* 12 */	Common::KEYCODE_o,
	/* 13 */	Common::KEYCODE_p,
	/* 14 */	Common::KEYCODE_q,
	/* 15 */	Common::KEYCODE_r,
	/* 16 */	Common::KEYCODE_s,
	/* 17 */	Common::KEYCODE_t,
	/* 18 */	Common::KEYCODE_u,
	/* 19 */	Common::KEYCODE_v,
	/* 1A */	Common::KEYCODE_w,
	/* 1B */	Common::KEYCODE_x,
	/* 1C */	Common::KEYCODE_y,
	/* 1D */	Common::KEYCODE_z,
	/* 1E */	Common::KEYCODE_1,
	/* 1F */	Common::KEYCODE_2,
	/* 20 */	Common::KEYCODE_3,
	/* 21 */	Common::KEYCODE_4,
	/* 22 */	Common::KEYCODE_5,
	/* 23 */	Common::KEYCODE_6,
	/* 24 */	Common::KEYCODE_7,
	/* 25 */	Common::KEYCODE_8,
	/* 26 */	Common::KEYCODE_9,
	/* 27 */	Common::KEYCODE_0,
	/* 28 */	Common::KEYCODE_RETURN,
	/* 29 */	Common::KEYCODE_ESCAPE,
	/* 2A */	Common::KEYCODE_BACKSPACE,
	/* 2B */	Common::KEYCODE_TAB,
	/* 2C */	Common::KEYCODE_SPACE,
	/* 2D */	Common::KEYCODE_MINUS,
	/* 2E */	Common::KEYCODE_EQUALS,
	/* 2F */	Common::KEYCODE_LEFTBRACKET,
	/* 30 */	Common::KEYCODE_RIGHTBRACKET,
	/* 31 */	Common::KEYCODE_BACKSLASH,
	/* 32 */	Common::KEYCODE_HASH,
	/* 33 */	Common::KEYCODE_SEMICOLON,
	/* 34 */	Common::KEYCODE_QUOTE,
	/* 35 */	Common::KEYCODE_BACKQUOTE,
	/* 36 */	Common::KEYCODE_COMMA,
	/* 37 */	Common::KEYCODE_PERIOD,
	/* 38 */	Common::KEYCODE_SLASH,
	/* 39 */	Common::KEYCODE_CAPSLOCK,
	/* 3A */	Common::KEYCODE_F1,
	/* 3B */	Common::KEYCODE_F2,
	/* 3C */	Common::KEYCODE_F3,
	/* 3D */	Common::KEYCODE_F4,
	/* 3E */	Common::KEYCODE_F5,
	/* 3F */	Common::KEYCODE_F6,
	/* 40 */	Common::KEYCODE_F7,
	/* 41 */	Common::KEYCODE_F8,
	/* 42 */	Common::KEYCODE_F9,
	/* 43 */	Common::KEYCODE_F10,
	/* 44 */	Common::KEYCODE_F11,
	/* 45 */	Common::KEYCODE_F12,
	/* 46 */	Common::KEYCODE_PRINT,
	/* 47 */	Common::KEYCODE_SCROLLOCK,
	/* 48 */	Common::KEYCODE_PAUSE,
	/* 49 */	Common::KEYCODE_INSERT,
	/* 4A */	Common::KEYCODE_HOME,
	/* 4B */	Common::KEYCODE_PAGEUP,
	/* 4C */	Common::KEYCODE_DELETE,
	/* 4D */	Common::KEYCODE_END,
	/* 4E */	Common::KEYCODE_PAGEDOWN,
	/* 4F */	Common::KEYCODE_RIGHT,
	/* 50 */	Common::KEYCODE_LEFT,
	/* 51 */	Common::KEYCODE_DOWN,
	/* 52 */	Common::KEYCODE_UP,
	/* 53 */	Common::KEYCODE_NUMLOCK,
	/* 54 */	Common::KEYCODE_KP_DIVIDE,
	/* 55 */	Common::KEYCODE_KP_MULTIPLY,
	/* 56 */	Common::KEYCODE_KP_MINUS,
	/* 57 */	Common::KEYCODE_KP_PLUS,
	/* 58 */	Common::KEYCODE_KP_ENTER,
	/* 59 */	Common::KEYCODE_KP1,
	/* 5A */	Common::KEYCODE_KP2,
	/* 5B */	Common::KEYCODE_KP3,
	/* 5C */	Common::KEYCODE_KP4,
	/* 5D */	Common::KEYCODE_KP5,
	/* 5E */	Common::KEYCODE_KP6,
	/* 5F */	Common::KEYCODE_KP7,
	/* 60 */	Common::KEYCODE_KP8,
	/* 61 */	Common::KEYCODE_KP9,
	/* 62 */	Common::KEYCODE_KP0,
	/* 63 */	Common::KEYCODE_KP_PERIOD,
	/* 64 */	Common::KEYCODE_INVALID,
	/* 65 */	Common::KEYCODE_INVALID,
	/* 66 */	Common::KEYCODE_INVALID,
	/* 67 */	Common::KEYCODE_KP_EQUALS,
	/* 68 */	Common::KEYCODE_INVALID,
	/* 69 */	Common::KEYCODE_INVALID,
	/* 6A */	Common::KEYCODE_INVALID,
	/* 6B */	Common::KEYCODE_INVALID,
	/* 6C */	Common::KEYCODE_INVALID,
	/* 6D */	Common::KEYCODE_INVALID,
	/* 6E */	Common::KEYCODE_INVALID,
	/* 6F */	Common::KEYCODE_INVALID,
	/* 70 */	Common::KEYCODE_INVALID,
	/* 71 */	Common::KEYCODE_INVALID,
	/* 72 */	Common::KEYCODE_INVALID,
	/* 73 */	Common::KEYCODE_INVALID,
	/* 74 */	Common::KEYCODE_INVALID,
	/* 75 */	Common::KEYCODE_INVALID,
	/* 76 */	Common::KEYCODE_INVALID,
	/* 77 */	Common::KEYCODE_INVALID,
	/* 78 */	Common::KEYCODE_INVALID,
	/* 79 */	Common::KEYCODE_INVALID,
	/* 7A */	Common::KEYCODE_INVALID,
	/* 7B */	Common::KEYCODE_INVALID,
	/* 7C */	Common::KEYCODE_INVALID,
	/* 7D */	Common::KEYCODE_INVALID,
	/* 7E */	Common::KEYCODE_INVALID,
	/* 7F */	Common::KEYCODE_INVALID,
	/* 80 */	Common::KEYCODE_INVALID,
	/* 81 */	Common::KEYCODE_INVALID,
	/* 82 */	Common::KEYCODE_INVALID,
	/* 83 */	Common::KEYCODE_INVALID,
	/* 84 */	Common::KEYCODE_INVALID,
	/* 85 */	Common::KEYCODE_INVALID,
	/* 86 */	Common::KEYCODE_INVALID,
	/* 87 */	Common::KEYCODE_INVALID,
	/* 88 */	Common::KEYCODE_INVALID,
	/* 89 */	Common::KEYCODE_INVALID,
	/* 8A */	Common::KEYCODE_INVALID,
	/* 8B */	Common::KEYCODE_INVALID,
	/* 8C */	Common::KEYCODE_INVALID,
	/* 8D */	Common::KEYCODE_INVALID,
	/* 8E */	Common::KEYCODE_INVALID,
	/* 8F */	Common::KEYCODE_INVALID,
	/* 90 */	Common::KEYCODE_INVALID,
	/* 91 */	Common::KEYCODE_INVALID,
	/* 92 */	Common::KEYCODE_INVALID,
	/* 93 */	Common::KEYCODE_INVALID,
	/* 94 */	Common::KEYCODE_INVALID,
	/* 95 */	Common::KEYCODE_INVALID,
	/* 96 */	Common::KEYCODE_INVALID,
	/* 97 */	Common::KEYCODE_INVALID,
	/* 98 */	Common::KEYCODE_INVALID,
	/* 99 */	Common::KEYCODE_INVALID,
	/* 9A */	Common::KEYCODE_INVALID,
	/* 9B */	Common::KEYCODE_INVALID,
	/* 9C */	Common::KEYCODE_INVALID,
	/* 9D */	Common::KEYCODE_INVALID,
	/* 9E */	Common::KEYCODE_INVALID,
	/* 9F */	Common::KEYCODE_INVALID,
	/* A0 */	Common::KEYCODE_INVALID,
	/* A1 */	Common::KEYCODE_INVALID,
	/* A2 */	Common::KEYCODE_INVALID,
	/* A3 */	Common::KEYCODE_INVALID,
	/* A4 */	Common::KEYCODE_INVALID,
	/* A5 */	Common::KEYCODE_INVALID,
	/* A6 */	Common::KEYCODE_INVALID,
	/* A7 */	Common::KEYCODE_INVALID,
	/* A8 */	Common::KEYCODE_INVALID,
	/* A9 */	Common::KEYCODE_INVALID,
	/* AA */	Common::KEYCODE_INVALID,
	/* AB */	Common::KEYCODE_INVALID,
	/* AC */	Common::KEYCODE_INVALID,
	/* AD */	Common::KEYCODE_INVALID,
	/* AE */	Common::KEYCODE_INVALID,
	/* AF */	Common::KEYCODE_INVALID,
	/* B0 */	Common::KEYCODE_INVALID,
	/* B1 */	Common::KEYCODE_INVALID,
	/* B2 */	Common::KEYCODE_INVALID,
	/* B3 */	Common::KEYCODE_INVALID,
	/* B4 */	Common::KEYCODE_INVALID,
	/* B5 */	Common::KEYCODE_INVALID,
	/* B6 */	Common::KEYCODE_INVALID,
	/* B7 */	Common::KEYCODE_INVALID,
	/* B8 */	Common::KEYCODE_INVALID,
	/* B9 */	Common::KEYCODE_INVALID,
	/* BA */	Common::KEYCODE_INVALID,
	/* BB */	Common::KEYCODE_INVALID,
	/* BC */	Common::KEYCODE_INVALID,
	/* BD */	Common::KEYCODE_INVALID,
	/* BE */	Common::KEYCODE_INVALID,
	/* BF */	Common::KEYCODE_INVALID,
	/* C0 */	Common::KEYCODE_INVALID,
	/* C1 */	Common::KEYCODE_INVALID,
	/* C2 */	Common::KEYCODE_INVALID,
	/* C3 */	Common::KEYCODE_INVALID,
	/* C4 */	Common::KEYCODE_INVALID,
	/* C5 */	Common::KEYCODE_INVALID,
	/* C6 */	Common::KEYCODE_INVALID,
	/* C7 */	Common::KEYCODE_INVALID,
	/* C8 */	Common::KEYCODE_INVALID,
	/* C9 */	Common::KEYCODE_INVALID,
	/* CA */	Common::KEYCODE_INVALID,
	/* CB */	Common::KEYCODE_INVALID,
	/* CC */	Common::KEYCODE_INVALID,
	/* CD */	Common::KEYCODE_INVALID,
	/* CE */	Common::KEYCODE_INVALID,
	/* CF */	Common::KEYCODE_INVALID,
	/* D0 */	Common::KEYCODE_INVALID,
	/* D1 */	Common::KEYCODE_INVALID,
	/* D2 */	Common::KEYCODE_INVALID,
	/* D3 */	Common::KEYCODE_INVALID,
	/* D4 */	Common::KEYCODE_INVALID,
	/* D5 */	Common::KEYCODE_INVALID,
	/* D6 */	Common::KEYCODE_INVALID,
	/* D7 */	Common::KEYCODE_INVALID,
	/* D8 */	Common::KEYCODE_INVALID,
	/* D9 */	Common::KEYCODE_INVALID,
	/* DA */	Common::KEYCODE_INVALID,
	/* DB */	Common::KEYCODE_INVALID,
	/* DC */	Common::KEYCODE_INVALID,
	/* DD */	Common::KEYCODE_INVALID,
	/* DE */	Common::KEYCODE_INVALID,
	/* DF */	Common::KEYCODE_INVALID,
	/* E0 */	Common::KEYCODE_LCTRL,
	/* E1 */	Common::KEYCODE_LSHIFT,
	/* E2 */	Common::KEYCODE_LALT,
	/* E3 */	Common::KEYCODE_INVALID,
	/* E4 */	Common::KEYCODE_RCTRL,
	/* E5 */	Common::KEYCODE_RSHIFT,
	/* E6 */	Common::KEYCODE_RALT,
	/* E7 */	Common::KEYCODE_INVALID,
	/* E8 */	Common::KEYCODE_INVALID,
	/* E9 */	Common::KEYCODE_INVALID,
	/* EA */	Common::KEYCODE_INVALID,
	/* EB */	Common::KEYCODE_INVALID,
	/* EC */	Common::KEYCODE_INVALID,
	/* ED */	Common::KEYCODE_INVALID,
	/* EE */	Common::KEYCODE_INVALID,
	/* EF */	Common::KEYCODE_INVALID,
	/* F0 */	Common::KEYCODE_INVALID,
	/* F1 */	Common::KEYCODE_INVALID,
	/* F2 */	Common::KEYCODE_INVALID,
	/* F3 */	Common::KEYCODE_INVALID,
	/* F4 */	Common::KEYCODE_INVALID,
	/* F5 */	Common::KEYCODE_INVALID,
	/* F6 */	Common::KEYCODE_INVALID,
	/* F7 */	Common::KEYCODE_INVALID,
	/* F8 */	Common::KEYCODE_INVALID,
	/* F9 */	Common::KEYCODE_INVALID,
	/* FA */	Common::KEYCODE_INVALID,
	/* FB */	Common::KEYCODE_INVALID,
	/* FC */	Common::KEYCODE_INVALID,
	/* FD */	Common::KEYCODE_INVALID,
	/* FE */	Common::KEYCODE_INVALID,
	/* FF */	Common::KEYCODE_INVALID
};

const Common::KeyCode Ps2Input::_padCodes[16] = {
	Common::KEYCODE_1,                  // Select
	Common::KEYCODE_INVALID,            // L3
	Common::KEYCODE_INVALID,            // R3
	Common::KEYCODE_F5,                 // Start
	Common::KEYCODE_INVALID,            // Up
	Common::KEYCODE_INVALID,            // Right
	Common::KEYCODE_INVALID,            // Down
	Common::KEYCODE_INVALID,            // Left
	Common::KEYCODE_KP0,                // L2
	Common::KEYCODE_PERIOD,             // R2
	Common::KEYCODE_n,                  // L1
	Common::KEYCODE_y,                  // R1
	Common::KEYCODE_ESCAPE,             // Triangle
	Common::KEYCODE_INVALID,            // Circle => Right mouse button
	Common::KEYCODE_INVALID,            // Cross  => Left mouse button
	Common::KEYCODE_RETURN              // Square
};

const Common::KeyCode Ps2Input::_padFlags[16] = {
	Common::KEYCODE_INVALID,            // Select
	Common::KEYCODE_INVALID,            // L3
	Common::KEYCODE_INVALID,            // R3
	Common::KEYCODE_INVALID,            // Start
	Common::KEYCODE_INVALID,            // Up
	Common::KEYCODE_INVALID,            // Right
	Common::KEYCODE_INVALID,            // Down
	Common::KEYCODE_INVALID,            // Left
	Common::KEYCODE_INVALID,            // L2
	Common::KEYCODE_INVALID,            // R2
	Common::KEYCODE_INVALID,            // L1
	Common::KEYCODE_INVALID,            // R1
	Common::KEYCODE_INVALID,            // Triangle
	Common::KEYCODE_INVALID,            // Circle
	Common::KEYCODE_INVALID,            // Cross
	Common::KEYCODE_INVALID             // Square
};
