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


// Disable symbol overrides so that we can use "FILE"
#define FORBIDDEN_SYMBOL_EXCEPTION_FILE
#define FORBIDDEN_SYMBOL_EXCEPTION_printf

#include "backends/platform/ps2/ps2prof.h"
#include "backends/platform/ps2/ps2sysinfo.h"
#include "backends/platform/ps2/fileio.h"

#include <tamtypes.h>
#include <kernel.h>
#include <fcntl.h>
#include <malloc.h>
#include <assert.h>
#include <string.h>

#include "common/config-manager.h"
#include "common/file.h"
#include "engines/engine.h"
#include "backends/platform/ps2/asyncfio.h"
#include "backends/platform/ps2/ps2debug.h"
#include "backends/platform/ps2/systemps2.h"

#define __PS2_FILE_SEMA__ 1

AsyncFio fio;

Ps2File::Ps2File() {
	_fd = -1;
	_fileSize = 0;
	_filePos = 0;
	_cacheSize = 0;
	_cachePos = 0;
	_eof = false;
	_err = false;

	// reads use a ring that starts small and grows up to CACHE_SIZE while a
	// file is streamed; writes are buffered whole and grow it as needed
	_bufSize = 128 * 1024;
	_ringSize = MIN<uint32>(CACHE_SIZE, _bufSize);
	_cacheBuf = (uint8 *)memalign(64, _bufSize);

	_cacheOpRunning = 0;
	_filePos = _physFilePos = _cachePos = 0;
	_fileSize = _bytesInCache = _cacheOfs = 0;
	_cacheOpRunning = false;
	_readBytesBlock = 0;
	_raWindow = 32 * 1024;
	_raRun = 0;
	_sequential = false;
	_prefetchEnd = 0;
#ifdef PS2PLUS_PROFILE
	if (++g_profOpenFiles > g_profMaxOpenFiles)
		g_profMaxOpenFiles = g_profOpenFiles;
#endif
	_stream = true;

#ifdef __PS2_FILE_SEMA__
	ee_sema_t newSema;
	newSema.init_count = 1;
	newSema.max_count = 1;
	_sema = CreateSema(&newSema);
	assert(_sema >= 0);
#endif
}

Ps2File::~Ps2File() {
#ifdef PS2PLUS_PROFILE
	g_profOpenFiles--;
#endif
	uint32 w;
	if (_fd >= 0) {

		if (_mode != O_RDONLY) {
			fio.seek(_fd, 0, SEEK_SET);
			fio.write(_fd, _cacheBuf, _filePos);
			w = fio.sync(_fd);
			dbg_printf("flushed wbuf: %x of %x\n", w, _filePos);
		}

		fio.close(_fd);
		uint32 r = fio.sync(_fd);
		dbg_printf("close [%d] - sync'd = %d\n", _fd, r);
	}

	free(_cacheBuf);

#ifdef __PS2_FILE_SEMA__
	DeleteSema(_sema);
#endif
}

