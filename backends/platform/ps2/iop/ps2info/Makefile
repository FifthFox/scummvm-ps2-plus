# ScummVMM: builds ps2info.irx (profiler builds only; see ps2info.c).
# Called from backends/platform/ps2/Makefile.ps2 with:
#   IOP_BIN=<out>/ps2info.irx IOP_OBJS_DIR=<out>/ps2info-obj/ [USB=1]
#
# This program is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 2 of the License, or (at your option)
# any later version.

IOP_OBJS = ps2info.o imports.o
IOP_CFLAGS = -Wno-unused-parameter
ifeq ($(USB),1)
IOP_CFLAGS += -DPS2INFO_USB
endif

all: $(IOP_BIN)

include $(PS2SDK)/Defs.make
include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.iopglobal
