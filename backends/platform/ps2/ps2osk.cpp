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

// ScummVM-PS2+: on-screen keyboard for the PS2 pad. See ps2osk.h.

#define FORBIDDEN_SYMBOL_EXCEPTION_printf

#include <malloc.h>
#include <string.h>

#include "backends/platform/ps2/ps2osk.h"
#include "backends/platform/ps2/ps2pad.h"
#include "backends/platform/ps2/Gs2dScreen.h"

#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/surface.h"

// Printf-layer palette (Gs2dScreen::_binaryClut).
enum {
	kColClear     = 4,  // transparent
	kColPanel     = 5,  // darkened game picture
	kColHelp      = 6,  // light grey text
	kColKey       = 8,  // key background
	kColKeyHi     = 9,  // highlighted key background
	kColText      = 10, // key label
	kColTextHi    = 11  // highlighted key label
};

#ifdef PS2PLUS_WATCHDOG
void sioprintf(const char *zFormat, ...);
#endif

static const int kLayerW = 320;
static const int kLayerH = 200;

static const int kCols = 12;
static const int kCharRows = 4;
static const int kRows = kCharRows + 1; // last row: special keys
static const int kCellW = 26;
static const int kCellH = 16;
static const int kGridX = (kLayerW - kCols * kCellW) / 2;
static const int kHelpH = 13;
static const int kPanelH = 3 + kHelpH + kRows * kCellH + 3;

// Every character here has a Common::KeyCode equal to its ASCII value
// (letters use the lower-case code plus KBD_SHIFT for capitals).
static const char *const kCharLayout[kCharRows] = {
	"1234567890-&",
	"qwertyuiop()",
	"asdfghjkl:;'",
	"zxcvbnm,.?!/"
};

enum { kSpShift, kSpSpace, kSpDel, kSpEnter, kSpDone, kSpCount };

static const struct {
	int col, width;
} kSpecials[kSpCount] = {
	{ 0, 3 }, { 3, 3 }, { 6, 2 }, { 8, 2 }, { 10, 2 }
};

static const char *const kHelpText = "X type  [] del  O space  START enter  /\\ close";

static const int kJoyDeadzone = 64;  // joyh/joyv are -128..127
static const uint32 kRepeatDelay = 300;
static const uint32 kRepeatRate = 90;

Ps2Osk::Ps2Osk(Gs2dScreen *screen)
	: _screen(screen), _buf(NULL), _active(false), _atTop(false), _shift(false),
	  _row(1), _col(0), _heldDirs(0), _nextRepeat(0) {
}

Ps2Osk::~Ps2Osk(void) {
	free(_buf);
}

void Ps2Osk::open(bool atTop) {
	if (!_buf)
		_buf = (uint8 *)memalign(64, kLayerW * kLayerH);
	if (!_buf)
		return;
	_atTop = atTop;
	_heldDirs = 0;
	_active = true;
	redraw();
}

void Ps2Osk::close(void) {
	if (!_active)
		return;
	_active = false;
	_screen->clearPrintfOverlay();
}

int Ps2Osk::specialAt(int col) const {
	for (int i = 0; i < kSpCount; i++)
		if (col >= kSpecials[i].col && col < kSpecials[i].col + kSpecials[i].width)
			return i;
	return kSpCount - 1;
}

void Ps2Osk::move(int dx, int dy) {
	if (dy) {
		_row = (_row + dy + kRows) % kRows;
		if (_row == kCharRows)
			_col = kSpecials[specialAt(_col)].col;
	}
	if (dx) {
		if (_row == kCharRows) {
			const int sp = (specialAt(_col) + dx + kSpCount) % kSpCount;
			_col = kSpecials[sp].col;
		} else {
			_col = (_col + dx + kCols) % kCols;
		}
	}
	redraw();
}

void Ps2Osk::pushKey(Common::KeyCode keycode, uint16 ascii, byte flags) {
	Common::Event ev;
	ev.type = Common::EVENT_KEYDOWN;
	ev.kbd = Common::KeyState(keycode, ascii, flags);
	_events.push(ev);
	ev.type = Common::EVENT_KEYUP;
	_events.push(ev);
}

void Ps2Osk::typeChar(char c) {
	if (c >= 'a' && c <= 'z') {
		if (_shift)
			pushKey((Common::KeyCode)c, c - 'a' + 'A', Common::KBD_SHIFT);
		else
			pushKey((Common::KeyCode)c, c, 0);
	} else {
		pushKey((Common::KeyCode)c, c, 0);
	}
}

void Ps2Osk::activate(void) {
	if (_row < kCharRows) {
		typeChar(kCharLayout[_row][_col]);
		return;
	}
	switch (specialAt(_col)) {
	case kSpShift:
		_shift = !_shift;
		redraw();
		break;
	case kSpSpace:
		pushKey(Common::KEYCODE_SPACE, ' ', 0);
		break;
	case kSpDel:
		pushKey(Common::KEYCODE_BACKSPACE, Common::ASCII_BACKSPACE, 0);
		break;
	case kSpEnter:
		pushKey(Common::KEYCODE_RETURN, Common::ASCII_RETURN, 0);
		close();
		break;
	case kSpDone:
	default:
		close();
		break;
	}
}