bool Ps2File::open(const char *name, int mode) {
#if 1
	// ScummVM-PS2+: mcman ignores O_TRUNC, so rewriting a file that got
	// shorter (ScummVM.ini, icon files, saves) left stale bytes at its end.
	// Remove it first; FatFs-based devices also honour O_TRUNC.
	if (mode & O_TRUNC)
		fio.remove(name);
	_fd = fio.open(name, mode);

	dbg_printf("open %s [%d]\n", name, _fd);
#ifdef PS2PLUS_WATCHDOG
	sioprintf("WD file sema %d fd %d %s\n", _sema, _fd, name);
#endif

	if (_fd >= 0) {
		_mode = mode;
		_filePos = 0;

		if (_mode == O_RDONLY) {
			_fileSize = fio.seek(_fd, 0, SEEK_END);
			fio.seek(_fd, 0, SEEK_SET);
		}
		else
			_fileSize = 0;

		dbg_printf("  _mode = %x\n", _mode);
		dbg_printf("  _fileSize = %d\n", _fileSize);
		// dbg_printf("  _filePos = %d\n", _filePos);

		// ScummVMM: profiling builds log each open (and its size) and write
		// the log out at once, so a crash leaves the last file on the card.
		// The first open of each file on a FAT/exFAT device also says how
		// many pieces it is stored in (fragmented files read more slowly).
#ifdef PS2PLUS_PROFILE
		// Not for empty files: the driver never returns, which froze every save
		// to USB in profiler builds.
		int frags = _fileSize > 0 ? ps2sysinfoFragments(name, _fd) : -1;
		if (frags > 0)
			PS2PROF_EVENT("open %s (%d bytes, %d fragment%s)", name, _fileSize, frags, frags == 1 ? "" : "s");
		else
#endif
		PS2PROF_EVENT("open %s (%d bytes)", name, _fileSize);
		return true;
	}

	PS2PROF_EVENT("open %s failed (%d)", name, _fd);
	return false;
#else
	uint32 r;

	// hack: FIO does not reports size for RW (?)
	_fd = fio.open(name, O_RDONLY);
	if (_fd >= 0) {
		_fileSize = fio.seek(_fd, 0, SEEK_END);
		fio.seek(_fd, 0, SEEK_SET); /* rewind ! */

		if (_fileSize && mode != O_RDONLY) {
			fio.read(_fd, _cacheBuf, _fileSize);
			r = fio.sync(_fd);
			dbg_printf(" sz=%d, read=%d\n", _fileSize, r);
			assert(r == _fileSize);
		}

		fio.close(_fd);
	}
	else
		_fileSize = 0; /* new file */

	_fd = fio.open(name, mode);

	dbg_printf("open %s [%d]\n", name, _fd);

	if (_fd >= 0) {
		_mode = mode;
		_filePos = 0;

		if (_fileSize) { /* existing data */
			if (mode == O_RDONLY) {
				/* DANGER: for w* modes it will truncate your fine files */
				fio.seek(_fd, 0, SEEK_SET);
			}
			else if (_mode & O_APPEND) {
				fio.seek(_fd, 0, _fileSize);
				_filePos = _fileSize;
			}
			#if 0 /* file already trunc'd when opened as w* -> moved up */
			if (mode != O_RDONLY) {
				fio.read(_fd, _cacheBuf, _fileSize);
				r = fio.sync(_fd);
				dbg_printf(" sz=%d, read=%d\n", _fileSize, r);
				assert(r == _fileSize);
				// _fileSize = fio.seek(_fd, 0, SEEK_END);
			}
			#endif
		}

		dbg_printf("  _mode = %x\n", _mode);
		dbg_printf("  _fileSize = %d\n", _fileSize);
		dbg_printf("  _filePos = %d\n", _filePos);

		return true;
	} else
		return false;
#endif
}

int32 Ps2File::tell() {
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif
	int32 res = _filePos;
#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif
	return res;
}

int32 Ps2File::size() {
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif
	int32 res = _fileSize;
#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif
	return res;
}

bool Ps2File::eof() {
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif
	bool res = _eof; // (_filePos == _fileSize);
	// bool res = (_filePos >= _fileSize);
#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);

	// dbg_printf(" EOF [%d] : %d of %d  -> %d\n", _fd, _filePos, _fileSize, res);
#endif
	return res;
}

bool Ps2File::getErr() {
	return _err;
}

void Ps2File::setErr(bool err) {
	_err = err;
	_eof = err;
}

int Ps2File::seek(int32 offset, int origin) {
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif
	int seekDest;
	int res = -1;
	switch (origin) {
		case SEEK_SET:
			seekDest = offset;
			break;
		case SEEK_CUR:
			seekDest = _filePos + offset;
			break;
		case SEEK_END:
			seekDest = _fileSize + offset;
			break;
		default:
			seekDest = -1;
			break;
	}
	if ((seekDest >= 0) && (seekDest <= (int)_fileSize)) {
		// uint32 _rseek = fio.sync(_fd);
		_filePos = seekDest;
		// fio.seek(_fd, _filePos, SEEK_SET);
		// fio.sync(_fd);
		// _cacheSize = 0;
		_eof = false;
		res = 0;
	}
	else {
		_eof = true;
	}

	// dbg_printf("seek [%d]  %d  %d\n", _fd, offset, origin);
	// dbg_printf("  res = %d\n", res);

#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif

	return res;
}

