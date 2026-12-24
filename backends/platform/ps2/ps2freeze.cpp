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

// ScummVMM: profiler builds put a report on the TV when the program crashes,
// fails an assert() or stops responding, because the log on the drive cannot be
// written any more by then. A photo of it is enough to find the place: look the
// addresses up with mips64r5900el-ps2-elf-addr2line in <BUILDDIR>/SCUMM.ELF.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include <unistd.h> // sbrk
#include "common/scummsys.h"
#include "backends/platform/ps2/ps2prof.h"

#ifdef PS2PLUS_PROFILE

#include <kernel.h>
#include <debug.h>
#include <ee_debug.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" char _ftext[], _etext[];
extern volatile uint32 msecCount;

volatile unsigned int g_freezeBeat = 0;

enum { kStuckMs = 15000, kNotes = 7, kMaxThreads = 256 };

static char s_notes[kNotes][78];
static volatile unsigned int s_noteNext = 0;
static volatile bool s_active = false, s_shown = false;
static int s_mainTid = -1;

// --wrap=WaitSema: where each thread last went to sleep
static struct {
	unsigned int ra, sp;
	int sema;
	bool waiting;
} s_wait[kMaxThreads];

extern "C" s32 __real_WaitSema(s32 sema);
extern "C" s32 __wrap_WaitSema(s32 sema) {
	const int tid = GetThreadId();
	if (tid < 0 || tid >= kMaxThreads)
		return __real_WaitSema(sema);
	s_wait[tid].ra = (unsigned int)__builtin_return_address(0);
	s_wait[tid].sp = (unsigned int)__builtin_frame_address(0);
	s_wait[tid].sema = sema;
	s_wait[tid].waiting = true;
	const s32 res = __real_WaitSema(sema);
	s_wait[tid].waiting = false;
	return res;
}

void ps2freezeNote(const char *line) {
	char *note = s_notes[s_noteNext++ % kNotes];
	strncpy(note, line, sizeof(s_notes[0]) - 1);
	char *end = strchr(note, '\n');
	if (end)
		*end = '\0';
}

static bool inText(unsigned int a) {
	return a >= (unsigned int)_ftext + 8 && a < (unsigned int)_etext && !(a & 3);
}

// Return addresses found on the stack: the callers, newest first, with the odd
// leftover from an earlier call.
static void printCallers(unsigned int sp) {
	if (sp < 0x100000 || sp >= 0x2000000 - 16 || (sp & 3))
		return;
	int n = 0;
	for (unsigned int p = sp; p < sp + 6000 && p < 0x2000000 && n < 24; p += 4) {
		const unsigned int a = *(unsigned int *)p;
		if (!inText(a))
			continue;
		const unsigned int op = *(unsigned int *)(a - 8);
		if ((op >> 26) != 3 && (op & 0xFC00003F) != 9) // jal, jalr
			continue;
		scr_printf("%08x%s", a, (++n % 8) ? " " : "\n");
	}
	scr_printf("\n");
}

static void beginReport(const char *title) {
	s_shown = true;
	s_active = false;
	ChangeThreadPriority(GetThreadId(), 1); // nothing else gets to run or draw
	init_scr();
	scr_printf("\n  ScummVMM %s\n  Please send a photo of this screen.\n\n", title);
}

static void endReport(void) {
	scr_printf("\nLast events:\n");
	for (unsigned int i = 0; i < kNotes; i++) {
		const char *note = s_notes[(s_noteNext + i) % kNotes];
		if (*note)
			scr_printf("%s\n", note);
	}
	scr_printf("\nNow %u ms. Switch the console off and on again.\n", msecCount);
	for (;;)
		;
}

// --- Crashes -----------------------------------------------------------------

static EE_RegFrame s_crash;
static uint8 s_crashStack[16 * 1024] __attribute__((aligned(64)));

extern "C" unsigned int __malloc_av_[]; // [2] is the free end of the heap ("top")
extern "C" char *__malloc_sbrk_base;

