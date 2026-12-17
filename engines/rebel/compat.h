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
 * ScummVM-PS2+: compatibility shims that let the Rebel Assault code from
 * current ScummVM build against the ScummVM 1.7.0 core (common/, graphics/).
 * Only the handful of newer APIs that the Rebel code uses are provided here.
 */

#ifndef REBEL_COMPAT_H
#define REBEL_COMPAT_H

#include "common/scummsys.h"
#include "common/debug.h"
#include "common/debug-channels.h"
#include "common/endian.h"
#include "common/language.h"
#include "common/str.h"
#include "common/stream.h"
#include "common/util.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>

// Signed unaligned reads (current ScummVM common/endian.h).
#ifndef READ_LE_INT16
#define READ_LE_INT16(a) ((int16)READ_LE_UINT16(a))
#define READ_BE_INT16(a) ((int16)READ_BE_UINT16(a))
#define READ_LE_INT32(a) ((int32)READ_LE_UINT32(a))
#define READ_BE_INT32(a) ((int32)READ_BE_UINT32(a))
#endif

/** Current ScummVM: is debug channel @p channel enabled at @p level? */
inline bool debugChannelSet(int level, uint32 channel) {
	return gDebugLevel >= level && (channel == 0 || DebugMan.isDebugChannelEnabled(channel));
}

/** Bit mask for bit @p x counted from the MSB (SCUMM engine helper). */
inline byte revBitMask(int x) { return 0x80 >> x; }

namespace Common {

/** Save files on 1.7.0 are plain WriteStreams; Rebel never seeks in them. */
typedef WriteStream SeekableWriteStream;

/** Simplified Chinese is not a separate language in 1.7.0. */
static const Language ZH_CHN = ZH_TWN;

/** Bounded sprintf (current ScummVM common/str.h). */
inline int sprintf_s(char *dst, size_t size, const char *format, ...) {
	va_list va;
	va_start(va, format);
	const int r = vsnprintf(dst, size, format, va);
	va_end(va);
	return r;
}

template<size_t N>
inline int sprintf_s(char (&dst)[N], const char *format, ...) {
	va_list va;
	va_start(va, format);
	const int r = vsnprintf(dst, N, format, va);
	va_end(va);
	return r;
}

/**
 * Minimal stand-in for Common::Path (introduced in ScummVM 2.8). The Rebel
 * code only builds paths from strings, joins them with '/' and asks for the
 * base name, so a String with '/' separators is enough.
 */
class Path : public String {
public:
	Path() {}
	Path(const char *s) : String(s) {}
	Path(const String &s) : String(s) {}
	Path(const char *s, char sep) : String(s) { normalize(sep); }
	Path(const String &s, char sep) : String(s) { normalize(sep); }

	String toString(char sep = '/') const {
		String r(*this);
		if (sep != '/')
			for (uint i = 0; i < r.size(); ++i)
				if (r[i] == '/')
					r.setChar(sep, i);
		return r;
	}
	String baseName() const {
		const char *s = c_str();
		const char *slash = strrchr(s, '/');
		return String(slash ? slash + 1 : s);
	}
	bool empty() const { return String::empty(); }
	Path join(const Path &other) const {
		if (empty())
			return other;
		String r(*this);
		if (lastChar() != '/')
			r += '/';
		r += other;
		return Path(r);
	}
	Path appendComponent(const String &c) const { return join(Path(c)); }

private:
	void normalize(char sep) {
		if (sep == '/')
			return;
		for (uint i = 0; i < size(); ++i)
			if ((*this)[i] == sep)
				setChar('/', i);
	}
};

} // End of namespace Common

namespace Graphics {

/**
 * Nearest-neighbour scaling blit for 8-bit surfaces (the only pixel format the
 * Rebel code passes). Mirrors the signature of Graphics::scaleBlit in current
 * ScummVM; the format arguments are accepted and ignored.
 */
template<class F>
inline bool scaleBlit(byte *dst, const byte *src, uint dstPitch, uint srcPitch,
		int dstW, int dstH, int srcW, int srcH, const F &, bool = false) {
	if (srcW <= 0 || srcH <= 0)
		return false;
	for (int y = 0; y < dstH; ++y) {
		const byte *s = src + (y * srcH / dstH) * srcPitch;
		byte *d = dst + y * dstPitch;
		for (int x = 0; x < dstW; ++x)
			d[x] = s[x * srcW / dstW];
	}
	return true;
}

} // End of namespace Graphics

#endif
