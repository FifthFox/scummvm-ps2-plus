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

#include <kernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <malloc.h>
#include <assert.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <delaythread.h>
#include <sbv_patches.h>
#include <elf-loader.h>
#include <fcntl.h>

#include <audsrv.h>
#include <libcdvd.h>
#include <libhdd.h>
#include <libmc.h>
#include <libpad.h>
#include <fileXio_rpc.h>

#include "ps2plus_config.h"

#include "common/config-manager.h"
#include "common/fs.h"
#include "common/events.h"
#include "common/file.h"
#include "common/scummsys.h"

#include "backends/platform/ps2/asyncfio.h"
#include "backends/platform/ps2/ps2prof.h"
#include "backends/platform/ps2/ps2sysinfo.h"
#include "backends/platform/ps2/fileio.h"
#include "backends/platform/ps2/Gs2dScreen.h"
#include "backends/platform/ps2/ps2debug.h"
#include "backends/platform/ps2/ps2input.h"
#include "backends/platform/ps2/savefilemgr.h"
#include "backends/platform/ps2/sysdefs.h"
#include "backends/platform/ps2/systemps2.h"

#include "backends/fs/ps2/ps2-fs-factory.h"
#include "backends/plugins/ps2/ps2-provider.h"

#include "backends/timer/default/default-timer.h"

#include "audio/mixer_intern.h"

#include "engines/engine.h"

#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/surface.h"

#include "icon.h"
#include "ps2temp.h"

#ifdef __PS2_DEBUG__
#include <debug.h>
#endif

// asm("mfc0	%0, $9\n" : "=r"(tickStart));

extern void *_gp;

// Mass storage settle times (ms) -- BDM devices enumerate asynchronously.
#ifndef PS2PLUS_MASS_WAIT_MS
#  if defined(PS2PLUS_STORAGE_ILINK)
#    define PS2PLUS_MASS_WAIT_MS 10000
#  else
#    define PS2PLUS_MASS_WAIT_MS 5000
#  endif
#endif
#ifndef PS2PLUS_ILINK_SPINUP_MS
#  define PS2PLUS_ILINK_SPINUP_MS 1500	// extra stabilization after an iLink drive appears
#endif

#define TIMER_STACK_SIZE (1024 * 32)
#define SOUND_STACK_SIZE (1024 * 32)
#ifdef PS2PLUS_WATCHDOG
#define WD_STAGE(x) do { g_wdSoundStage = (x); if ((x) == 0) g_wdSound++; } while (0)
#else
#define WD_STAGE(x) do {} while (0)
#endif
#define SMP_PER_BLOCK 800	// 1/60 s of 48 kHz stereo per mixer call
#define BUS_CLOCK 147456000 // bus clock, a little less than 150 mhz
#define CLK_DIVIS 5760	// the timer IRQ handler gets called (BUS_CLOCK / 256) / CLK_DIVIS times per second (100 times)

static int g_TimerThreadSema = -1, g_SoundThreadSema = -1;
static int g_MainWaitSema = -1, g_TimerWaitSema = -1;
static volatile int32 g_MainWakeUp = 0, g_TimerWakeUp = 0;
volatile uint32 msecCount = 0;

#ifdef PS2PLUS_WATCHDOG
// ScummVM-PS2+ dev builds (DEV_CONSOLE=1): every 2 s a high-priority thread
// prints each thread's wait state and progress counters straight to SIO
// (no printf, which needs a working IOP RPC), to locate hangs.
#include <sio.h>
#include <stdarg.h>
static int g_WatchdogSema = -1;
static int g_wdTid[3] = { -1, -1, -1 }; // main, timer, sound
volatile uint32 g_wdMain = 0, g_wdTimer = 0, g_wdSound = 0, g_wdSoundStage = 0;
static uint8 g_wdStack[16 * 1024] __attribute__((aligned(64)));

static void wdPrintf(const char *fmt, ...) {
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	for (const char *p = buf; *p; p++) {
		if (*p == '\n')
			sio_putc('\r');
		sio_putc(*p);
	}
}

// --wrap=CreateSema (dev builds): remember who created each semaphore id
static void *g_semaRA[512];
extern "C" int __real_CreateSema(ee_sema_t *sema);
extern "C" int __wrap_CreateSema(ee_sema_t *sema) {
	int id = __real_CreateSema(sema);
	if (id >= 0 && id < 512) {
		g_semaRA[id] = __builtin_return_address(0);
	}
	return id;
}

// --wrap=sceSifCallRpc (dev builds): last RPC issued by each thread
static void *g_rpcRA[256];
static int g_rpcFno[256], g_rpcMode[256];
static void *g_rpcCd[256];
extern "C" int __real_sceSifCallRpc(SifRpcClientData_t *cd, int rpc_number, int mode, void *sendbuf, int ssize, void *recvbuf, int rsize, SifRpcEndFunc_t end_function, void *end_param);
extern "C" int __wrap_sceSifCallRpc(SifRpcClientData_t *cd, int rpc_number, int mode, void *sendbuf, int ssize, void *recvbuf, int rsize, SifRpcEndFunc_t end_function, void *end_param) {
	int tid = GetThreadId();
	if (tid >= 0 && tid < 256) {
		g_rpcRA[tid] = __builtin_return_address(0);
		g_rpcFno[tid] = rpc_number;
		g_rpcCd[tid] = cd;
		g_rpcMode[tid] = mode;
	}
	return __real_sceSifCallRpc(cd, rpc_number, mode, sendbuf, ssize, recvbuf, rsize, end_function, end_param);
}

#ifdef PS2PLUS_PROFILE
static void profPrintAndLog(const char *fmt, ...);
#endif

static void watchdogThread(void *) {
	static const char *names[3] = { "main", "timer", "sound" };
	for (;;) {
		WaitSema(g_WatchdogSema);
		wdPrintf("WD t=%u main=%u timer=%u sound=%u stage=%u |", msecCount, g_wdMain, g_wdTimer, g_wdSound, g_wdSoundStage);
		for (int i = 0; i < 3; i++) {
			ee_thread_status_t st;
			if (g_wdTid[i] >= 0 && ReferThreadStatus(g_wdTid[i], &st) >= 0)
				wdPrintf(" %s:st=%d wt=%u wid=%u pr=%d ra=%p", names[i], st.status, st.waitType, st.waitId, st.current_priority,
				         (st.waitType == 2 && st.waitId < 512) ? g_semaRA[st.waitId] : NULL);
			if (g_wdTid[i] >= 0 && g_wdTid[i] < 256 && g_rpcRA[g_wdTid[i]])
				wdPrintf(" [rpc ra=%p cd=%p fno=%d mode=%d]", g_rpcRA[g_wdTid[i]], g_rpcCd[g_wdTid[i]], g_rpcFno[g_wdTid[i]], g_rpcMode[g_wdTid[i]]);
		}
		wdPrintf("\n");
#ifdef PS2PLUS_PROFILE
		ps2profReport(profPrintAndLog);
		ps2freezeCheck();
#endif
	}
}
#endif

#ifdef PS2PLUS_PROFILE
// Frame-timing profiler (ps2prof.h). Dev builds (DEV_CONSOLE=1) report from
// the watchdog thread and also print to SIO; PROFILE=1 builds have their own
// reporting thread and only log to PROF-<DEVICE>.TXT, because on a real console
// sio_putc busy-waits on the UART and would distort the timings.
#include <stdarg.h>
#include <unistd.h> // sbrk
extern AsyncFio fio;
volatile unsigned long long g_profCycles[PROF_BUCKETS];
volatile unsigned int g_profCount[PROFC_COUNTERS];
volatile int g_profInMix = 0;
volatile int g_profOpenFiles = 0, g_profMaxOpenFiles = 0;

