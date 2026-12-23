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


#include "asyncfio.h"
#include <tamtypes.h>
#include <kernel.h>
#include <fcntl.h>
#include <iox_stat.h>
#include <io_common.h>
#include <assert.h>
#include <string.h>
#include <fileXio_rpc.h>
#include "backends/platform/ps2/ps2debug.h"
#include "backends/platform/ps2/ps2prof.h"

// ScummVM-PS2+: fileXioInit() normally also re-routes newlib's POSIX I/O
// (stdout, fopen, ...) through fileXio. This backend runs fileXio in
// asynchronous FXIO_NOWAIT mode and tracks the single pending operation itself,
// so libc I/O on the same RPC client would corrupt that state. Defining the
// override hooks here keeps libc on its default (fio) path; the archive member
// that would install the fileXio ops is then never linked.
extern "C" {
void _ps2sdk_fileXio_init(void) {}
void _ps2sdk_fileXio_deinit(void) {}
int _ps2sdk_fileXio_get_block_size(void) { return 16384; }
void _ps2sdk_fileXio_set_block_size(int size) { (void)size; }
}

#define DEFAULT_MODE (FIO_S_IRUSR | FIO_S_IWUSR | FIO_S_IRGRP | FIO_S_IWGRP | FIO_S_IROTH | FIO_S_IWOTH)

// ScummVM-PS2+: callers pass newlib <fcntl.h> flags (O_RDONLY=0, O_WRONLY=1,
// O_RDWR=2, O_APPEND=0x8), but fileXio hands them unchanged to iomanX, whose
// drivers expect the IOP encoding from <io_common.h> (FIO_O_RDONLY=1,
// FIO_O_WRONLY=2, FIO_O_RDWR=3, FIO_O_APPEND=0x100). The legacy <fileio.h>
// used to define O_* with the IOP values. Without this translation,
// bdmfs_fatfs opens every "read-only" file without FA_READ: the open succeeds
// (so game detection works) but every read fails with FR_DENIED.
static int toIopOpenFlags(int flags) {
	int iop;
	switch (flags & O_ACCMODE) {
	case O_WRONLY: iop = FIO_O_WRONLY; break;
	case O_RDWR:   iop = FIO_O_RDWR;   break;
	default:       iop = FIO_O_RDONLY; break;
	}
	if (flags & O_APPEND) iop |= FIO_O_APPEND;
	if (flags & O_CREAT)  iop |= FIO_O_CREAT;
	if (flags & O_TRUNC)  iop |= FIO_O_TRUNC;
	if (flags & O_EXCL)   iop |= FIO_O_EXCL;
	return iop;
}

// Directory path per handle, only used to name the device in dclose errors.
static char s_dirPath[MAX_HANDLES][48];

AsyncFio::AsyncFio(void) {
	_runningOp = NULL;
	memset(const_cast<int *>(_ioSlots), 0, MAX_HANDLES * sizeof(int));
	ee_sema_t newSema;
	newSema.init_count = 1;
	newSema.max_count = 1;
	_ioSema = CreateSema(&newSema);
}

AsyncFio::~AsyncFio(void) {
	DeleteSema(_ioSema);
}

int AsyncFio::open(const char *name, int ioMode) {
	WaitSema(_ioSema);
	checkSync();
	int res;
	fileXioOpen(name, toIopOpenFlags(ioMode), DEFAULT_MODE);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	//dbg_printf("FIO: open(%s, %d) => %d\n", name, ioMode, res);
	return res;
}

int AsyncFio::open(const char *name, int ioMode, int mode) {
	WaitSema(_ioSema);
	checkSync();
	int res;
	fileXioOpen(name, toIopOpenFlags(ioMode), mode);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	// dbg_printf("FIO: open ext(%s, %d, %d) => %d", name, ioMode, mode, res);
	return res;
}

void AsyncFio::close(int handle) {
	WaitSema(_ioSema);
	checkSync();
	fileXioClose(handle);
	int res;
	fileXioWaitAsync(FXIO_WAIT, &res);
	// modern iomanX returns the closed fd on success; only < 0 is an error
	if (res < 0)
		sioprintf("ERROR: fileXioClose(%d) failed, EC %d\n", handle, res);
	_ioSlots[handle] = 0;
	SignalSema(_ioSema);
}

void AsyncFio::checkSync(void) {
	PS2PROF_BEAT();
	if (_runningOp) {
		fileXioWaitAsync(FXIO_WAIT, const_cast<int *>(_runningOp));
		_runningOp = NULL;
	}
}