static bool readable(unsigned int p) {
	return p >= 0x100000 && p < 0x2000000 - 16 && !(p & 3);
}

static void printWords(const char *name, unsigned int p) {
	if (readable(p)) {
		const unsigned int *w = (const unsigned int *)p;
		scr_printf("%s %08x: %08x %08x %08x %08x\n", name, p, w[0], w[1], w[2], w[3]);
	}
}

// Walk the memory blocks from the start of the heap to the first damaged one.
// Reads only, and takes no lock: the crash may have happened while it was held.
static void printHeap(void) {
	const unsigned int top = __malloc_av_[2], end = (unsigned int)sbrk(0);
	scr_printf("heap: top %08x end %08x", top, end);
	unsigned int p = (((unsigned int)__malloc_sbrk_base + 15) & ~7) - 8, prev = 0;
	const char *bad = 0;
	while (p != top) {
		if (!readable(p) || p > top) {
			bad = "passes top";
			break;
		}
		const unsigned int size = ((unsigned int *)p)[1] & ~3;
		if (size < 16 || (size & 7) || size > end - p) {
			bad = "bad size";
			break;
		}
		const unsigned int next = p + size;
		if (readable(next) && !(((unsigned int *)next)[1] & 1)) { // p is free
			const unsigned int fd = ((unsigned int *)p)[2];
			if (((unsigned int *)next)[0] != size || !readable(fd) || ((unsigned int *)fd)[3] != p) {
				bad = "bad free block";
				break;
			}
		}
		prev = p;
		p = next;
	}
	if (!bad && readable(top) && top + (((unsigned int *)top)[1] & ~3) != end)
		bad = "top does not reach the end";
	scr_printf("  %s\n", bad ? bad : "blocks ok");
	if (bad) {
		printWords("before", prev);
		printWords("block ", p);
	}
}

static void showCrash(void) {
	static const char *const causes[16] = {
		"interrupt", "write to read-only memory", "bad address (read)", "bad address (write)",
		"misaligned read", "misaligned write", "bus error (code)", "bus error (data)",
		"syscall", "break", "bad instruction", "coprocessor", "overflow", "trap", "?", "?"
	};
	const int tid = GetThreadId();
	beginReport("CRASHED");
	scr_printf("%s  addr %08x  pc %08x  ra %08x\n", causes[(s_crash.cause >> 2) & 15], s_crash.badvaddr, s_crash.epc, s_crash.ra[0]);
	scr_printf("thread %d (main %d)  cause %08x  sp %08x\n", tid, s_mainTid, s_crash.cause, s_crash.sp[0]);
	scr_printf("a0 %08x a1 %08x a2 %08x a3 %08x v0 %08x\n", s_crash.a0[0], s_crash.a1[0], s_crash.a2[0], s_crash.a3[0], s_crash.v0[0]);
	scr_printf("s0 %08x s1 %08x s2 %08x s3 %08x s4 %08x\n\n", s_crash.s0[0], s_crash.s1[0], s_crash.s2[0], s_crash.s3[0], s_crash.s4[0]);
	printCallers(s_crash.sp[0]);
	printHeap();
	printWords("a2    ", s_crash.a2[0]);
	printWords("a0    ", s_crash.a0[0]);
	endReport();
}

// Runs inside the exception, where system calls are not allowed: note the
// registers and return into showCrash() instead of the code that crashed.
static int crashHandler(EE_RegFrame *frame) {
	memcpy(&s_crash, frame, sizeof(s_crash));
	frame->epc = (u32)showCrash;
	frame->sp[0] = (u32)(s_crashStack + sizeof(s_crashStack) - 64);
	return 1;
}

extern "C" void __assert_func(const char *file, int line, const char *func, const char *expr) {
	if (!s_shown) {
		beginReport("STOPPED (failed check)");
		const char *name = strrchr(file, '/');
		scr_printf("%s:%d  %s\n%s\n\n", name ? name + 1 : file, line, func ? func : "", expr);
		printCallers((unsigned int)__builtin_frame_address(0));
		endReport();
	}
	for (;;)
		SleepThread();
}

