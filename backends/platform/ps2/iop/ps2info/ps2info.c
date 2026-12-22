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

// ScummVMM: ps2info.irx, embedded in profiler builds only (PROFILE=1).
// It describes the IOP side of the machine for the PROF-<DEVICE>.TXT
// header: free IOP RAM, the loaded IOP modules and their versions, every
// block device that BDM knows (size, partition, FAT32/exFAT, volume serial
// and label) and, in USB builds, each USB device's vendor and product ID.
//
// The EE reads the report as a text file: open "ps2info:", read, close.
// The report is built when the file is opened, so it describes the devices
// mounted at that moment. Reads of the boot sectors go through the block
// device's own read function from the fileXio thread, the same thread that
// serves every FatFs request, so they never run alongside a game read.

#include <stdarg.h>
#include <irx.h>
#include <loadcore.h>
#include <sysmem.h>
#include <sysclib.h>
#include <iomanX.h>
#include <errno.h>
#include <bdm.h>
#ifdef PS2INFO_USB
#include <usbd.h>
#endif

IRX_ID("ps2info", 1, 0);

#define MAX_BD 16

static char s_report[3072];
static int s_len;
static u8 s_sec[4096] __attribute__((aligned(64)));

// Formatting goes through prnt(): vsprintf() only exists in sysclib export
// version 1.2 and later, so older BIOS revisions would print nothing.
// prnt() also calls back with values above 255 (start and end markers),
// whose low byte is 0; keep only real characters.
static void putReport(void *ctx, int c) {
	if (c > 0 && c < 0x100 && s_len + 2 < (int)sizeof(s_report))
		s_report[s_len++] = (char)c;
}

static void add(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	prnt(putReport, NULL, fmt, ap);
	va_end(ap);
	s_report[s_len++] = '\n';
	s_report[s_len] = '\0';
}

static u32 rd16(const u8 *p) { return p[0] | (p[1] << 8); }
static u32 rd32(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }

// Copies a space-padded on-disk name, dropping trailing spaces.
static void padName(char *out, const u8 *in, int len) {
	int i;
	for (i = 0; i < len; i++)
		out[i] = (in[i] >= 0x20 && in[i] < 0x7f) ? in[i] : '?';
	while (i > 0 && out[i - 1] == ' ')
		i--;
	out[i] = '\0';
}

static int readSector(struct block_device *bd, u32 sector) {
	if (bd->sectorSize > sizeof(s_sec))
		return -1;
	return bd->read(bd, sector, s_sec, 1);
}

// Megabytes from a sector count, in 32-bit arithmetic (IOP modules have no
// libgcc for 64-bit shifts and divisions).
static u32 sizeMB(struct block_device *bd) {
	u32 lo = (u32)bd->sectorCount, hi = (u32)(bd->sectorCount >> 32);
	int shift = 0;
	while ((1u << shift) < bd->sectorSize)
		shift++;
	return (hi << (12 + shift)) | (lo >> (20 - shift));
}

// Looks for the volume label in the first sectors of a root directory.
static void fatRootLabel(struct block_device *bd, u32 sector, int sectors, int exfat, char *label) {
	int s, e;
	if (sectors > 4)
		sectors = 4;
	for (s = 0; s < sectors; s++) {
		if (readSector(bd, sector + s) < 0)
			return;
		for (e = 0; e + 32 <= (int)bd->sectorSize; e += 32) {
			const u8 *d = s_sec + e;
			if (d[0] == 0)
				return; // end of directory
			if (exfat) {
				if (d[0] == 0x83) { // volume label entry: UTF-16, up to 11 characters
					int i, n = d[1] > 11 ? 11 : d[1];
					for (i = 0; i < n; i++) {
						u32 c = rd16(d + 2 + i * 2);
						label[i] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
					}
					label[n] = '\0';
					return;
				}
			} else if (d[0] != 0xe5 && d[11] != 0x0f && (d[11] & 0x08)) {
				padName(label, d, 11);
				return;
			}
		}
	}
}

static void describeBd(struct block_device *bd) {
	char head[48], label[16];
	sprintf(head, "bd %s%up%u", bd->name ? bd->name : "?", bd->devNr, bd->parNr);
	if (readSector(bd, 0) < 0) {
		add("%s: %u MB, %u-byte sectors, read failed", head, sizeMB(bd), bd->sectorSize);
		return;
	}
	label[0] = '\0';
	const u8 *b = s_sec;
	int sig = b[510] == 0x55 && b[511] == 0xaa;
	if (!memcmp(b + 3, "EXFAT   ", 8)) {
		u32 serial = rd32(b + 0x64);
		u32 bps = 1u << b[0x6c], spc = 1u << b[0x6d];
		u32 heap = rd32(b + 0x58), root = rd32(b + 0x60);
		fatRootLabel(bd, heap + (root - 2) * spc, spc, 1, label);
		add("%s: %u MB, %u-byte sectors, type 0x%02x, exFAT, %u KB clusters, serial %04X-%04X, label \"%s\"",
		    head, sizeMB(bd), bd->sectorSize, bd->parId, bps * spc / 1024, serial >> 16, serial & 0xffff, label);
	} else if (sig && !memcmp(b + 0x52, "FAT32   ", 8)) {
		u32 bps = rd16(b + 0x0b), spc = b[0x0d];
		u32 reserved = rd16(b + 0x0e), fats = b[0x10];
		u32 fatSize = rd32(b + 0x24), root = rd32(b + 0x2c);
		u32 serial = rd32(b + 0x43);
		char bootLabel[16];
		padName(bootLabel, b + 0x47, 11);
		fatRootLabel(bd, reserved + fats * fatSize + (root - 2) * spc, spc, 0, label);
		add("%s: %u MB, %u-byte sectors, type 0x%02x, FAT32, %u KB clusters, serial %04X-%04X, label \"%s\" (boot sector \"%s\")",
		    head, sizeMB(bd), bd->sectorSize, bd->parId, bps * spc / 1024, serial >> 16, serial & 0xffff,
		    label, bootLabel);
	} else if (sig && (!memcmp(b + 0x36, "FAT16", 5) || !memcmp(b + 0x36, "FAT12", 5))) {
		u32 serial = rd32(b + 0x27);
		padName(label, b + 0x2b, 11);
		add("%s: %u MB, %u-byte sectors, type 0x%02x, FAT%c%c, serial %04X-%04X, label \"%s\"", head,
		    sizeMB(bd), bd->sectorSize, bd->parId, b[0x39], b[0x3a], serial >> 16, serial & 0xffff, label);
	} else if (sig && bd->parNr == 0) {
		int gpt = readSector(bd, 1) >= 0 && !memcmp(s_sec, "EFI PART", 8);
		add("%s: %u MB, %u-byte sectors, whole device, %s partition table", head, sizeMB(bd), bd->sectorSize,
		    gpt ? "GPT" : "MBR");
	} else {
		add("%s: %u MB, %u-byte sectors, type 0x%02x, unknown filesystem", head, sizeMB(bd), bd->sectorSize,
		    bd->parId);
	}
}