// ScummVMM: every open file had a buffer of CACHE_SIZE (512 KB), but only files
// that are streamed make use of it. Riven has up to 8 files open.
// Not while a read is under way. Returns false if there is no memory for it.
bool Ps2File::growRing(uint32 wanted) {
	if (wanted > CACHE_SIZE)
		wanted = CACHE_SIZE;
	if (wanted > _fileSize)
		wanted = _fileSize; // all of it fits
	if (_ringSize >= wanted)
		return true;

	uint32 newSize = _ringSize;
	while (newSize < wanted)
		newSize *= 2;
	if (newSize > CACHE_SIZE)
		newSize = CACHE_SIZE;
	uint8 *newBuf = (uint8 *)memalign(64, newSize);
	if (!newBuf)
		return false;

	const uint32 first = MIN(_bytesInCache, _ringSize - _cacheOfs);
	memcpy(newBuf, _cacheBuf + _cacheOfs, first);
	memcpy(newBuf + first, _cacheBuf, _bytesInCache - first);
	free(_cacheBuf);
	_cacheBuf = newBuf;
	_cacheOfs = 0;
	_bufSize = _ringSize = newSize;
	return true;
}

void Ps2File::cacheReadAhead() {
	if (_cacheOpRunning) {
		// there's already some cache read running
		if (fio.poll(_fd)) // did it finish?
			cacheReadSync(); // yes.
	}
	if ((!_cacheOpRunning) && ((_readBytesBlock >= CACHE_READ_THRESHOLD) || _stream) && fio.fioAvail()) {
		// the engine seems to do sequential reads and there are no other I/Os going on. read ahead.
		uint32 cachePosEnd = _cachePos + _bytesInCache;

		if (_prefetchEnd) {
			if (_filePos <= _prefetchEnd && cachePosEnd >= _prefetchEnd)
				return; // all that was asked for is here
			_prefetchEnd = 0; // reading went on somewhere else
		}

		if (_cachePos > _filePos)
			return; // there was a seek in the meantime, don't cache.
		// ScummVM-PS2+: with a cache larger than 1.7.0's 64 KB, the read-ahead
		// target adapts: it doubles after 4 read-aheads in a row without a seek
		// and drops back to 32 KB on every seek (see read()). Streaming (SMUSH)
		// grows it to the whole cache; seek-heavy access keeps it small (Myst
		// ME's QuickTime movies alternate between video in the middle of the
		// file and audio at its end), so data isn't fetched only to be thrown
		// away.
		uint32 fillTarget = CACHE_FILL_MIN;
		uint32 step = 0;
		if (CACHE_SIZE > 64 * 1024) {
			fillTarget = MIN<uint32>(_raWindow, CACHE_FILL_MIN);
			// the old data kept, the target, and one more step
			const uint32 room = 64 * 1024 + fillTarget + MIN<uint32>(MAX_READ_STEP, fillTarget / 2);
			if (!growRing(room))
				fillTarget = MIN<uint32>(fillTarget, _ringSize / 4);
			// wait until a whole step fits: fewer, larger USB requests
			step = MIN<uint32>(MAX_READ_STEP, fillTarget / 2);
		}
		if (cachePosEnd - _filePos + step >= fillTarget && cachePosEnd - _filePos > 0)
			return; // cache is full enough.
		if (CACHE_SIZE > 64 * 1024 && ++_raRun >= 4 && _raWindow < CACHE_FILL_MIN) {
			_raWindow *= 2;
			_raRun = 0;
		}
		if (cachePosEnd == _fileSize)
			return; // can't read beyond EOF.

		assert(cachePosEnd < _fileSize);

		if (_cachePos + _bytesInCache <= _filePos) {
			_cacheOfs = _bytesInCache = 0;
			_cachePos = cachePosEnd = _filePos & ~READ_ALIGN_MASK;
			assert(_filePos == _physFilePos);
		} else {
			uint32 cacheDiff = _filePos - _cachePos;
			assert(_bytesInCache >= cacheDiff);
			// ScummVM-PS2+: with a cache larger than 64 KB, keep up to 64 KB
			// of already-read data. Rebel Assault jumps back a few KB on every
			// frame, which 1.7.0's cache turned into a device read each time.
			if (CACHE_SIZE > 64 * 1024)
				cacheDiff = (cacheDiff > 64 * 1024) ? cacheDiff - 64 * 1024 : 0;
			cacheDiff &= ~READ_ALIGN_MASK;
			_bytesInCache -= cacheDiff;
			_cachePos += cacheDiff;
			_cacheOfs = (_cacheOfs + cacheDiff) % _ringSize;
		}

		if (_physFilePos != cachePosEnd) {
			sioprintf("unexpected _physFilePos %d cache %d %d\n", _physFilePos, _cacheOfs, _bytesInCache);
			// assert(!(cachePosEnd & READ_ALIGN_MASK)); // romeo
			_physFilePos = fio.seek(_fd, cachePosEnd, SEEK_SET);
			if (_physFilePos != cachePosEnd) {
				sioprintf("cache seek error: seek to %d instead of %d, fs = %d\n", _physFilePos, cachePosEnd, _fileSize);
				return;
			}
		}

		uint32 cacheDest = (_cacheOfs + _bytesInCache) % _ringSize;
		uint32 cacheRead = _ringSize - _bytesInCache;
		if (cacheDest + cacheRead > _ringSize)
			cacheRead = _ringSize - cacheDest;
		if (cacheRead > MAX_READ_STEP)
			cacheRead = MAX_READ_STEP;
		// don't fetch far beyond the target (at least 32 KB, cache-line aligned)
		uint32 wanted = MAX<uint32>(fillTarget - (cachePosEnd - _filePos), step);
		if (wanted < 32 * 1024)
			wanted = 32 * 1024;
		wanted = (wanted + READ_ALIGN_MASK) & ~READ_ALIGN_MASK;
		if (cacheRead > wanted)
			cacheRead = wanted;
		cacheRead &= ~READ_ALIGN_MASK;
		if (!cacheRead)
			return; // ring buffer full

		assert((!(cacheRead & READ_ALIGN_MASK)) && cacheRead);

		_cacheOpRunning = true;
		fio.read(_fd, _cacheBuf + cacheDest, cacheRead);
	}
}

