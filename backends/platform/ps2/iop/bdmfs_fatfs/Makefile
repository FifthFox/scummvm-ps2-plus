# ScummVMM: builds bdmfs_fatfs.irx, the FAT32/exFAT driver for the block device
# manager, from ps2sdk's source with the changes described in fs_driver.c.
# Called from backends/platform/ps2/Makefile.ps2 with:
#   IOP_BIN=<out>/bdmfs_fatfs.irx IOP_OBJS_DIR=<out>/bdmfs_fatfs-obj/
#
# Sources: ps2sdk iop/fs/bdmfs_fatfs (LICENSE-ps2sdk.txt) and FatFs R0.16,
# github.com/fjtrujy/FatFs, branch iop-r0.16 (LICENSE-FatFs.txt). Only
# fs_driver.c, main.c (version number), ffconf.h (fast seek on), and ff.c/ff.h
# (search for free space, marked ScummVMM) differ.

IOP_OBJS = main.o imports.o fs_driver.o diskio.o ff.o ffsystem.o ffunicode.o
IOP_CFLAGS = -Wno-unused-parameter
IOP_LIBS = -lgcc

all: $(IOP_BIN)

include $(PS2SDK)/Defs.make
include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.iopglobal