#ifdef PS2INFO_USB
static void describeUsb(void) {
	int id, found = 0;
	for (id = 1; id < 32; id++) {
		UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(id, NULL, USB_DT_DEVICE);
		if (!d)
			continue;
		const u8 *p = (const u8 *)d; // the descriptor is byte-packed; read it bytewise
		u8 *ifc = sceUsbdScanStaticDescriptor(id, NULL, USB_DT_INTERFACE);
		add("usb device %d: id %04x:%04x, USB %x.%02x, device release %x.%02x, class %u, interface class %d",
		    id, rd16(p + 8), rd16(p + 10), p[3], p[2], p[13], p[12], p[4], ifc ? ifc[5] : -1);
		found++;
	}
	if (!found)
		add("usb: no devices found");
}
#endif

static void buildReport(void) {
	struct block_device *bds[MAX_BD];
	static char mods[256]; // not on the small fileXio thread stack
	int i, n = 0;

	s_len = 0;
	s_report[0] = '\0';
	add("iop ram: %u KB free, largest block %u KB", QueryTotalFreeMemSize() / 1024, QueryMaxFreeMemSize() / 1024);

	// Loaded IOP modules with their versions (BIOS ones included), a few
	// per line: the profiler log keeps lines under 256 characters.
	lc_internals_t *lc = GetLoadcoreInternalData();
	ModuleInfo_t *m;
	mods[0] = '\0';
	for (m = lc ? lc->image_info : NULL; m; m = m->next) {
		char one[96];
		if (!m->name)
			continue;
		sprintf(one, "%s%s %x.%02x", mods[0] ? ", " : "", m->name, m->version >> 8, m->version & 0xff);
		if (strlen(mods) + strlen(one) > 180) {
			add("iop modules: %s", mods);
			sprintf(one, "%s %x.%02x", m->name, m->version >> 8, m->version & 0xff);
			mods[0] = '\0';
		}
		strcat(mods, one);
	}
	if (mods[0])
		add("iop modules: %s", mods);

#ifdef PS2INFO_USB
	describeUsb();
#endif
	memset(bds, 0, sizeof(bds));
	bdm_get_bd(bds, MAX_BD);
	n = 0;
	for (i = 0; i < MAX_BD; i++) {
		if (!bds[i])
			continue;
		describeBd(bds[i]);
		n++;
	}
	if (!n)
		add("bd: no block devices");
}

// --- "ps2info:" file device: open builds the report, read returns it ---

static int pi_open(iomanX_iop_file_t *f, const char *name, int flags, int mode) {
	buildReport();
	f->privdata = (void *)0;
	return 0;
}

static int pi_close(iomanX_iop_file_t *f) {
	return 0;
}

static int pi_read(iomanX_iop_file_t *f, void *ptr, int size) {
	int pos = (int)f->privdata;
	int left = s_len - pos;
	if (size > left)
		size = left;
	if (size > 0) {
		memcpy(ptr, s_report + pos, size);
		f->privdata = (void *)(pos + size);
	}
	return size;
}

static int pi_init(iomanX_iop_device_t *d) { return 0; }
static int pi_deinit(iomanX_iop_device_t *d) { return 0; }
static int pi_nosup(void) { return -EIO; }

#define NS ((void *)&pi_nosup)
static iomanX_iop_device_ops_t s_ops = {
	pi_init, pi_deinit, NS, pi_open, pi_close, pi_read, NS, NS, NS, NS, NS, NS, NS, NS, NS, NS, NS,
	NS, NS, NS, NS, NS, NS, NS, NS, NS, NS
};

static iomanX_iop_device_t s_dev = {
	"ps2info", IOP_DT_FS | IOP_DT_FSEXT, 1, "ScummVMM machine report", &s_ops
};

int _start(int argc, char *argv[]) {
	iomanX_DelDrv(s_dev.name);
	if (iomanX_AddDrv(&s_dev) != 0)
		return MODULE_NO_RESIDENT_END;
	return MODULE_RESIDENT_END;
}
