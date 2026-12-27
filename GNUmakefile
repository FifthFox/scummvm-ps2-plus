# ScummVM-PS2+ top-level entry point.
#
# GNU make reads this file in preference to the upstream configure-based
# "Makefile", so a plain `make` in this directory builds the PS2 target:
#
#   docker run --rm -v "$PWD:/src" -w /src ps2dev-build make -j6
#   make STORAGE=mx4sio            # other storage driver profiles
#   make ENGINES=scumm             # SCUMM-only engine set
#   make STORAGE=iso GAME_TITLE=x  # then `make iso` on the host (xorriso)
#   make clean | distclean
#
# Objects go to build/<ENGINES>/ (shared by all STORAGE profiles: switching
# profile only rebuilds the few files that include ps2plus_config.h, plus the
# embedded IRX objects). The finished ELF is copied to ./SCUMM.ELF.
# BUILDDIR and OUTPUT may be overridden (e.g. to keep dev and release builds apart).
#
# PACK=1 (default): ./SCUMM.ELF is stripped and lzma-packed with ps2-packer
# (24 MB -> ~4.5 MB), so the loader reads far less over the PS2's USB 1.1
# port. The unpacked, unstripped ELF stays in build/<ENGINES>/SCUMM.ELF for
# `make size` and addr2line. PACK=0 copies the unpacked ELF instead.
#
# This program is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 2 of the License, or (at your option)
# any later version.

STORAGE    ?= usb
ENGINES    ?= all
# Myst Masterpiece Edition, part of the full engine set (MYST=0 leaves it out)
MYST       ?= $(if $(filter all,$(ENGINES)),1,0)
# Riven, experimental (needs MYST=1)
RIVEN      ?= 0
GAME_TITLE ?= scummvm
BUILDDIR   ?= build/$(ENGINES)
OUTPUT     ?= SCUMM.ELF
PACK       ?= 1
EE_PREFIX  ?= mips64r5900el-ps2-elf-
ISO_DIR    ?= build/iso-root
ISO_OUT    ?= SCUMM-$(GAME_TITLE).iso

SRCROOT := $(CURDIR)
PS2MAKE  = $(MAKE) --no-print-directory -C $(BUILDDIR) -f $(SRCROOT)/backends/platform/ps2/Makefile.ps2 \
           srcdir=$(SRCROOT) STORAGE=$(STORAGE) ENGINES=$(ENGINES) MYST=$(MYST) RIVEN=$(RIVEN) GAME_TITLE=$(GAME_TITLE)

# Objects made from another source path or with other options must not be mixed
# in one BUILDDIR: make would keep outdated ones, and the program would crash.
SETTINGS = src=$(SRCROOT) ENGINES=$(ENGINES) MYST=$(MYST) $(if $(filter 1,$(RIVEN)),RIVEN=1 )PROFILE=$(or $(PROFILE),0) \
           DEV_CONSOLE=$(or $(DEV_CONSOLE),0) POISON_HEAP=$(or $(POISON_HEAP),0) HEAP_GUARD=$(or $(HEAP_GUARD),0)

.PHONY: all elf clean distclean size strip iso

all: elf

elf:
	@mkdir -p $(BUILDDIR)
	@s=$(BUILDDIR)/.settings; if [ ! -f $$s ] && [ -d $(BUILDDIR)/common ]; then \
		echo "error: $(BUILDDIR) has objects made with unknown settings; use another BUILDDIR or remove it"; exit 1; \
	fi; [ -f $$s ] || echo "$(SETTINGS)" > $$s; \
	if [ "`cat $$s`" != "$(SETTINGS)" ]; then \
		echo "error: $(BUILDDIR) was made with other settings; use another BUILDDIR or remove it"; \
		echo "  it has: `cat $$s`"; echo "  wanted: $(SETTINGS)"; exit 1; \
	fi
	@$(PS2MAKE) SCUMM.ELF
ifeq ($(PACK),1)
	@$(EE_PREFIX)strip -o $(BUILDDIR)/SCUMM-stripped.ELF $(BUILDDIR)/SCUMM.ELF
	@rm -f $(OUTPUT)
	@ps2-packer $(BUILDDIR)/SCUMM-stripped.ELF $(OUTPUT) > /dev/null
	@echo "Built $(OUTPUT) (stripped + packed)  [STORAGE=$(STORAGE) ENGINES=$(ENGINES) GAME_TITLE=$(GAME_TITLE)]"
else
	@cp $(BUILDDIR)/SCUMM.ELF $(OUTPUT)
	@echo "Built $(OUTPUT)  [STORAGE=$(STORAGE) ENGINES=$(ENGINES) GAME_TITLE=$(GAME_TITLE)]"
endif

size strip:
	@$(PS2MAKE) $@

clean:
	rm -rf $(BUILDDIR) $(OUTPUT)

distclean:
	rm -rf build SCUMM.ELF *.iso

# ISO packaging (host side, needs xorriso). Build the ELF first with STORAGE=iso.
iso:
	@test -f $(OUTPUT) || (echo "Build $(OUTPUT) with STORAGE=iso first" && exit 1)
	rm -rf $(ISO_DIR) && mkdir -p $(ISO_DIR)
	cp $(OUTPUT) $(ISO_DIR)/SCUMM.ELF
	printf 'BOOT2 = cdrom0:\\SCUMM.ELF;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n' > $(ISO_DIR)/SYSTEM.CNF
	@if [ -d game ]; then cp -R game $(ISO_DIR)/GAME; fi
	xorriso -as mkisofs -iso-level 1 -o $(ISO_OUT) -V "$(GAME_TITLE)" $(ISO_DIR)
	@echo "Created $(ISO_OUT)"