void Ps2Osk::handlePad(uint16 buttons, uint16 pressed, int16 joyh, int16 joyv, uint32 now) {
	if (!_active)
		return;

	// Directions: D-pad or left stick, with key repeat while held.
	uint16 dirs = buttons & PAD_DIR_MASK;
	if (joyh < -kJoyDeadzone) dirs |= PAD_LEFT;
	if (joyh > kJoyDeadzone)  dirs |= PAD_RIGHT;
	if (joyv < -kJoyDeadzone) dirs |= PAD_UP;
	if (joyv > kJoyDeadzone)  dirs |= PAD_DOWN;

	const uint16 newDirs = dirs & ~_heldDirs;
	bool doMove = false;
	uint16 moveDirs = 0;
	if (newDirs) {
		doMove = true;
		moveDirs = newDirs;
		_nextRepeat = now + kRepeatDelay;
	} else if (dirs && now >= _nextRepeat) {
		doMove = true;
		moveDirs = dirs;
		_nextRepeat = now + kRepeatRate;
	}
	_heldDirs = dirs;
	if (doMove) {
		const int dx = ((moveDirs & PAD_RIGHT) ? 1 : 0) - ((moveDirs & PAD_LEFT) ? 1 : 0);
		const int dy = ((moveDirs & PAD_DOWN) ? 1 : 0) - ((moveDirs & PAD_UP) ? 1 : 0);
		if (dx || dy)
			move(dx, dy);
	}

	if (pressed & PAD_CROSS)
		activate();
	if (pressed & PAD_SQUARE)
		pushKey(Common::KEYCODE_BACKSPACE, Common::ASCII_BACKSPACE, 0);
	if (pressed & PAD_CIRCLE)
		pushKey(Common::KEYCODE_SPACE, ' ', 0);
	if (pressed & PAD_SELECT) {
		_shift = !_shift;
		redraw();
	}
	if (pressed & PAD_L1)
		pushKey(Common::KEYCODE_LEFT, 0, 0);
	if (pressed & PAD_R1)
		pushKey(Common::KEYCODE_RIGHT, 0, 0);
	if (pressed & (PAD_L2 | PAD_R2)) {
		// Move the keyboard out of the way of the text being edited.
		_atTop = !_atTop;
		redraw();
	}
	if (pressed & PAD_START) {
		pushKey(Common::KEYCODE_RETURN, Common::ASCII_RETURN, 0);
		close();
	}
	if (pressed & (PAD_TRIANGLE | PAD_L3 | PAD_R3))
		close();
}

bool Ps2Osk::pollEvent(Common::Event *event) {
	if (_events.empty())
		return false;
	*event = _events.pop();
	return true;
}

static void fillRect(uint8 *buf, int x, int y, int w, int h, uint8 col) {
	for (int j = 0; j < h; j++)
		memset(buf + (y + j) * kLayerW + x, col, w);
}

static void drawLabel(Graphics::Surface &surf, const char *text, int x, int y, int w, int h, uint8 col) {
	const Graphics::Font &font = *FontMan.getFontByUsage(Graphics::FontManager::kGUIFont);
	const int tw = font.getStringWidth(text);
	const int ty = y + (h - font.getFontHeight()) / 2;
	font.drawString(&surf, text, x + (w - tw) / 2, ty, tw, col);
}

void Ps2Osk::redraw(void) {
	if (!_active || !_buf)
		return;

	memset(_buf, kColClear, kLayerW * kLayerH);

	const int panelY = _atTop ? 2 : kLayerH - kPanelH - 2;
	fillRect(_buf, 0, panelY, kLayerW, kPanelH, kColPanel);

	Graphics::Surface surf;
	surf.init(kLayerW, kLayerH, kLayerW, _buf, Graphics::PixelFormat::createFormatCLUT8());

	drawLabel(surf, kHelpText, 0, panelY + 3, kLayerW, kHelpH, kColHelp);

	const int gridY = panelY + 3 + kHelpH;
	char label[2] = { 0, 0 };
	for (int row = 0; row < kCharRows; row++) {
		for (int col = 0; col < kCols; col++) {
			const bool hi = (row == _row && col == _col);
			const int x = kGridX + col * kCellW;
			const int y = gridY + row * kCellH;
			fillRect(_buf, x + 1, y + 1, kCellW - 2, kCellH - 2, hi ? kColKeyHi : kColKey);
			char c = kCharLayout[row][col];
			if (_shift && c >= 'a' && c <= 'z')
				c = c - 'a' + 'A';
			label[0] = c;
			drawLabel(surf, label, x + 1, y + 1, kCellW - 2, kCellH - 2, hi ? kColTextHi : kColText);
		}
	}

	static const char *const kSpecialLabels[kSpCount] = { NULL, "SPACE", "DEL", "ENTER", "DONE" };
	const int y = gridY + kCharRows * kCellH;
	for (int i = 0; i < kSpCount; i++) {
		const bool hi = (_row == kCharRows && specialAt(_col) == i);
		const int x = kGridX + kSpecials[i].col * kCellW;
		const int w = kSpecials[i].width * kCellW;
		fillRect(_buf, x + 1, y + 1, w - 2, kCellH - 2, hi ? kColKeyHi : kColKey);
		const char *text = (i == kSpShift) ? (_shift ? "abc" : "ABC") : kSpecialLabels[i];
		drawLabel(surf, text, x + 1, y + 1, w - 2, kCellH - 2, hi ? kColTextHi : kColText);
	}

	_screen->copyPrintfOverlay(_buf);
}

#ifdef PS2PLUS_WATCHDOG
// One log line per pixel row of the panel: palette index as a hex digit.
void Ps2Osk::debugDump(void) {
	if (!_active || !_buf)
		return;
	const int panelY = _atTop ? 2 : kLayerH - kPanelH - 2;
	char line[kLayerW + 1];
	line[kLayerW] = 0;
	for (int y = panelY; y < panelY + kPanelH; y++) {
		for (int x = 0; x < kLayerW; x++)
			line[x] = "0123456789ABCDEF"[_buf[y * kLayerW + x] & 15];
		sioprintf("OSKDUMP %s\n", line);
	}
}
#endif