// PROF lines are also kept in RAM and appended every 30 s (and on quit) to
// PROF-<DEVICE>.TXT next to the ELF, so they can be read after a run on a real
// console, which has no SIO output.
static char g_profLog[16 * 1024];
static int g_profLogLen = 0;
static int g_profLogSema = -1;
static uint32 g_profLastFlush = 0;
static volatile bool g_profFlushSoon = false; // ScummVMM: an EV line is waiting
static volatile int g_profConsent = 0; // ScummVMM: 0 = not answered yet, 1 = agreed, -1 = refused

static void profLogAppend(const char *line) {
	if (g_profLogSema < 0 || g_profConsent < 0)
		return;
	WaitSema(g_profLogSema);
	int n = strlen(line);
	if (g_profLogLen + n <= (int)sizeof(g_profLog)) { // full: drop until flushed
		memcpy(g_profLog + g_profLogLen, line, n);
		g_profLogLen += n;
	}
	SignalSema(g_profLogSema);
}

static void profPrintAndLog(const char *fmt, ...) {
	char buf[384];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
#ifdef PS2PLUS_WATCHDOG
	wdPrintf("%s", buf);
#endif
	profLogAppend(buf);
}

static void profLogInit(void) {
	ee_sema_t sema;
	sema.init_count = 1;
	sema.max_count = 1;
	sema.option = 0;
	g_profLogSema = CreateSema(&sema);
	profLogAppend("=== ScummVMM frame-timing log (new run) ===\n");
}

// Main thread only. Writes the buffered lines to <bootPath>PROF-<DEVICE>.TXT if the
// ELF runs from writable media.
static void profLogFlush(const char *bootPath, int dev, bool force) {
	static char out[sizeof(g_profLog)];
	if (g_profConsent <= 0) // the tester has not agreed: write nothing
		return;
	if (g_profLogSema < 0 || !(dev == USB_DEV || dev == MMCE_DEV || dev == HD_DEV || dev == HOST_DEV))
		return;
	if (!force && !g_profFlushSoon && msecCount - g_profLastFlush < 30000)
		return;
	g_profFlushSoon = false;
	g_profLastFlush = msecCount;
	WaitSema(g_profLogSema);
	int n = g_profLogLen;
	memcpy(out, g_profLog, n);
	g_profLogLen = 0;
	SignalSema(g_profLogSema);
	if (!n)
		return;
	char path[288];
	// ScummVMM: named after the build's device (PROF-USB.TXT, PROF-MMCE.TXT,
	// ...), so logs from several devices can sit side by side.
	char devName[16];
	snprintf(devName, sizeof(devName), "%s", PS2PLUS_STORAGE_NAME);
	for (char *c = devName; *c; c++)
		if (*c >= 'a' && *c <= 'z')
			*c -= 'a' - 'A';
	snprintf(path, sizeof(path), "%sPROF-%s.TXT", bootPath, devName);
	const unsigned int t0 = ps2profNow();
	int fd = fio.open(path, O_WRONLY | O_CREAT | O_APPEND);
	if (fd < 0) {
		sioprintf("PROF: cannot open %s (%d)\n", path, fd);
		return;
	}
	// ScummVMM: the MMCE driver ignores O_APPEND (each flush overwrote the
	// start of the file), so move to the end explicitly.
	fio.seek(fd, 0, SEEK_END);
	fio.write(fd, out, n);
	fio.sync(fd);
	fio.close(fd);
	ps2profNote("log: %d bytes written in %u ms", n, (ps2profNow() - t0) / 294912);
}

void ps2profSetConsent(bool agreed) {
	if (agreed) {
		g_profConsent = 1;
		// The tester log counts time from this line on.
		ps2profEvent("log: the tester agreed");
		return;
	}
	g_profConsent = -1;
	if (g_profLogSema < 0)
		return;
	WaitSema(g_profLogSema);
	memset(g_profLog, 0, sizeof(g_profLog));
	g_profLogLen = 0;
	SignalSema(g_profLogSema);
}

void ps2profEvent(const char *fmt, ...) {
	if (g_profConsent < 0)
		return;
	char buf[256];
	int n = snprintf(buf, sizeof(buf), "EV %u ", msecCount);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf + n, sizeof(buf) - n - 1, fmt, ap);
	va_end(ap);
	strcat(buf, "\n");
#ifdef PS2PLUS_WATCHDOG
	wdPrintf("%s", buf);
#endif
	ps2freezeNote(buf);
	profLogAppend(buf);
	g_profFlushSoon = true; // written at the next frame, not in 30 s
}

void ps2profNote(const char *fmt, ...) {
	if (g_profConsent <= 0)
		return;
	char buf[256];
	int n = snprintf(buf, sizeof(buf), "EV %u ", msecCount);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf + n, sizeof(buf) - n - 1, fmt, ap);
	va_end(ap);
	strcat(buf, "\n");
#ifdef PS2PLUS_WATCHDOG
	wdPrintf("%s", buf);
#endif
	profLogAppend(buf);
}

// CPU cycles -> 1/100 ms (294912 cycles per ms)
static unsigned int profMs100(unsigned long long cycles) {
	return (unsigned int)(cycles * 100 / 294912);
}

void ps2profReport(void (*print)(const char *fmt, ...)) {
	if (g_profConsent <= 0)
		return;
	static unsigned long long lastCycles[PROF_BUCKETS];
	static unsigned int lastCount[PROFC_COUNTERS];
	static unsigned int lastNow = 0;
	unsigned int now = ps2profNow();
	if (!lastNow) { // first call: just take the snapshot
		lastNow = now;
		for (int i = 0; i < PROF_BUCKETS; i++)
			lastCycles[i] = g_profCycles[i];
		for (int i = 0; i < PROFC_COUNTERS; i++)
			lastCount[i] = g_profCount[i];
		return;
	}
	unsigned long long wall = (unsigned int)(now - lastNow);
	lastNow = now;
	unsigned long long d[PROF_BUCKETS], used = 0;
	unsigned int c[PROFC_COUNTERS];
	for (int i = 0; i < PROF_BUCKETS; i++) {
		unsigned long long v = g_profCycles[i];
		d[i] = v - lastCycles[i];
		lastCycles[i] = v;
		used += d[i];
	}
	for (int i = 0; i < PROFC_COUNTERS; i++) {
		unsigned int v = g_profCount[i];
		c[i] = v - lastCount[i];
		lastCount[i] = v;
	}
	unsigned long long other = (wall > used) ? wall - used : 0;
	unsigned int wallMs = profMs100(wall) / 100;
	if (!wallMs)
		return;
#define PCT(x) (unsigned int)((x) * 100 / wall)
	// Per-frame decode time (ms/100) over the frames decoded in this window
	unsigned int perFrame = c[PROFC_FRAMES] ? profMs100(d[PROF_FRAME]) / c[PROFC_FRAMES] : 0;
	// Free EE memory: never-used space between the heap top and the end of
	// the heap area, plus free blocks inside the heap (newlib rarely gives
	// memory back, so the first figure only shrinks: it is the low-water mark
	// of what the program has ever needed at once).
	struct mallinfo mi = mallinfo();
	unsigned int untouched = (unsigned int)((char *)EndOfHeap() - (char *)sbrk(0));
	unsigned int freeKB = (untouched + (unsigned int)mi.fordblks) / 1024;
	static unsigned int minFreeKB = 0xFFFFFFFF;
	if (freeKB < minFreeKB)
		minFreeKB = freeKB;
	// Console temperature, read every 30 s (it changes slowly) and repeated
	// on the lines in between; left out on consoles without the sensor.
	static int tempTenths = PS2SYSINFO_NO_TEMP;
	static unsigned int tempAgeMs = 30000;
	tempAgeMs += wallMs;
	if (tempAgeMs >= 30000) {
		tempAgeMs = 0;
		tempTenths = ps2sysinfoTemperature();
	}
	char tempStr[24] = "";
	if (tempTenths != PS2SYSINFO_NO_TEMP) {
		int a = tempTenths < 0 ? -tempTenths : tempTenths;
		snprintf(tempStr, sizeof(tempStr), " | temp %s%d.%dC", tempTenths < 0 ? "-" : "", a / 10, a % 10);
	}
	print("PROF %ums: shown=%u (%u.%u fps) skipped=%u decoded=%u (%u.%02u ms each) updates=%u"
	      " | frame %u%% read %u%% (%u KB in %u reads, %u KB/s) update %u%% idle %u%% mix %u%% other %u%%"
	      " | mem free %u KB (min %u, never used %u) files %d (max %d) | input %u%s\n",
	      wallMs, c[PROFC_SHOWN], c[PROFC_SHOWN] * 1000 / wallMs, (c[PROFC_SHOWN] * 10000 / wallMs) % 10,
	      c[PROFC_SKIPPED], c[PROFC_FRAMES], perFrame / 100, perFrame % 100, c[PROFC_UPDATES],
	      PCT(d[PROF_FRAME]), PCT(d[PROF_READ]), c[PROFC_READBYTES] / 1024, c[PROFC_READS],
	      (unsigned int)((unsigned long long)c[PROFC_READBYTES] * 1000 / 1024 / wallMs),
	      PCT(d[PROF_UPDATE]), PCT(d[PROF_IDLE]), PCT(d[PROF_MIX]), PCT(other),
	      freeKB, minFreeKB, untouched / 1024, g_profOpenFiles, g_profMaxOpenFiles, c[PROFC_INPUT], tempStr);
#undef PCT
}
#ifndef PS2PLUS_WATCHDOG
static int g_profSema = -1;
static uint8 g_profStack[8 * 1024] __attribute__((aligned(64)));