void Ps2File::cacheReadSync() {
	if (_cacheOpRunning) {
		int res = fio.sync(_fd);
		if (res < 0) // ScummVMM: record a failed read before the assert stops us
			PS2PROF_EVENT("read-ahead failed (%d) at %d of %d", res, _physFilePos, _fileSize);
		assert(res >= 0);
		_bytesInCache += res;
		_physFilePos += res;
		_cacheOpRunning = false;
	}
}

// ScummVMM: starts to load the data at pos in the background if nothing else is
// being read. Drops what the cache holds, so it is only for streams that jump
// about in a known way (the sound of a movie). With a size, the whole piece is
// loaded at once and nothing after it: the rest of a sound chunk used to wait
// behind a large read for the pictures (Riven's Red Orb movie, up to 180 ms).
void Ps2File::prefetch(uint32 pos, uint32 size) {
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif
	if (_cacheOpRunning && fio.poll(_fd))
		cacheReadSync();
	const uint32 start = pos & ~READ_ALIGN_MASK;
	uint32 wanted = 32 * 1024;
	if (size)
		wanted = MIN<uint32>((pos + size - start + READ_ALIGN_MASK) & ~READ_ALIGN_MASK, MAX_READ_STEP);
	const bool cached = pos >= _cachePos && pos < _cachePos + _bytesInCache;
	if (_mode == O_RDONLY && !_cacheOpRunning && !cached && pos < _fileSize && fio.fioAvail()) {
		bool ok = true;
		if (_physFilePos != start) {
			ok = fio.seek(_fd, start, SEEK_SET) == (int)start;
			if (ok)
				_physFilePos = start;
		}
		if (ok) {
			_cachePos = start;
			_cacheOfs = _bytesInCache = 0;
			_raWindow = 32 * 1024;
			_raRun = 0;
			_cacheOpRunning = true;
			fio.read(_fd, _cacheBuf, wanted);
			_prefetchEnd = size ? pos + size : 0;
		}
	}
#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif
}

// ScummVMM: keeps the cache filling between reads. From the first call on, the
// file is taken to be read from front to back, so the read-ahead starts large.
bool Ps2File::readAhead() {
	if (_mode != O_RDONLY)
		return true;
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif
	_sequential = true;
	_raWindow = CACHE_FILL_MIN;
	bool full = false;
	if (_cacheOpRunning && fio.poll(_fd))
		cacheReadSync();
	if (!_cacheOpRunning) {
		// Outside of the cache, only a read can tell where to go on
		if (_filePos < _cachePos || _filePos >= _cachePos + _bytesInCache)
			full = true;
		else if (fio.fioAvail()) {
			cacheReadAhead();
			full = !_cacheOpRunning;
		}
	}
#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif
	return full;
}

