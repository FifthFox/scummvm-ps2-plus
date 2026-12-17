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
 * ScummVM-PS2+: ScummFile for the standalone Rebel Assault engine.
 * Rebel Assault data is never XOR-encrypted or packed in SCUMM containers,
 * so this is a plain Common::File plus the openSubFile() hook that the
 * (Mac) Rebel Assault II archive reader calls.
 *
 * Data copied straight off a CD often keeps ISO 9660 version suffixes
 * ("O1LOGO.ANM;1"), so open() falls back to the name with ";1" appended.
 */

#ifndef REBEL_FILE_H
#define REBEL_FILE_H

#include "common/file.h"
#include "rebel/compat.h"

namespace Rebel {

class ScummEngine;

class BaseScummFile : public Common::File {
public:
	BaseScummFile() {}
	void setEnc(byte) {}
	virtual bool open(const Common::Path &filename) {
		if (Common::File::open(filename))
			return true;
		return Common::File::open(Common::String(filename) + ";1");
	}
	virtual bool openSubFile(const Common::Path &filename) { return false; }
	Common::String getDebugName() const { return getName(); }
};

class ScummFile : public BaseScummFile {
public:
	explicit ScummFile(const ScummEngine *vm) {}
};

} // End of namespace Rebel

#endif