static void profThread(void *) {
	for (;;) {
		WaitSema(g_profSema);
		ps2profReport(profPrintAndLog);
		ps2freezeCheck();
	}
}
#endif
#endif

#ifdef PS2PLUS_POISON_HEAP
// POISON_HEAP=1 (testing only): new heap blocks get junk instead of the
// zeroes PCSX2 leaves in RAM, as on a real console. calloc() is not wrapped.
#include <malloc.h>
extern "C" void *__real_malloc(size_t size);
extern "C" void *__real_memalign(size_t align, size_t size);
static void poisonFill(void *p, size_t size) {
	static uint32 seed = 0x2545F491;
	uint8 *b = (uint8 *)p;
	size_t i = 0;
	for (; ((uintptr_t)(b + i) & 3) && i < size; i++)
		b[i] = 0xA5;
	for (; i + 4 <= size; i += 4) { // malloc blocks are 8-aligned; fill words
		seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
		*(uint32 *)(b + i) = seed;
	}
	for (; i < size; i++)
		b[i] = 0x5A;
}
extern "C" void *__wrap_malloc(size_t size) {
	void *p = __real_malloc(size);
	if (p)
		poisonFill(p, size);
	return p;
}
extern "C" void *__wrap_memalign(size_t align, size_t size) {
	void *p = __real_memalign(align, size);
	if (p)
		poisonFill(p, size);
	return p;
}
#endif

OSystem_PS2 *g_systemPs2;

#define FOREVER 2147483647

// ScummVM-PS2+: was "extern const BdfFont g_sysfont", but g_sysfont is a
// pointer (DEFINE_FONT), so msgPrintf() drew from garbage. Use FontMan.

PS2Device detectBootPath(const char *elfPath, char *bootPath, int bootPathSize);

extern AsyncFio fio;

#ifdef __PS2_DEBUG__
extern "C" int gdb_stub_main(int argc, char *argv[]);
extern "C" void breakpoint(void);
#endif

extern "C" int scummvm_main(int argc, char *argv[]);

extern "C" int main(int argc, char *argv[]) {
	SifInitRpc(0);
	ee_thread_status_t thisThread;
	int tid = GetThreadId();
	ReferThreadStatus(tid, &thisThread);

	sioprintf("Thread Start Priority = %d\n", thisThread.current_priority);
	if ((thisThread.current_priority < 5) || (thisThread.current_priority > 80)) {
		/* Depending on the way ScummVM is run, we may get here with different
		   thread priorities.
		   The PS2 BIOS executes it with priority = 0, ps2link uses priority 64.
		   Don't know about NapLink, etc.
		   The priority doesn't matter too much, but we need to be at least at prio 3,
		   so we can have the timer thread run at prio 2 and the sound thread at prio 1	*/
		sioprintf("Changing thread priority\n");
		int res = ChangeThreadPriority(tid, 20);
		sioprintf("Result = %d\n", res);
	}

#ifdef __PS2_DEBUG__
	gdb_stub_main(argc, argv);
#endif

	sioprintf("Creating system\n");
	g_system = g_systemPs2 = new OSystem_PS2(argv[0]);

#ifdef DYNAMIC_MODULES
	PluginManager::instance().addPluginProvider(new PS2PluginProvider());
#endif

	g_systemPs2->init();
	sioprintf("init done. starting ScummVM.\n");
	int res = scummvm_main(argc, argv);
	sioprintf("scummvm_main terminated: %d\n", res);

	g_systemPs2->quit();

#ifdef ENABLE_PROFILING
	// make sure we can flush "gmon.out"
	fileXioSetBlockMode(FXIO_WAIT);
#endif
	// control never gets here
	return res;
}

s32 timerInterruptHandler(s32 cause) {
	T0_MODE = 0xDC2; // same value as in initialization.
	msecCount += 10;

	iSignalSema(g_SoundThreadSema);
	iSignalSema(g_TimerThreadSema);
#ifdef PS2PLUS_WATCHDOG
	if (g_WatchdogSema >= 0 && (msecCount % 2000) == 0)
		iSignalSema(g_WatchdogSema);
#elif defined(PS2PLUS_PROFILE)
	if (g_profSema >= 0 && (msecCount % 2000) == 0)
		iSignalSema(g_profSema);
#endif

	if (g_MainWakeUp) {
		g_MainWakeUp -= 10;
		if (g_MainWakeUp <= 0) {
			iSignalSema(g_MainWaitSema);
			g_MainWakeUp = 0;
		}
	}
	if (g_TimerWakeUp) {
		g_TimerWakeUp -= 10;
		if (g_TimerWakeUp <= 0) {
			iSignalSema(g_TimerWaitSema);
			g_TimerWakeUp = 0;
		}
	}
	return 0;
}

void systemTimerThread(OSystem_PS2 *system) {
	system->timerThreadCallback();
}

void systemSoundThread(OSystem_PS2 *system) {
	system->soundThreadCallback();
}

void gluePowerOffCallback(void *system) {
	((OSystem_PS2 *)system)->powerOffCallback();
}