uint32 Ps2File::read(void *dest, uint32 len) {
	PS2PROF_SCOPE(PROF_READ);
#ifdef PS2PLUS_PROFILE
	const unsigned int tStart = ps2profNow();
#endif
	// uint32 r=0, d=0, ds=0, sz=0;
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif

#ifdef __PS2_FILE_DEBUG__
	dbg_printf("read (1) : _filePos = %d\n", _filePos);
	dbg_printf("read (1) : _cachePos = %d\n", _cachePos);
#endif

	if (len == 0) {
#ifdef __PS2_FILE_SEMA__
		SignalSema(_sema);
#endif
		return 0;
	}

	if (_filePos >= _fileSize) {
		_eof = true;
#ifdef __PS2_FILE_SEMA__
		SignalSema(_sema);
#endif
		return 0;
	}

	if ((_filePos+len) > _fileSize) {
		len = _fileSize-_filePos;
		_eof = true;
	}

	uint8 *destBuf = (uint8 *)dest;
	if ((_filePos < _cachePos) || (_filePos + len > _cachePos + _bytesInCache))
		cacheReadSync(); // we have to read from CD, sync cache.
#ifdef PS2PLUS_PROFILE
	const unsigned int tAhead = ps2profNow();
	unsigned int tSeek = 0, tRead = 0;
	bool othersBusy = false;
	const int32 startPos = _filePos;
	const uint32 oldCachePos = _cachePos, oldCacheLen = _bytesInCache, oldPhys = _physFilePos;
#endif

	while (len && (_filePos != _fileSize)) {
		if ((_filePos >= _cachePos) && (_filePos < _cachePos + _bytesInCache)) { // read from cache
			uint32 staPos = (_cacheOfs + (_filePos - _cachePos)) % _ringSize;
			uint32 cpyLen = _bytesInCache - (_filePos - _cachePos);
			if (cpyLen > len)
				cpyLen = len;
			if (staPos + cpyLen > _ringSize)
				cpyLen = _ringSize - staPos;

			assert(cpyLen);
			memcpy(destBuf, _cacheBuf + staPos, cpyLen);
			_filePos += cpyLen;
			destBuf += cpyLen;
			_readBytesBlock += len;
			len -= cpyLen;
		} else { // cache miss
			assert(!_cacheOpRunning);
#ifdef PS2PLUS_PROFILE
			unsigned int t1 = ps2profNow();
			othersBusy |= !fio.fioAvail();
#endif
			if (_physFilePos != _filePos) {
				// (a jump of more than 32 KB counts as a seek; 1.7.0 used
				// CACHE_SIZE / 2, which is the same for the 64 KB cache)
				if ((_filePos < _physFilePos) || (_filePos > _physFilePos + MIN<uint32>(CACHE_SIZE / 2, 32 * 1024)))
					_readBytesBlock = 0; // reset cache hit count
				// any seek out of the cache resets the read-ahead window
				_raWindow = _sequential ? (uint32)CACHE_FILL_MIN : 32 * 1024;
				_raRun = 0;

				_physFilePos = _filePos & ~READ_ALIGN_MASK;
				if (fio.seek(_fd, _physFilePos, SEEK_SET) != (int)_physFilePos)
					break; // read beyond EOF
			}

#ifdef PS2PLUS_PROFILE
			tSeek += ps2profNow() - t1;
			t1 = ps2profNow();
#endif
			int doRead = len + (_filePos - _physFilePos);
			doRead = (doRead + READ_ALIGN_MASK) & ~READ_ALIGN_MASK;

			if (doRead > MAX_READ_STEP)
				doRead = MAX_READ_STEP;
			if (doRead < 2048)
				doRead = 2048;

			fio.read(_fd, _cacheBuf, doRead);
			_cachePos = _physFilePos;
			_cacheOfs = 0;
			{
				const int res = fio.sync(_fd);
				if (res < 0) { // ScummVMM: was taken as a huge byte count
					PS2PROF_EVENT("read of %d failed (%d) at %d of %d", doRead, res, _physFilePos, _fileSize);
					break;
				}
				_bytesInCache = res;
			}
#ifdef PS2PLUS_PROFILE
			tRead += ps2profNow() - t1;
#endif
			_physFilePos += _bytesInCache;
			if (!_bytesInCache)
				break; // EOF
		}
	}
#ifndef ENABLE_PROFILING
	// doesn't play nice with -pg
#ifdef PS2PLUS_PROFILE
	const unsigned int tCopied = ps2profNow();
#endif
	cacheReadAhead();
#ifdef PS2PLUS_PROFILE
	{
		// Slow reads, and what they waited for: the read-ahead already under
		// way, moving to another place in the file, the read itself, or
		// starting the next read-ahead
		const unsigned int kMs = 294912, end = ps2profNow();
		if (end - tStart >= 40 * kMs)
			ps2profNote("slow read %u ms: ahead %u, seek %u%s, read %u, next %u | fd %d pos %d len %d, had %u+%u, next %u, window %u",
			            (end - tStart) / kMs, (tAhead - tStart) / kMs, tSeek / kMs, othersBusy ? " (busy)" : "", tRead / kMs,
			            (end - tCopied) / kMs, _fd, startPos, (int)(destBuf - (uint8 *)dest), oldCachePos, oldCacheLen, oldPhys, _raWindow / 1024);
	}
#endif
#endif
#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif
	return destBuf - (uint8 *)dest;
}