// --- Bad free() --------------------------------------------------------------

// free() of an address inside the program itself ruins the memory allocator:
// the next free() crashes. Skip it and log who asked.

extern "C" char _end[]; // of the program; the heap starts here

static void __attribute__((noinline)) logBadFree(unsigned int ptr) {
	static int count = 0;
	if (count++ >= 5)
		return;
	const unsigned int *sp = (const unsigned int *)__builtin_frame_address(0);
	const unsigned int stackEnd = (unsigned int)sp + 768;
	char line[128];
	int n = 0, len = 0;
	line[0] = '\0';
	ps2profEvent("BAD FREE of %08x skipped, thread %d (main %d)", ptr, GetThreadId(), s_mainTid);
	for (const unsigned int *p = sp; (unsigned int)p < stackEnd && readable((unsigned int)p) && n < 12; p++) {
		if (!inText(*p))
			continue;
		const unsigned int op = *(const unsigned int *)(*p - 8);
		if ((op >> 26) == 3 || (op & 0xFC00003F) == 9) {
			len += snprintf(line + len, sizeof(line) - len, " %08x", *p);
			n++;
		}
	}
	ps2profEvent("  callers:%s", line);
	const unsigned int *const frame = sp;
	sp += 36; // past the text buffer above
	for (int row = 0; row < 8; row++, sp += 8)
		ps2profEvent("  stack %08x: %08x %08x %08x %08x %08x %08x %08x %08x", (unsigned int)sp, sp[0], sp[1], sp[2], sp[3], sp[4], sp[5], sp[6], sp[7]);
	// Objects the callers were working on that hold this address, and what
	// their first pointer leads to
	unsigned int seen = 0;
	for (const unsigned int *p = frame; (unsigned int)p < stackEnd && readable((unsigned int)p); p++) {
		if (!readable(*p) || *p == seen || *p >= 0x1ff0000)
			continue;
		const unsigned int *o = (const unsigned int *)*p;
		if (o[0] != ptr && o[1] != ptr && o[2] != ptr)
			continue;
		seen = *p;
		ps2profEvent("  object %08x: %08x %08x %08x %08x %08x %08x %08x %08x", *p, o[0], o[1], o[2], o[3], o[4], o[5], o[6], o[7]);
		if (readable(o[1])) {
			const unsigned int *q = (const unsigned int *)o[1];
			ps2profEvent("    -> %08x: %08x %08x %08x %08x %08x %08x", o[1], q[-2], q[-1], q[0], q[1], q[2], q[3]);
		}
	}
}

static inline bool badFree(void *ptr) {
	return ptr && (unsigned int)ptr < (unsigned int)_end;
}

#ifndef PS2PLUS_HEAP_GUARD
extern "C" void __real__free_r(struct _reent *r, void *ptr);
extern "C" void __wrap__free_r(struct _reent *r, void *ptr) {
	if (badFree(ptr))
		logBadFree((unsigned int)ptr);
	else
		__real__free_r(r, ptr);
}
#endif

#ifdef PS2PLUS_HEAP_GUARD
// --- Heap guard (HEAP_GUARD=1, testing) --------------------------------------

#include <malloc.h>
#include <reent.h>
#include <unistd.h>

extern "C" void __malloc_lock(struct _reent *);
extern "C" void __malloc_unlock(struct _reent *);

enum { kSets = 2048, kWays = 8, kCallers = 5 };

struct HeapBlock {
	unsigned int ptr;
	unsigned int callers[kCallers]; // who allocated it, or freed it if dead
	unsigned int when;
	short tid;
	bool dead;
};

static HeapBlock s_blocks[kSets][kWays];
static int s_heapDepth = 0;       // inside the allocator (all under its lock)
static unsigned int s_heapTop = 0; // where the allocator left the top