// ScummVM-PS2+: all IOP modules of the active STORAGE= profile are embedded
// in the ELF and started once, right after the IOP reset.
void OSystem_PS2::loadDrivers(void) {
	IrxResult results[IRX_MAX_MODULES];
	int num = loadEmbeddedIrx(results, IRX_MAX_MODULES);

	for (int i = 0; i < num; i++) {
		const IrxResult &r = results[i];
		bool ok = (r.eeResult >= 0) && (r.iopResult != 1); // 1 = NO_RESIDENT_END

		if (!ok) {
			if (r.flags & IRX_OPTIONAL)
				continue;
			// no screen or timer exists yet: report on the console and halt
			sioprintf("FATAL: required IOP module %s failed (EE=%d IOP=%d)\n", r.name, r.eeResult, r.iopResult);
			SleepThread();
		}

		switch (r.purpose) {
		case MASS_DRIVER:  _usbMassLoaded = true; break;
		case MMCE_DRIVER:  _useMmce = true; break;
		case MOUSE_DRIVER: _useMouse = true; break;
		case KBD_DRIVER:   _useKbd = true; break;
		case CD_DRIVER:    _useCd = true; break;
		case HDD_DRIVER:   _useHdd = true; break;
		case NET_DRIVER:   _useNet = true; break;
		default: break;
		}
	}

	int res;
	if ((res = fileXioInit()) < 0) {
		sioprintf("FATAL: fileXioInit failed: %d\n", res);
		SleepThread();
	}

	if ((res = audsrv_init()) != 0) {
		sioprintf("FATAL: audsrv_init failed: %d\n", res);
		SleepThread();
	}
	audsrv_fmt_t fmt;
	fmt.freq = 48000;
	fmt.bits = 16;
	fmt.channels = 2;
	audsrv_set_format(&fmt);
	audsrv_set_volume(MAX_VOLUME);

	// RTC is served by the BIOS CDVD modules, no cdfs.irx needed
	sceCdInit(SCECdINoD);
	sioprintf("Reading RTC\n");
	readRtcTime();

#ifdef PS2PLUS_STORAGE_ATA
	if ((hddCheckPresent() < 0) || (hddCheckFormatted() < 0)) {
		_useHdd = false;
	} else {
		poweroffInit();
		poweroffSetCallback(gluePowerOffCallback, this);
	}
#endif

	sioprintf("Drivers: mass=%d mmce=%d cd=%d hdd=%d mouse=%d kbd=%d\n",
	          _usbMassLoaded, _useMmce, _useCd, _useHdd, _useMouse, _useKbd);
}

// BDM devices (USB/MX4SIO/iLink/ATA) are enumerated asynchronously by the IOP.
void OSystem_PS2::waitForMassStorage(void) {
	if (!_usbMassLoaded)
		return;

	uint32 waited = 0;
	int fd = -1;
	while (waited < PS2PLUS_MASS_WAIT_MS) {
		fd = fio.dopen("mass0:/");
		if (fd >= 0)
			break;
		DelayThread(100 * 1000);
		waited += 100;
	}
	if (fd >= 0) {
		fio.dclose(fd);
#ifdef PS2PLUS_STORAGE_ILINK
		DelayThread(PS2PLUS_ILINK_SPINUP_MS * 1000);
#endif
		sioprintf("mass0: mounted after %u ms\n", waited);
	} else {
		sioprintf("mass0: not available after %u ms\n", waited);
	}
}

OSystem_PS2::OSystem_PS2(const char *elfPath) {
	strncpy(_exitElf, PS2PLUS_EXIT_ELF, sizeof(_exitElf) - 1);
	_exitElf[sizeof(_exitElf) - 1] = '\0';
	_soundStack = _timerStack = NULL;
	_printY = 0;
	_msgClearTime = 0;
	_systemQuit = false;
	_modeChanged = false;
	_screenChangeCount = 0;
#ifdef USE_RGB_COLOR
	_rgbCursor = false;
	_cursorPaletteWanted = false;
#endif
	_mouseVisible = false;
	_screen = NULL;
	_graphicsMode = FILTER_MODE_SMOOTH;
	_input = NULL;
	_configFile = NULL;

	// _screen = new Gs2dScreen(320, 200, TV_DONT_CARE); // moved to ::initSize

	sioprintf("Initializing system...\n");

	// _screen->wantAnim(true);

	_bootPath = (char *)memalign(64, 256);
	_bootDevice = detectBootPath(elfPath, _bootPath, 256);

	_usbMassLoaded = _useMouse = _useKbd = _useCd = _useHdd = _useNet = _useMmce = false;

	resetIop();
	loadDrivers();

	fileXioSetBlockMode(FXIO_NOWAIT);
	initMutexes();
	waitForMassStorage();
}

void OSystem_PS2::init(void) {
	sioprintf("Timer...\n");
	_timerManager = new DefaultTimerManager();
	_scummMixer = new Audio::MixerImpl(this, 48000);
	_scummMixer->setReady(true);

	initTimer();

	sioprintf("Starting SavefileManager\n");
	_savefileManager = new Ps2SaveFileManager(this, _screen);

	prepMC();
	makeConfigPath();

	// _screen->wantAnim(false);
	// fillScreen(0);
}

void OSystem_PS2::config(void) {
#ifdef PS2PLUS_STORAGE_ATA
	if (_useHdd) {
		if (ConfMan.hasKey("hdd_part", "PlayStation2")) {
			const char *hdd = ConfMan.get("hdd_part", "PlayStation2").c_str();

			if (!strcmp(hdd, "0") || !strcmp(hdd, "no") || !strcmp(hdd, "disable"))
				_useHdd = false;
			else
				hddMount(hdd);
		} else { // assume partition is +ScummVM
			hddMount("ScummVM");
		}
	}
#endif

	sioprintf("Initializing ps2Input\n");
	_input = new Ps2Input(this, _useMouse, _useKbd);
}

OSystem_PS2::~OSystem_PS2(void) {
	free(_bootPath);
	free(_configFile);
}

void OSystem_PS2::initTimer(void) {
	// first setup the two threads that get activated by the timer:
	// the timerthread and the soundthread
	ee_sema_t threadSema;
	threadSema.init_count = 0;
	threadSema.max_count = 255;
	g_TimerThreadSema = CreateSema(&threadSema);
	g_SoundThreadSema = CreateSema(&threadSema);
	assert((g_TimerThreadSema >= 0) && (g_SoundThreadSema >= 0));
	ee_thread_t timerThread, soundThread;
	ee_thread_status_t thisThread;
	ReferThreadStatus(GetThreadId(), &thisThread);

	_timerStack = (uint8 *)memalign(64, TIMER_STACK_SIZE);
	_soundStack = (uint8 *)memalign(64, SOUND_STACK_SIZE);

	// gprof doesn't cope with higher thread priority too well
	#ifdef ENABLE_PROFILING
	timerThread.initial_priority = thisThread.current_priority;
	#else
	// give timer thread a higher priority than main thread
	timerThread.initial_priority = thisThread.current_priority - 1;
	#endif
	timerThread.stack            = _timerStack;
	timerThread.stack_size       = TIMER_STACK_SIZE;
	timerThread.func             = (void *)systemTimerThread;
	timerThread.gp_reg           = &_gp;
	timerThread.option           = 0;

	// gprof doesn't cope with higher thread priority too well
	#ifdef ENABLE_PROFILING
	soundThread.initial_priority = thisThread.current_priority;
	#else
	// soundthread's priority is higher than main- and timerthread
	soundThread.initial_priority = thisThread.current_priority - 2;
	#endif
	soundThread.stack            = _soundStack;
	soundThread.stack_size       = SOUND_STACK_SIZE;
	soundThread.func             = (void *)systemSoundThread;
	soundThread.gp_reg           = &_gp;
	soundThread.option           = 0;

	_timerTid = CreateThread(&timerThread);
	_soundTid = CreateThread(&soundThread);

	assert((_timerTid >= 0) && (_soundTid >= 0));

	StartThread(_timerTid, this);
	StartThread(_soundTid, this);

#ifdef PS2PLUS_WATCHDOG
	{
		ee_sema_t wdSema;
		wdSema.init_count = 0;
		wdSema.max_count = 1;
		wdSema.option = 0;
		g_WatchdogSema = CreateSema(&wdSema);
		ee_thread_t wd;
		memset(&wd, 0, sizeof(wd));
		wd.initial_priority = thisThread.current_priority - 10;
		wd.stack = g_wdStack;
		wd.stack_size = sizeof(g_wdStack);
		wd.func = (void *)watchdogThread;
		wd.gp_reg = &_gp;
		g_wdTid[0] = GetThreadId();
		g_wdTid[1] = _timerTid;
		g_wdTid[2] = _soundTid;
#ifdef PS2PLUS_PROFILE
		profLogInit();
#endif
		int wdTid = CreateThread(&wd);
		StartThread(wdTid, NULL);
		sioprintf("watchdog on: semas sound=%d timer=%d mainWait=%d timerWait=%d\n",
		          g_SoundThreadSema, g_TimerThreadSema, g_MainWaitSema, g_TimerWaitSema);
	}
#elif defined(PS2PLUS_PROFILE)
	{
		profLogInit();
		ee_sema_t sema;
		sema.init_count = 0;
		sema.max_count = 1;
		sema.option = 0;
		g_profSema = CreateSema(&sema);
		ee_thread_t pt;
		memset(&pt, 0, sizeof(pt));
		pt.initial_priority = thisThread.current_priority - 10;
		pt.stack = g_profStack;
		pt.stack_size = sizeof(g_profStack);
		pt.func = (void *)profThread;
		pt.gp_reg = &_gp;
		StartThread(CreateThread(&pt), NULL);
	}
#endif

#ifdef PS2PLUS_PROFILE
	ps2freezeStart(GetThreadId());
#endif

	// these semaphores are used for OSystem::delayMillis()
	threadSema.init_count = 0;
	threadSema.max_count = 1;
	g_MainWaitSema = CreateSema(&threadSema);
	g_TimerWaitSema = CreateSema(&threadSema);
	assert((g_MainWaitSema >= 0) && (g_TimerWaitSema >= 0));

	// threads done, start the interrupt handler
	_intrId = AddIntcHandler( INT_TIMER0, timerInterruptHandler, 0); // 0=first handler
	assert(_intrId >= 0);
	EnableIntc(INT_TIMER0);
	T0_HOLD = 0;
	T0_COUNT = 0;
	T0_COMP = CLK_DIVIS; // (BUS_CLOCK / 256) / CLK_DIVIS = 100
	T0_MODE = TIMER_MODE( 2, 0, 0, 0, 1, 1, 1, 0, 1, 1);
}