uint32 Ps2File::write(const void *src, uint32 len) {
#ifdef __PS2_FILE_SEMA__
	WaitSema(_sema);
#endif

	// ScummVM-PS2+: writes are buffered whole and flushed on close. 1.7.0
	// copied into the fixed 128 KB buffer without a bounds check, so a larger
	// savegame overwrote the heap. Grow the buffer instead.
	if (_filePos + len > _bufSize) {
		uint32 newSize = _bufSize * 2;
		while (newSize < _filePos + len)
			newSize *= 2;
		uint8 *newBuf = (uint8 *)memalign(64, newSize);
		if (!newBuf) {
			_err = true;
#ifdef __PS2_FILE_SEMA__
			SignalSema(_sema);
#endif
			return 0;
		}
		memcpy(newBuf, _cacheBuf, _filePos);
		free(_cacheBuf);
		_cacheBuf = newBuf;
		_bufSize = newSize;
	}

	memcpy(&_cacheBuf[_filePos], src, len);
	_filePos += len;

#ifdef __PS2_FILE_SEMA__
	SignalSema(_sema);
#endif

	return len;
}


PS2FileStream *PS2FileStream::makeFromPath(const Common::String &path, bool writeMode) {
	Ps2File *file = new Ps2File();

	int mode = writeMode ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY;

	if (file->open(path.c_str(), mode))
		return new PS2FileStream(file);

	delete file;
	return 0;
}

PS2FileStream::PS2FileStream(Ps2File *handle) : _handle(handle) {
	assert(handle);
}

PS2FileStream::~PS2FileStream() {
	delete _handle;
}

bool PS2FileStream::seek(int32 offs, int whence) {
	return _handle->seek(offs, whence) == 0;
}

int32 PS2FileStream::pos() const {
	return _handle->tell();
}

bool PS2FileStream::eos() const {
	return _handle->eof();
}

uint32 PS2FileStream::read(void *ptr, uint32 len) {
	return _handle->read(ptr, len);
}

uint32 PS2FileStream::write(const void *ptr, uint32 len) {
	return _handle->write(ptr, len);
}

bool PS2FileStream::flush() {
	// dbg_printf("flush not implemented\n");
	return true;
}

bool PS2FileStream::err() const {
	bool errVal = _handle->getErr();

	if (errVal) {
		dbg_printf("ferror -> %d\n", errVal);
	}

	return errVal;
}

void PS2FileStream::clearErr() {
	_handle->setErr(false);
}

int32 PS2FileStream::size() const {
	return _handle->size();
}



FILE *ps2_fopen(const char *fname, const char *mode) {
	Ps2File *file = new Ps2File();
	int _mode = O_RDONLY;

	dbg_printf("fopen(%s, %s)\n", fname, mode);

	if (mode[0] == 'r' && mode [1] == 'w')
		_mode = O_RDWR;
	else if (mode[0] == 'w')
		_mode = O_WRONLY | O_CREAT | O_TRUNC;
	else if (mode[0] == 'a')
		_mode = O_RDWR | O_CREAT | O_APPEND;

	if (file->open(fname, _mode))
		return (FILE *)file;

	delete file;
	return NULL;
}

int ps2_fclose(FILE *stream) {
	Ps2File *file = (Ps2File *)stream;

	delete file;

	return 0;
}


size_t ps2_fread(void *buf, size_t r, size_t n, FILE *stream) {
	assert(r != 0);
	return ((Ps2File *)stream)->read(buf, r * n) / r;
}

size_t ps2_fwrite(const void *buf, size_t r, size_t n, FILE *stream) {
	assert(r != 0);
	return ((Ps2File *)stream)->write(buf, r * n) / r;
}
