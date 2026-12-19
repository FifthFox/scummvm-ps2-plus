# ScummVM-PS2+: standalone Rebel Assault 1 & 2 engine.
# Game code in insane/ and smush/ is imported from current ScummVM
# (engines/scumm/insane, engines/scumm/smush); see engines/rebel/README.
MODULE := engines/rebel

# insane/rebel2/mac_archive.cpp (Mac RA2 data bundles) needs the modern SCUMM
# Mac container reader and is not built; engine.cpp has its own reader.

MODULE_OBJS := \
	bomp.o \
	detection.o \
	engine.o \
	insane/insane_base.o \
	insane/rebel/rebel_audio.o \
	insane/rebel/rebel_gamepad.o \
	insane/rebel/rebel_touch.o \
	insane/rebel1/audio.o \
	insane/rebel1/iact.o \
	insane/rebel1/levels.o \
	insane/rebel1/menu.o \
	insane/rebel1/rebel.o \
	insane/rebel1/releases.o \
	insane/rebel1/render.o \
	insane/rebel1/runlevels.o \
	insane/rebel1/saveload.o \
	insane/rebel2/audio.o \
	insane/rebel2/iact.o \
	insane/rebel2/levels.o \
	insane/rebel2/menu.o \
	insane/rebel2/rebel.o \
	insane/rebel2/releases.o \
	insane/rebel2/render.o \
	insane/rebel2/runlevels.o \
	insane/saveload.o \
	nut_renderer.o \
	smush/codec1.o \
	smush/codec20.o \
	smush/codec37.o \
	smush/codec47.o \
	smush/rebel/codec_ra1.o \
	smush/rebel/codec_ra2.o \
	smush/rebel/font_rebel2.o \
	smush/rebel/smush_multi_font.o \
	smush/rebel/smush_player_ra1.o \
	smush/rebel/smush_player_ra2.o \
	smush/rebel/smush_player_rebel.o \
	smush/saud.o \
	smush/saud_stream.o \
	smush/smush_player.o \
	string_v7.o


# The imported code is written in modern C++; the rest of the 1.7.0 tree stays
# on gnu++98. The later -std option wins.
$(addprefix $(MODULE)/,$(MODULE_OBJS)): CXXFLAGS += -std=gnu++14 -Wno-deprecated-declarations -Wno-register -I$(srcdir)/engines/rebel/shim -include rebel/compat.h

# This module should be built as a static plugin by default.
ifeq ($(ENABLE_REBEL), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

# Include common rules
include $(srcdir)/rules.mk