void OSystem_PS2::timerThreadCallback(void) {
	while (!_systemQuit) {
		WaitSema(g_TimerThreadSema);
		((DefaultTimerManager *)_timerManager)->handler();
		if (_input)
			_input->samplePad(); // ScummVM-PS2+: catch quick pad taps
#ifdef PS2PLUS_WATCHDOG
		g_wdTimer++;
#endif
	}
	ExitThread();
}

void OSystem_PS2::soundThreadCallback(void) {
	// The mixer produces interleaved signed 16-bit stereo, which is exactly
	// what audsrv consumes, so no L/R demux is needed any more.
	const int blockBytes = SMP_PER_BLOCK * 2 * sizeof(int16);
	int16 *soundBuf = (int16 *)memalign(64, blockBytes);

	while (!_systemQuit) {
		WaitSema(g_SoundThreadSema);

		// keep the IOP ring buffer topped up without ever blocking
		WD_STAGE(1);
		while (!_systemQuit && audsrv_available() >= blockBytes) {
			WD_STAGE(2);
#ifdef PS2PLUS_PROFILE
			g_profInMix = 1;
			unsigned int profT0 = ps2profNow();
#endif
			_scummMixer->mixCallback((byte *)soundBuf, blockBytes);
#ifdef PS2PLUS_PROFILE
			g_profCycles[PROF_MIX] += (unsigned int)(ps2profNow() - profT0);
			g_profInMix = 0;
#endif
			WD_STAGE(3);
			audsrv_play_audio((const char *)soundBuf, blockBytes);
			WD_STAGE(1);
		}
		WD_STAGE(0);
	}
	free(soundBuf);
	ExitThread();
}

bool OSystem_PS2::mcPresent(void) {
	int fd = fio.dopen("mc0:/");

	if (fd >= 0) {
		fio.dclose(fd);
		return true;
	}

	return false;
}

bool OSystem_PS2::cdPresent(void) {
	return _useCd;
}

bool OSystem_PS2::hddPresent(void) {
	return _useHdd;
}

bool OSystem_PS2::mmcePresent(void) {
	if (_useMmce) {
		int fd = fio.dopen("mmce0:/");

		if (fd >= 0) {
			fio.dclose(fd);
			return true;
		}
	}

	return false;
}

bool OSystem_PS2::usbMassPresent(void) {
	if (_usbMassLoaded) {
		int fd = fio.dopen("mass0:/");

		if (fd >= 0) {
			fio.dclose(fd);
			return true;
		}
	}

	return false;
}

bool OSystem_PS2::netPresent(void) {
	if (_useNet) 
		return true;

	return false;
}

bool OSystem_PS2::hddMount(const char *partition) {
	char name[64] = "hdd0:+ScummVM";

	if (partition)
		strcpy(name+6, partition);

	if (fio.mount("pfs0:", name, 0) >= 0) {
		dbg_printf("Successfully mounted (%s)!\n", name);
		return true;
	}
	else {
		dbg_printf("Failed to mount (%s).\n", name);
		_useHdd = false;
		return false;
	}
}

void OSystem_PS2::initSize(uint width, uint height, const Graphics::PixelFormat *format) {
	dbg_printf("initializing new size: (%d/%d)...", width, height);

	/* ugly hack: we know we can parse ScummVM.ini now */
	if (!_screenChangeCount) { // first round
		config();
		_screen = new Gs2dScreen(width, height);
		_screen->setFilterMode(_graphicsMode);
		fillScreen(0);
	}

#ifdef USE_RGB_COLOR
	// Only the GS-native 16-bit format is offered (getSupportedFormats), so
	// any 2-byte request is treated as that one.
	if (format && format->bytesPerPixel == 2 && *format != _screen->getOverlayFormat())
		dbg_printf("initSize: unsupported 16-bit format requested, colours will be wrong\n");
	_screen->newScreenSize(width, height, (format && format->bytesPerPixel != 1) ? format->bytesPerPixel : 1);
#else
	_screen->newScreenSize(width, height);
#endif
	_screen->setMouseXy(width / 2, height / 2);
	_input->newRange(0, 0, width - 1, height - 1);
	_input->warpTo(width / 2, height / 2);

	_oldMouseX = width / 2;
	_oldMouseY = height / 2;

	_modeChanged = true;
	_screenChangeCount++;
	dbg_printf("done\n");
}

#ifdef USE_RGB_COLOR
Graphics::PixelFormat OSystem_PS2::getScreenFormat() const {
	if (!_screen)
		return Graphics::PixelFormat::createFormatCLUT8();
	return _screen->getScreenFormat();
}

Common::List<Graphics::PixelFormat> OSystem_PS2::getSupportedFormats() const {
	Common::List<Graphics::PixelFormat> list;
	// GS PSMCT16: R in bits 0-4, G 5-9, B 10-14 (what the overlay uses).
	list.push_back(Graphics::PixelFormat(2, 5, 5, 5, 0, 0, 5, 10, 0));
	// ScummVMM: PSMCT32, for engines that ask for it (Riven). It takes twice the
	// memory, so it is not the first choice.
	list.push_back(Graphics::PixelFormat(4, 8, 8, 8, 0, 0, 8, 16, 0));
	list.push_back(Graphics::PixelFormat::createFormatCLUT8());
	return list;
}

void OSystem_PS2::setRgbCursor(const uint16 *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor, const Graphics::PixelFormat &format) {
	// Index 255 is the transparent colour; up to 255 cursor colours are kept
	// exactly, any beyond that use the nearest one already in the palette.
	byte pal[256 * 3];
	uint numCols = 0;
	byte *idx = (byte *)malloc(w * h);
	if (!idx)
		return;
	memset(pal, 0, sizeof(pal));
	for (uint i = 0; i < w * h; i++) {
		if (buf[i] == (uint16)keycolor) {
			idx[i] = 255;
			continue;
		}
		uint8 r, g, b;
		format.colorToRGB(buf[i], r, g, b);
		uint best = 0, bestDist = 0xFFFFFFFF;
		uint c;
		for (c = 0; c < numCols; c++) {
			const byte *p = pal + c * 3;
			uint dist = ABS(p[0] - r) + ABS(p[1] - g) + ABS(p[2] - b);
			if (dist < bestDist) {
				bestDist = dist;
				best = c;
				if (!dist)
					break;
			}
		}
		if (bestDist && numCols < 255) {
			best = numCols++;
			pal[best * 3 + 0] = r;
			pal[best * 3 + 1] = g;
			pal[best * 3 + 2] = b;
		}
		idx[i] = (byte)best;
	}
	_screen->setCursorPalette(pal, 0, 256);
	_screen->enableCursorPalette(true);
	_screen->setMouseOverlay(idx, w, h, hotspotX, hotspotY, 255);
	free(idx);
	_rgbCursor = true;
}
#endif

