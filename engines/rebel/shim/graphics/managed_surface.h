/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

/*
 * ScummVM-PS2+: stand-in for graphics/managed_surface.h from current ScummVM, providing only
 * what the Rebel Assault engine uses. Only engines/rebel sees this directory.
 */

#ifndef REBEL_SHIM_GRAPHICS_MANAGED_SURFACE_H
#define REBEL_SHIM_GRAPHICS_MANAGED_SURFACE_H

#include "common/rect.h"
#include "graphics/surface.h"

namespace Graphics {

/** Wraps a Surface; only the 8-bit scaled transparent blit is provided. */
class ManagedSurface {
public:
	Surface *surfacePtr() { return &_surface; }

	void transBlitFrom(const Surface &src, const Common::Rect &srcRect, const Common::Rect &destRect,
			uint32 transColor = 0, bool flipped = false) {
		if (srcRect.isEmpty() || destRect.isEmpty())
			return;
		const int dw = destRect.width(), dh = destRect.height();
		const int sw = srcRect.width(), sh = srcRect.height();
		for (int y = 0; y < dh; ++y) {
			const int dy = destRect.top + y;
			if (dy < 0 || dy >= _surface.h)
				continue;
			const byte *srow = (const byte *)src.getBasePtr(srcRect.left, srcRect.top + y * sh / dh);
			byte *drow = (byte *)_surface.getBasePtr(0, dy);
			for (int x = 0; x < dw; ++x) {
				const int dx = destRect.left + x;
				if (dx < 0 || dx >= _surface.w)
					continue;
				int sx = x * sw / dw;
				if (flipped)
					sx = sw - 1 - sx;
				const byte c = srow[sx];
				if (c != transColor)
					drow[dx] = c;
			}
		}
	}

private:
	Surface _surface;
};

} // End of namespace Graphics

#endif