static void noteCallers(unsigned int *out) {
	int n = 0;
	const unsigned int sp = (unsigned int)__builtin_frame_address(0);
	for (unsigned int p = sp; p < sp + 480 && p < 0x2000000 && n < kCallers; p += 4) {
		const unsigned int a = *(unsigned int *)p;
		if (!inText(a))
			continue;
		const unsigned int op = *(unsigned int *)(a - 8);
		if ((op >> 26) == 3 || (op & 0xFC00003F) == 9)
			out[n++] = a;
	}
	while (n < kCallers)
		out[n++] = 0;
}

static HeapBlock *findBlock(void *ptr, bool add) {
	const unsigned int p = (unsigned int)ptr;
	HeapBlock *set = s_blocks[((p >> 3) ^ (p >> 14)) % kSets], *oldest = 0;
	for (int i = 0; i < kWays; i++) {
		if (set[i].ptr == p)
			return &set[i];
		if (!set[i].ptr || set[i].dead)
			if (!oldest || !set[i].ptr || (oldest->ptr && set[i].when < oldest->when))
				oldest = &set[i];
	}
	if (add && oldest)
		oldest->ptr = p;
	return add ? oldest : 0;
}

static void markBlock(void *ptr, bool dead) {
	HeapBlock *b = findBlock(ptr, true);
	if (!b)
		return;
	b->dead = dead;
	b->when = msecCount;
	b->tid = GetThreadId();
	noteCallers(b->callers);
}

static void heapReport(const char *what, void *ptr, const HeapBlock *b) {
	beginReport("MEMORY ERROR");
	scr_printf("%s  block %08x  thread %d (main %d)\n", what, (unsigned int)ptr, GetThreadId(), s_mainTid);
	scr_printf("top %08x  expected %08x  end %08x\n\nnow:\n", __malloc_av_[2], s_heapTop, (unsigned int)sbrk(0));
	printCallers((unsigned int)__builtin_frame_address(0));
	if (b) {
		scr_printf("\nfreed before at %u ms by thread %d:\n", b->when, b->tid);
		for (int i = 0; i < kCallers; i++)
			scr_printf("%08x ", b->callers[i]);
		scr_printf("\n");
	}
	endReport();
}

static void heapEnter(struct _reent *r, void *ptr) {
	__malloc_lock(r);
	if (s_heapDepth++ == 0 && s_heapTop && !s_shown && __malloc_av_[2] != s_heapTop)
		heapReport("heap end changed from outside", ptr, 0);
}

static void heapLeave(struct _reent *r) {
	if (--s_heapDepth == 0)
		s_heapTop = __malloc_av_[2];
	__malloc_unlock(r);
}

extern "C" void *__real__malloc_r(struct _reent *r, size_t size);
extern "C" void *__real__memalign_r(struct _reent *r, size_t align, size_t size);
extern "C" void *__real__realloc_r(struct _reent *r, void *ptr, size_t size);
extern "C" void __real__free_r(struct _reent *r, void *ptr);

extern "C" void *__wrap__malloc_r(struct _reent *r, size_t size) {
	heapEnter(r, 0);
	void *p = __real__malloc_r(r, size);
	if (p)
		markBlock(p, false);
	heapLeave(r);
	return p;
}

extern "C" void *__wrap__memalign_r(struct _reent *r, size_t align, size_t size) {
	heapEnter(r, 0);
	void *p = __real__memalign_r(r, align, size);
	if (p)
		markBlock(p, false);
	heapLeave(r);
	return p;
}

extern "C" void *__wrap__realloc_r(struct _reent *r, void *ptr, size_t size) {
	heapEnter(r, ptr);
	const HeapBlock *b = ptr ? findBlock(ptr, false) : 0;
	if (b && b->dead && s_heapDepth == 1 && !s_shown)
		heapReport("realloc of a freed block", ptr, b);
	void *p = __real__realloc_r(r, ptr, size);
	if (ptr && p && p != ptr)
		markBlock(ptr, true);
	if (p)
		markBlock(p, false);
	heapLeave(r);
	return p;
}