void AsyncFio::read(int fd, void *dest, unsigned int len) {
	WaitSema(_ioSema);
	checkSync();
	assert(fd < MAX_HANDLES);
	_runningOp = _ioSlots + fd;
	PS2PROF_COUNT(PROFC_READBYTES, len);
	PS2PROF_COUNT(PROFC_READS, 1);
	fileXioRead(fd, (unsigned char *)dest, len);
	SignalSema(_ioSema);
}

void AsyncFio::write(int fd, const void *src, unsigned int len) {
	WaitSema(_ioSema);
	checkSync();
	assert(fd < MAX_HANDLES);
	_runningOp = _ioSlots + fd;
	fileXioWrite(fd, (unsigned char *)const_cast<void *>(src), len);
	SignalSema(_ioSema);
}

void AsyncFio::remove(const char *path) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioRemove(path);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
}

int AsyncFio::seek(int fd, int offset, int whence) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioLseek(fd, offset, whence);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::mkdir(const char *name) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioMkdir(name, DEFAULT_MODE);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

// ScummVMM: entry type and size without opening it (MMCE opens folders as
// files and files as folders, so opens cannot tell them apart).
int AsyncFio::getstat(const char *name, iox_stat_t *st) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioGetStat(name, st);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::devctl(const char *name, int cmd, void *arg, unsigned int arglen, void *buf, unsigned int buflen) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioDevctl(name, cmd, arg, arglen, buf, buflen);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::ioctl2(int fd, int cmd, void *arg, unsigned int arglen, void *buf, unsigned int buflen) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioIoctl2(fd, cmd, arg, arglen, buf, buflen);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::dopen(const char *name) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioDopen(name);
	fileXioWaitAsync(FXIO_WAIT, &res);
	if (res >= 0 && res < MAX_HANDLES) {
		strncpy(s_dirPath[res], name, sizeof(s_dirPath[0]) - 1);
		s_dirPath[res][sizeof(s_dirPath[0]) - 1] = '\0';
	}
	SignalSema(_ioSema);
	dbg_printf("FIO: dopen(%s) => %d\n", name, res);
	return res;
}

int AsyncFio::dread(int fd, iox_dirent_t *dest) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioDread(fd, dest);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

void AsyncFio::dclose(int fd) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioDclose(fd);
	fileXioWaitAsync(FXIO_WAIT, &res);
	//assert(res == 0);
	dbg_printf("FIO: dclose(%d) => %d\n", fd, res);
	if (res < 0) // modern iomanX returns the closed fd on success
		sioprintf("ERROR: fileXioDclose(%d) failed, EC %d [%s]\n", fd, res,
		          (fd >= 0 && fd < MAX_HANDLES) ? s_dirPath[fd] : "?");
	SignalSema(_ioSema);
}

int AsyncFio::chdir(const char *name) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioChdir(name);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::mount(const char *mountpoint, const char *mountstring, int flag) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioMount(mountpoint, mountstring, flag);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::umount(const char *mountpoint) {
	int res;
	WaitSema(_ioSema);
	checkSync();
	fileXioUmount(mountpoint);
	fileXioWaitAsync(FXIO_WAIT, &res);
	SignalSema(_ioSema);
	return res;
}

int AsyncFio::sync(int fd) {
	WaitSema(_ioSema);
	if (_runningOp == _ioSlots + fd)
		checkSync();
	int res = _ioSlots[fd];
	_ioSlots[fd] = 0;
	SignalSema(_ioSema);
	return res;
}

bool AsyncFio::poll(int fd) {
	bool retVal = false;
	if (PollSema(_ioSema) >= 0) {
		if (_runningOp == _ioSlots + fd) {
			if (fileXioWaitAsync(FXIO_NOWAIT, const_cast<int *>(_runningOp)) == FXIO_COMPLETE) {
				_runningOp = NULL;
				retVal = true;
			} else
				retVal = false;
		} else
			retVal = true;
		SignalSema(_ioSema);
	}
	return retVal;
}

bool AsyncFio::fioAvail(void) {
	bool retVal = false;
	if (PollSema(_ioSema) > 0) {
		if (_runningOp) {
			if (fileXioWaitAsync(FXIO_NOWAIT, const_cast<int *>(_runningOp)) == FXIO_COMPLETE) {
				_runningOp = NULL;
				retVal = true;
			} else
				retVal = false;
		} else
			retVal = true;
		SignalSema(_ioSema);
	}
	return retVal;
}