void OSystem_PS2::setPalette(const byte *colors, uint start, uint num) {
	_screen->setPalette(colors, (uint8)start, (uint16)num);
}

void OSystem_PS2::setCursorPalette(const byte *colors, uint start, uint num) {
	_screen->setCursorPalette(colors, (uint8)start, (uint16)num);
}

void OSystem_PS2::grabPalette(byte *colors, uint start, uint num) {
	_screen->grabPalette(colors, (uint8)start, (uint16)num);
}

void OSystem_PS2::copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) {
	_screen->copyScreenRect((const uint8 *)buf, pitch, x, y, w, h);
}

void OSystem_PS2::updateScreen(void) {
#ifdef PS2PLUS_WATCHDOG
	g_wdMain++;
#endif
#ifdef PS2PLUS_PROFILE
	PS2PROF_BEAT();
	profLogFlush(_bootPath, _bootDevice, false); // outside the timed scope
#endif
	PS2PROF_SCOPE(PROF_UPDATE);
	PS2PROF_COUNT(PROFC_UPDATES, 1);
	if (_msgClearTime && (_msgClearTime < getMillis())) {
		if (_input && _input->isOskVisible())
			_input->redrawOsk(); // ScummVM-PS2+: keep the on-screen keyboard
		else
			_screen->clearPrintfOverlay();
		_msgClearTime = 0;
	}
	_screen->updateScreen();
}

void OSystem_PS2::displayMessageOnOSD(const char *msg) {
	/* TODO : check */
	dbg_printf("displayMessageOnOSD: %s\n", msg);
}

uint32 OSystem_PS2::getMillis(bool skipRecord) {
	return msecCount;
}

void OSystem_PS2::delayMillis(uint msecs) {
	if (msecs == 0)
		return;

	int tid = GetThreadId();
	if (tid == _soundTid) {
		dbg_printf("ERROR: delayMillis() from sound thread!\n");
		return;
	}

	if (tid == _timerTid) {
		g_TimerWakeUp = (int32)msecs;
		WaitSema(g_TimerWaitSema);
	} else {
#ifdef PS2PLUS_PROFILE
		PS2PROF_BEAT();
		profLogFlush(_bootPath, _bootDevice, false); // the launcher may not redraw for a while
#endif
		PS2PROF_SCOPE(PROF_IDLE);
		g_MainWakeUp = (int32)msecs;
		WaitSema(g_MainWaitSema);
	}
}

Audio::Mixer *OSystem_PS2::getMixer() {
	return _scummMixer;
}

FilesystemFactory *OSystem_PS2::getFilesystemFactory() {
	return &Ps2FilesystemFactory::instance();
}

void OSystem_PS2::setShakePos(int shakeOffset) {
	_screen->setShakePos(shakeOffset);
}

bool OSystem_PS2::showMouse(bool visible) {
	bool retVal = _mouseVisible;
	_screen->showMouse(visible);
	_mouseVisible = visible;
	return retVal;
}

void OSystem_PS2::warpMouse(int x, int y) {
	_input->warpTo((uint16)x, (uint16)y);
	_screen->setMouseXy(x, y);
}

void OSystem_PS2::setMouseCursor(const void *buf, uint w, uint h, int hotspot_x, int hotspot_y, uint32 keycolor, bool dontScale, const Graphics::PixelFormat *format) {
#ifdef USE_RGB_COLOR
	if (format && format->bytesPerPixel == 2) {
		setRgbCursor((const uint16 *)buf, w, h, hotspot_x, hotspot_y, keycolor, *format);
		return;
	}
	if (_rgbCursor) { // back to an 8-bit cursor: restore the engine's choice
		_rgbCursor = false;
		_screen->enableCursorPalette(_cursorPaletteWanted);
	}
#endif
	_screen->setMouseOverlay((const byte *)buf, w, h, hotspot_x, hotspot_y, keycolor);
}

void OSystem_PS2::showOverlay(void) {
	_screen->showOverlay();
}

void OSystem_PS2::hideOverlay(void) {
	_screen->hideOverlay();
}

void OSystem_PS2::clearOverlay(void) {
	_screen->clearOverlay();
}

void OSystem_PS2::grabOverlay(void *buf, int pitch) {
	_screen->grabOverlay((byte *)buf, (uint16)pitch);
}

void OSystem_PS2::copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) {
	_screen->copyOverlayRect((const byte *)buf, (uint16)pitch, (uint16)x, (uint16)y, (uint16)w, (uint16)h);
}

Graphics::PixelFormat OSystem_PS2::getOverlayFormat(void) const {
	return _screen->getOverlayFormat();
}


int16 OSystem_PS2::getOverlayWidth(void) {
	return _screen->getOverlayWidth();
}

int16 OSystem_PS2::getOverlayHeight(void) {
	return _screen->getOverlayHeight();
}

Graphics::Surface *OSystem_PS2::lockScreen(void) {
	return _screen->lockScreen();
}

void OSystem_PS2::unlockScreen(void) {
	_screen->unlockScreen();
}

// ScummVMM: the "Graphics mode" option picks how the game picture is enlarged
// to the TV resolution. The GS does the work (Gs2dScreen::drawGameScreen).
// The TV mode itself is gfx_mode in the [PlayStation2] section.
const OSystem::GraphicsMode OSystem_PS2::_graphicsModes[] = {
	{ "smooth", "Smooth", FILTER_MODE_SMOOTH },
	{ "sharp",  "Sharp",  FILTER_MODE_SHARP },
	{ NULL, NULL, 0 }
};

const OSystem::GraphicsMode *OSystem_PS2::getSupportedGraphicsModes(void) const {
	return _graphicsModes;
}

bool OSystem_PS2::setGraphicsMode(int mode) {
	if (mode < FILTER_MODE_SMOOTH || mode > FILTER_MODE_SHARP)
		return false;
	if (mode != _graphicsMode)
		PS2PROF_EVENT("filter: %s", _graphicsModes[mode].name);
	_graphicsMode = mode;
	if (_screen) // else initSize() passes it on
		_screen->setFilterMode(mode);
	return true;
}

int OSystem_PS2::getGraphicsMode(void) const {
	return _graphicsMode;
}

int OSystem_PS2::getDefaultGraphicsMode(void) const {
	return FILTER_MODE_SMOOTH;
}

// ScummVM-PS2+: the on-screen keyboard is the virtual keyboard ScummVM and
// the engines ask for when text entry starts and ends.
bool OSystem_PS2::hasFeature(Feature f) {
	return f == kFeatureVirtualKeyboard || f == kFeatureCursorPalette;
}

void OSystem_PS2::setFeatureState(Feature f, bool enable) {
#ifdef PS2PLUS_WATCHDOG
	if (f == kFeatureVirtualKeyboard)
		sioprintf("setFeatureState(virtual keyboard, %d)\n", enable);
#endif
	if (f == kFeatureVirtualKeyboard && _input)
		_input->setOskVisible(enable);
#ifdef USE_RGB_COLOR
	if (f == kFeatureCursorPalette)
		_cursorPaletteWanted = enable;
	if (f == kFeatureCursorPalette && _rgbCursor)
		return; // a 16-bit cursor is showing; applied when an 8-bit one returns
#endif
	if (f == kFeatureCursorPalette && _screen)
		_screen->enableCursorPalette(enable);
}

