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
 * ScummVM-PS2+: stand-in for graphics/macgamma.h from current ScummVM, providing only
 * what the Rebel Assault engine uses. Only engines/rebel sees this directory.
 */

#ifndef REBEL_SHIM_GRAPHICS_MACGAMMA_H
#define REBEL_SHIM_GRAPHICS_MACGAMMA_H

#include "common/scummsys.h"

namespace Graphics {

// Only read for the Mac hi-res screen, which this engine never creates
// (ScummEngine::_macScreen is always null), so an identity table is enough.
struct MacGammaIdentity {
	byte operator[](int i) const { return (byte)i; }
};
static const MacGammaIdentity macGammaCorrectionLookUp = MacGammaIdentity();

} // End of namespace Graphics

#endif