extern "C" void __wrap__free_r(struct _reent *r, void *ptr) {
	if (!ptr)
		return;
	if (badFree(ptr)) {
		logBadFree((unsigned int)ptr);
		return;
	}
	heapEnter(r, ptr);
	const HeapBlock *b = findBlock(ptr, false);
	if (b && b->dead && s_heapDepth == 1 && !s_shown)
		heapReport("freed twice", ptr, b);
	if (b)
		markBlock(ptr, true);
	__real__free_r(r, ptr);
	heapLeave(r);
}
#endif

// --- Freezes -----------------------------------------------------------------

void ps2freezeStart(int mainTid) {
	s_mainTid = mainTid;
	if (ee_dbg_install(1) == 0)
		for (int cause = 1; cause <= 13; cause++)
			if (cause != 8 && cause != 9 && cause != 11)
				ee_dbg_set_level1_handler(cause, crashHandler);
	s_active = true;
}

void ps2freezeStop(void) {
	s_active = false;
	ee_dbg_remove(1); // or the next program would jump into our memory
}

void ps2freezeCheck(void) {
	static unsigned int lastBeat = 0, lastChange = 0;
	if (!s_active || !g_freezeBeat || lastBeat != g_freezeBeat) {
		lastBeat = g_freezeBeat;
		lastChange = msecCount;
		return;
	}
	if (msecCount - lastChange < kStuckMs)
		return;

	beginReport("STOPPED RESPONDING");
	scr_printf("stuck for %u s\n", (msecCount - lastChange) / 1000);
	for (int tid = 0; tid < kMaxThreads; tid++) {
		ee_thread_status_t st;
		if (!s_wait[tid].ra || tid == GetThreadId() || ReferThreadStatus(tid, &st) < 0)
			continue;
		scr_printf("thread %d%s: state %x wait %u/%u, %s sema %d from %08x\n", tid, tid == s_mainTid ? " (main)" : "",
		           st.status, st.waitType, st.waitId, s_wait[tid].waiting ? "in" : "after", s_wait[tid].sema, s_wait[tid].ra);
	}
	scr_printf("\n");
	if (s_mainTid >= 0 && s_mainTid < kMaxThreads) {
		// If it is not asleep it is looping somewhere below its last sleep;
		// the kernel keeps its registers at the lower end of its stack.
		if (!s_wait[s_mainTid].waiting) {
			scr_printf("busy, not asleep:\n");
			printCallers(s_wait[s_mainTid].sp - 3072);
			scr_printf("last sleep:\n");
		}
		printCallers(s_wait[s_mainTid].sp);
	}
	endReport();
}

#ifdef PS2PLUS_WATCHDOG
// dev builds: dev_freeze_test=<n> in ScummVM.ini tries the reports out
void ps2freezeTest(int kind) {
	switch (kind) {
	// (PCSX2 lets misaligned and unmapped accesses pass, so use a trap)
	case 1: __asm__ __volatile__("teq $0, $0"); break;
	case 2: *(volatile unsigned int *)0x60000000 = 1; break;
	case 3: __assert_func("dir/test.cpp", 12, "ps2freezeTest", "kind != 3"); break;
	case 4: for (;;) ; break;                                      // busy loop
#ifdef PS2PLUS_HEAP_GUARD
	case 6: {
		void *volatile p = malloc(100); // volatile: or the compiler drops it all
		free(p);
		free(p);
		break;
	}
	case 7:
		__malloc_av_[2] += 8;
		free(malloc(100));
		break;
#endif
	case 9: { // free() of the first word of an object, here an address in the program
		void **volatile object = (void **)malloc(32);
		object[0] = (void *)s_notes;
		free(object[0]);
		free(object);
		break;
	}
	case 8: { // a crash with a damaged heap
		unsigned int *volatile p = (unsigned int *)malloc(100);
		void *volatile q = malloc(100);
		p[26] = p[27] = 0x12345678;
		__asm__ __volatile__("teq $0, $0");
		free(q);
		break;
	}
	case 5: {
		ee_sema_t s;
		memset(&s, 0, sizeof(s));
		s.max_count = 1;
		WaitSema(CreateSema(&s));
		break;
	}
	}
}
#endif

#endif // PS2PLUS_PROFILE