bool OSystem_PS2::getFeatureState(Feature f) {
	if (f == kFeatureVirtualKeyboard)
		return _input && _input->isOskVisible();
	if (f == kFeatureCursorPalette)
		return _screen && _screen->isCursorPaletteEnabled();
	return false;
}

bool OSystem_PS2::pollEvent(Common::Event &event) {
	bool res;

	if (_modeChanged) {
		_modeChanged = false;
		event.type = Common::EVENT_SCREEN_CHANGED;
		return true;
	}

#ifdef PS2PLUS_WATCHDOG
	// dev builds: dev_autoquit=<seconds> in ScummVM.ini posts a quit event,
	// to test the exit path headless
	if (ConfMan.hasKey("dev_autoquit") && getMillis() > (uint32)ConfMan.getInt("dev_autoquit") * 1000) {
		static bool sent = false;
		if (!sent) {
			sent = true;
			sioprintf("dev_autoquit: posting EVENT_QUIT\n");
			event.type = Common::EVENT_QUIT;
			return true;
		}
	}
#endif

#ifdef PS2PLUS_WATCHDOG
	// dev builds: dev_osk_open=<seconds> opens the on-screen keyboard
	if (ConfMan.hasKey("dev_osk_open") && getMillis() > (uint32)ConfMan.getInt("dev_osk_open") * 1000) {
		static bool opened = false;
		if (!opened) {
			opened = true;
			sioprintf("dev_osk_open: opening on-screen keyboard\n");
			_input->setOskVisible(true);
		}
	}
#endif

	res = _input->pollEvent(&event);

#ifdef PS2PLUS_WATCHDOG
	if (res && (event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP))
		sioprintf("key %s kc=%d ascii=%d flags=%d\n", event.type == Common::EVENT_KEYDOWN ? "down" : "up",
			event.kbd.keycode, event.kbd.ascii, event.kbd.flags);
#endif

	if (res && (event.type == Common::EVENT_MOUSEMOVE))
		_screen->setMouseXy(event.mouse.x, event.mouse.y);
	return res;
}

int16 OSystem_PS2::getHeight(void) {
	return _screen->getHeight();
}

int16 OSystem_PS2::getWidth(void) {
	return _screen->getWidth();
}

void OSystem_PS2::msgPrintf(int millis, const char *format, ...) {
	va_list ap;
	char resStr[1024];
	memset(resStr, 0, 1024);

	va_start(ap, format);
	vsnprintf(resStr, 1023, format, ap);
	va_end(ap);

	if (!_screen) { // called during early boot, before initSize()
		sioprintf("%s\n", resStr);
		return;
	}
	if (_input && _input->isOskVisible()) { // ScummVM-PS2+: keyboard owns the layer
		sioprintf("%s\n", resStr);
		return;
	}

	uint16 posY = 2;
	int maxWidth = 0;

	const Graphics::Font &font = *FontMan.getFontByUsage(Graphics::FontManager::kGUIFont);
	Graphics::Surface surf;
	surf.create(300, 200, Graphics::PixelFormat::createFormatCLUT8());

	char *lnSta = resStr;
	while (*lnSta && (posY < 180)) {
		char *lnEnd = lnSta;
		while ((*lnEnd) && (*lnEnd != '\n'))
			lnEnd++;
		*lnEnd = '\0';

		Common::String str(lnSta);
		int width = font.getStringWidth(str);
		if (width > maxWidth)
			maxWidth = width;
		int posX = (300 - width) / 2;
		font.drawString(&surf, str, posX, posY, 300 - posX, 1);
		posY += 14;

		lnSta = lnEnd + 1;
	}

	uint8 *scrBuf = (uint8 *)memalign(64, 320 * 200);
	memset(scrBuf, 4, 320 * 200);

	uint8 *dstPos = scrBuf + ((200 - posY) >> 1) * 320 + (320 - maxWidth) / 2;
	for (int y = 0; y < posY; y++) {
		uint8 *srcPos = (uint8 *)surf.getBasePtr((300 - maxWidth) / 2, y);
		for (int x = 0; x < maxWidth; x++)
			dstPos[x] = srcPos[x] + 5;
		dstPos += 320;
	}
	surf.free();
	_screen->copyPrintfOverlay(scrBuf);
	free(scrBuf);
	_msgClearTime = millis + getMillis();
}

void OSystem_PS2::powerOffCallback(void) {
	sioprintf("powerOffCallback\n");
	// _savefileManager->quit(); // romeo
	if (_useHdd) {
		sioprintf("umount\n");
		fio.umount("pfs0:");
	}
	sioprintf("fxio\n");
	// enable blocking FXIO so libhdd will correctly close drive, etc.
	fileXioSetBlockMode(FXIO_WAIT);
	sioprintf("done\n");
}

// ScummVM-PS2+: called by scummvm_main() once the config is loaded. Cache
// exit_elf here, because scummvm_main() destroys ConfMan before it returns
// and quit() runs.
// ScummVMM: a ScummVM.ini copied from one device to another (USB to MMCE,
// say) keeps the old device in each game's path ("mass:/ra2/"), which the
// new build has no driver for, so the game would not start ("Path not a
// directory"). If a path's device is missing and the same folder exists on
// the boot device, use that. Saved with the next config write.
static void remapGamePathsToBootDevice(const char *bootPath) {
	const char *bootColon = strchr(bootPath, ':');
	if (!bootColon)
		return;
	const Common::String bootDev(bootPath, bootColon + 1);
	for (Common::ConfigManager::DomainMap::iterator i = ConfMan.beginGameDomains(); i != ConfMan.endGameDomains(); ++i) {
		Common::ConfigManager::Domain &dom = i->_value;
		if (!dom.contains("path"))
			continue;
		const Common::String path = dom.getVal("path");
		const char *colon = strchr(path.c_str(), ':');
		if (!colon || path.hasPrefix(bootDev))
			continue;
		if (Common::FSNode(path).isDirectory())
			continue;
		const Common::String moved = bootDev + Common::String(colon + 1);
		if (Common::FSNode(moved).isDirectory()) {
			sioprintf("Game %s: path %s -> %s\n", i->_key.c_str(), path.c_str(), moved.c_str());
			PS2PROF_EVENT("game %s: path %s -> %s", i->_key.c_str(), path.c_str(), moved.c_str());
			dom.setVal("path", moved);
		}
	}
}

void OSystem_PS2::initBackend() {
	PS2PROF_EVENT("boot path %s", _bootPath); // ScummVMM
	remapGamePathsToBootDevice(_bootPath);
	Common::String want = ConfMan.hasKey("exit_elf") ? ConfMan.get("exit_elf") : Common::String(PS2PLUS_EXIT_ELF);
	strncpy(_exitElf, want.c_str(), sizeof(_exitElf) - 1);
	_exitElf[sizeof(_exitElf) - 1] = '\0';
	EventsBaseBackend::initBackend();
}

void OSystem_PS2::engineInit() {
#ifdef PS2PLUS_PROFILE
	ps2sysinfoLogGame();
#endif
}

void OSystem_PS2::engineDone() {
	PS2PROF_EVENT("game ended"); // ScummVMM: closes the game's time in the tester log
}

