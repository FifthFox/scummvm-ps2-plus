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

// ScummVM-PS2+ frame-timing profiler (dev builds: DEV_CONSOLE=1 defines
// PS2PLUS_PROFILE; PROFILE=1 turns it on in other builds). Time is measured
// with the EE's COP0 Count register, which counts CPU cycles (294.912 MHz).
// Every 2 s one "PROF" line records where the main thread spent that time;
// lines are appended to PROF-<DEVICE>.TXT next to the ELF (and printed to SIO in
// DEV_CONSOLE builds).
//
// Buckets are exclusive: a scope subtracts the audio mixing (sound thread,
// which preempts the main thread) that happened inside it, and the SMUSH
// frame scope also subtracts the file reads made inside it, so
// frame + read + update + idle + mix + other = wall time.
//
// In builds without PS2PLUS_PROFILE every macro expands to nothing.

#ifndef PS2PLUS_PS2PROF_H
#define PS2PLUS_PS2PROF_H

#ifdef PS2PLUS_PROFILE

enum {
	PROF_FRAME = 0, // SMUSH frame: parse + decode + INSANE game logic
	PROF_READ,      // Ps2File::read on the main thread (cache hits and device reads)
	PROF_UPDATE,    // OSystem::updateScreen (upload to GS, wait for vsync/DMA)
	PROF_IDLE,      // OSystem::delayMillis (the engine waiting on purpose)
	PROF_MIX,       // audio mixing in the sound thread
	PROF_BUCKETS
};

enum {
	PROFC_SHOWN = 0, // SMUSH frames put on screen
	PROFC_SKIPPED,   // SMUSH frames decoded but not shown (running late)
	PROFC_FRAMES,    // SMUSH frames decoded
	PROFC_UPDATES,   // updateScreen calls (any engine)
	PROFC_READBYTES, // bytes read from the storage device
	PROFC_READS,     // device read requests
	PROFC_INPUT,     // ScummVMM: new button presses and stick pushes (tester game time)
	PROFC_COUNTERS
};

extern volatile unsigned long long g_profCycles[PROF_BUCKETS];
extern volatile unsigned int g_profCount[PROFC_COUNTERS];
extern volatile int g_profInMix; // set while the sound thread mixes
extern volatile int g_profOpenFiles, g_profMaxOpenFiles; // Ps2File objects (each holds a read cache)

static inline unsigned int ps2profNow() {
	unsigned int c;
	__asm__ __volatile__("mfc0 %0, $9" : "=r"(c));
	return c;
}

class Ps2ProfScope {
public:
	Ps2ProfScope(int bucket, bool excludeReads = false)
		: _bucket(bucket), _excludeReads(excludeReads), _active(!g_profInMix), _t0(0), _mix0(0), _read0(0) {
		if (_active) {
			_mix0 = g_profCycles[PROF_MIX];
			_read0 = g_profCycles[PROF_READ];
			_t0 = ps2profNow();
		}
	}
	~Ps2ProfScope() {
		if (!_active)
			return;
		unsigned long long d = (unsigned int)(ps2profNow() - _t0);
		unsigned long long sub = g_profCycles[PROF_MIX] - _mix0;
		if (_excludeReads)
			sub += g_profCycles[PROF_READ] - _read0;
		g_profCycles[_bucket] += (d > sub) ? d - sub : 0;
	}
private:
	int _bucket;
	bool _excludeReads;
	bool _active;
	unsigned int _t0;
	unsigned long long _mix0, _read0;
};

#define PS2PROF_CAT2(a, b) a##b
#define PS2PROF_CAT(a, b) PS2PROF_CAT2(a, b)
#define PS2PROF_SCOPE(bucket) Ps2ProfScope PS2PROF_CAT(_ps2prof_, __LINE__)(bucket)
#define PS2PROF_SCOPE_NOREAD(bucket) Ps2ProfScope PS2PROF_CAT(_ps2prof_, __LINE__)(bucket, true)
#define PS2PROF_COUNT(counter, n) (g_profCount[counter] += (n))

// Prints one PROF line (called every 2 s).
void ps2profReport(void (*print)(const char *fmt, ...));

// Logs one "EV <ms> <text>" line (engine events: movies, card changes...).
void ps2profEvent(const char *fmt, ...);
#define PS2PROF_EVENT(...) ps2profEvent(__VA_ARGS__)

// The same, but written out with the next lines instead of at once, for use
// while a movie plays (writing to the drive would hold it up).
void ps2profNote(const char *fmt, ...);

// Crash and freeze reports on the TV (ps2freeze.cpp). The main thread counts
// up g_freezeBeat wherever it shows signs of life.
extern volatile unsigned int g_freezeBeat;
#define PS2PROF_BEAT() (g_freezeBeat++)
void ps2freezeStart(int mainTid);
void ps2freezeStop(void);
void ps2freezeCheck(void); // every 2 s, from a thread above all others
void ps2freezeNote(const char *line);
void ps2freezeTest(int kind);

// The tester's answer to the start-up notice (ps2sysinfoAskConsent). Until
// there is one, start-up lines wait in RAM and nothing is measured or written;
// "no" erases them and keeps the log off until the next start.
void ps2profSetConsent(bool agreed);

#else

#define PS2PROF_SCOPE(bucket) do {} while (0)
#define PS2PROF_SCOPE_NOREAD(bucket) do {} while (0)
#define PS2PROF_COUNT(counter, n) do {} while (0)
#define PS2PROF_EVENT(...) do {} while (0)
#define PS2PROF_BEAT() do {} while (0)

#endif

#endif