void OSystem_PS2::quit(void) {
	dbg_printf("OSystem_PS2::quit called\n");
#ifdef PS2PLUS_PROFILE
	ps2freezeStop();
	profLogFlush(_bootPath, _bootDevice, true);
#endif
	if (_bootDevice == HOST_DEV) {
		dbg_printf("OSystem_PS2::quit (HOST)\n");
		#ifndef ENABLE_PROFILING
		SleepThread();
		#endif
	} else {
		dbg_printf("OSystem_PS2::quit (bootdev=%d)\n", _bootDevice);

		// ScummVM-PS2+: choose where to exit to while our drivers are still
		// loaded. Default: mc0:/BOOT/BOOT.ELF (then mc1:), overridable with
		// EXIT_ELF= at build time or exit_elf= in ScummVM.ini. Any device
		// with a loaded driver works (mc0:, mass:, ...). Without one,
		// Exit(0) returns to the PS2 browser.
		char exitElf[128] = "";
		{
			Common::String want(_exitElf);
			Common::String cand[2];
			cand[0] = want;
			if (want.hasPrefix("mc0:"))
				cand[1] = Common::String("mc1:") + (want.c_str() + 4);
			for (int i = 0; i < 2 && !exitElf[0]; i++) {
				if (cand[i].empty())
					continue;
				int fd = fio.open(cand[i].c_str(), O_RDONLY);
				if (fd >= 0) {
					fio.close(fd);
					strncpy(exitElf, cand[i].c_str(), sizeof(exitElf) - 1);
				}
			}
			sioprintf("Exit to: %s\n", exitElf[0] ? exitElf : "PS2 browser");
		}
		if (_useHdd) {
			fio.umount("pfs0:");
		}
		//setTimerCallback(NULL, 0);
		if (_screen)
			_screen->wantAnim(false);
		_systemQuit = true;
		ee_thread_status_t statSound, statTimer;
		dbg_printf("Waiting for timer and sound thread to end\n");
		do {	// wait until both threads called ExitThread()
			ReferThreadStatus(_timerTid, &statTimer);
			ReferThreadStatus(_soundTid, &statSound);
		} while ((statSound.status != 0x10) || (statTimer.status != 0x10));
		dbg_printf("Done\n");
		DeleteThread(_timerTid);
		DeleteThread(_soundTid);
		free(_timerStack);
		free(_soundStack);
		dbg_printf("Stopping timer\n");
		DisableIntc(INT_TIMER0);
		RemoveIntcHandler(INT_TIMER0, _intrId);

		// _savefileManager->quit(); // romeo
		if (_screen) // NULL if ScummVM exited before setting a video mode
			_screen->quit();

		padEnd(); // stop pad library
		audsrv_quit();
		sceCdInit(SCECdEXIT);
		if (exitElf[0]) {
			// ps2sdk's elf-loader reads the ELF through the IOP drivers that
			// are loaded right now, then resets the IOP (loading the BIOS
			// memory card drivers) and jumps to it. The 1.7.0-style
			// LoadExecPS2() after an IOP reset left a black screen on real
			// hardware. The loader tints the screen background per stage
			// (green: loading, blue: loaded, purple: starting, magenta: failed).
			sbv_patch_disable_prefix_check();
			LoadELFFromFile(exitElf, 0, NULL);
			// only returns if the file vanished; fall through to the browser
		}

		dbg_printf("resetting iop\n");
		while (!SifIopReset("", 0))
			;
		while (!SifIopSync())
			;
		SifInitRpc(0);
		SifExitRpc();
		FlushCache(0);
		Exit(0); // back to the PS2 browser (OSDSYS)
	}
}

bool OSystem_PS2::runningFromHost(void) {
	return (_bootDevice == HOST_DEV);
}

// ScummVM-PS2+: returns true if the file at path already holds exactly
// size bytes equal to data.
static bool mcFileMatches(const char *path, const void *data, uint32 size) {
	FILE *f = ps2_fopen(path, "r");
	if (!f)
		return false;
	bool same = false;
	if ((uint32)((Ps2File *)f)->size() == size) {
		uint8 *buf = (uint8 *)memalign(64, size);
		if (buf) {
			same = (ps2_fread(buf, 1, size, f) == size) && (memcmp(buf, data, size) == 0);
			free(buf);
		}
	}
	ps2_fclose(f);
	return same;
}

static void mcWriteFile(const char *path, const void *data, uint32 size) {
	FILE *f = ps2_fopen(path, "w");
	if (f) {
		ps2_fwrite(data, 1, size, f);
		ps2_fclose(f);
	} else {
		sioprintf("prepMC: cannot write %s\n", path);
	}
}

bool OSystem_PS2::prepMC() {
	bool prep = false;

	if (!mcPresent())
		return prep;

	Common::FSNode scumDir("mc0:ScummVM/");
	if (!scumDir.exists()) {
		fio.mkdir("mc0:ScummVM");
		prep = true;
	}

	// ScummVM-PS2+: (re)write the BIOS browser icon whenever it is missing or
	// differs from the current one. This also repairs folders written by
	// earlier builds, whose icon.sys showed up as "Corrupted Data".
	uint16 *data;
	uint16 size;
	PS2Icon ico;
	mcIcon icon;

	size = ico.decompressData(&data);
	ico.setup(&icon);

	if (!mcFileMatches("mc0:ScummVM/scummvm.icn", data, size * 2)) {
		mcWriteFile("mc0:ScummVM/scummvm.icn", data, size * 2);
		sioprintf("prepMC: wrote scummvm.icn\n");
	}
	if (!mcFileMatches("mc0:ScummVM/icon.sys", &icon, sizeof(icon))) {
		mcWriteFile("mc0:ScummVM/icon.sys", &icon, sizeof(icon));
		sioprintf("prepMC: wrote icon.sys\n");
	}
	free(data);

	return prep;
}

void OSystem_PS2::makeConfigPath() {
	FILE *src, *dst;
	char path[256], *buf;
	int32 size;

	// default: memory card
	snprintf(path, sizeof(path), "mc0:ScummVM/ScummVM.ini");

	switch (_bootDevice) {
	case CD_DEV:
	{
		// read-only media: seed mc0: from the disc's ScummVM.ini once
		Common::FSNode scumIni("mc0:ScummVM/ScummVM.ini");
		if (!scumIni.exists()) {
			char cdIni[256];
			snprintf(cdIni, sizeof(cdIni), "%sScummVM.ini", _bootPath);
			src = ps2_fopen(cdIni, "r");
			if (src) {
				size = ((Ps2File *)src)->size();
				buf = (char *)memalign(64, size);
				ps2_fread(buf, size, 1, src);
				ps2_fclose(src);

				dst = ps2_fopen("mc0:ScummVM/ScummVM.ini", "w");
				if (dst) {
					ps2_fwrite(buf, size, 1, dst);
					ps2_fclose(dst);
				} else {
					snprintf(path, sizeof(path), "%s", cdIni);
				}

				free(buf);
			}
		}
	}
	break;

	case MC_DEV:
	break;

	case HD_DEV:
	case USB_DEV:
	case MMCE_DEV:
	case HOST_DEV:
		// a ScummVM.ini next to the ELF on writable media overrides mc0:
		snprintf(path, sizeof(path), "%sScummVM.ini", _bootPath);
	break;

	default:
	break;
	}

	src = ps2_fopen(path, "r");
	if (src) {
		ps2_fclose(src);
	} else if ((_bootDevice == USB_DEV || _bootDevice == HD_DEV || _bootDevice == MMCE_DEV || _bootDevice == HOST_DEV) && !mcPresent()) {
		// no usable (present + formatted) memory card: keep the config next
		// to the ELF so added games and settings persist
		snprintf(path, sizeof(path), "%sScummVM.ini", _bootPath);
	} else {
		snprintf(path, sizeof(path), "mc0:ScummVM/ScummVM.ini");
	}

	sioprintf("Config file: %s\n", path);
	_configFile = strdup(path);
}

Common::String OSystem_PS2::getDefaultConfigFileName() {
	return _configFile;
}

void OSystem_PS2::logMessage(LogMessageType::Type type, const char *message) {
	// ScummVM-PS2+: dbg_printf is compiled out in release builds, which hid
	// engine warnings/errors (e.g. why a game failed to start). Send them to
	// the SIO console, which PCSX2 shows as EE output.
	sioprintf("%s", message);
	// ScummVMM: an error ends the game, so leave the reason in PROF.TXT
	if (type == LogMessageType::kError)
		PS2PROF_EVENT("error: %s", message);
}
