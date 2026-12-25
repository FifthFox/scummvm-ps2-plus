#!/bin/sh
# ScummVMM - build-release.sh
#
# Builds the release ELFs for every storage device, twice: the normal build
# for players, and a profiler build (PROFILE=1) for testers, which writes
# PROF-<DEVICE>.TXT next to the ELF. Each ELF is also packaged as a .psu
# (dists/ps2/make-psu.py) and as a zip with COPYING and a README.txt made
# from dists/ps2/README-release.txt. The profiler builds get their own app
# folder, SCUMMVM-<DEVICE>-PROF/, so the two never get mixed up on a device.
#
# The profiler builds go to a separate folder, <outdir>-prof. They record
# details of the console, the storage device and play time (see the
# PROFILER BUILD part of README-release.txt), so they are handed out to
# testers on Discord only and never attached to a GitHub release: upload
# only <outdir>.
#
#   dists/ps2/build-release.sh [outdir]        (default: build/release)
#
# TESTBUILD=<date> makes only the profiler builds, labelled as a test build of
# that date instead of the release version:
#
#   TESTBUILD=2026-12-24 dists/ps2/build-release.sh build/testers
#
# Run it on the host from the repository root; it compiles in the
# ps2dev-build docker image. Logs go to <outdir>/build-*.log.
#
# This program is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 3 of the License, or (at your option)
# any later version. See COPYING.

set -e
OUT=${1:-build/release}
VERSION=$(sed -n 's/^#define SCUMMVM_VERSION "\([^"]*\)".*/\1/p' base/internal_version.h)
PROFOUT=$OUT-prof
profs="0 1"
source="tag v$VERSION"
if [ -n "$TESTBUILD" ]; then
	VERSION=test-$TESTBUILD
	PROFOUT=$OUT
	profs=1
	source="main branch, $TESTBUILD"
fi
mkdir -p "$OUT" "$PROFOUT"

for dev in usb mx4sio mmce; do
	DEV=$(echo $dev | tr a-z A-Z)
	for prof in $profs; do
		if [ $prof = 1 ]; then
			label=$DEV-PROF; objdir=build/release-obj-$dev-prof; dir=$PROFOUT
		else
			label=$DEV; objdir=build/release-obj-$dev; dir=$OUT
		fi
		elf=$dir/SCUMM-$label.elf
		log=$dir/build-$(echo $label | tr A-Z a-z).log
		echo "Building $elf"
		docker run --rm -v "$PWD:/src" -w /src ps2dev-build /bin/sh -c \
			"make -j6 STORAGE=$dev PROFILE=$prof BUILDDIR=$objdir OUTPUT=$elf > $log 2>&1" \
			|| { tail -n 30 "$log"; exit 1; }
		python3 dists/ps2/make-psu.py "$elf" "$label" "$dir/ScummVMM-$VERSION-$label.psu"
		case $dev in
			usb)    where="games on a USB drive" ;;
			mx4sio) where="SD card in an MX4SIO adapter, slot 2" ;;
			mmce)   where="SD card in an MMCE device, slot 1" ;;
		esac
		if [ $prof = 1 ]; then keep='s/^PROF|//'; else keep='/^PROF|/d'; fi
		tmp=$dir/zip-$label
		rm -rf "$tmp" && mkdir -p "$tmp"
		sed -e "$keep" -e "s/@VERSION@/$VERSION/g" -e "s/@LABEL@/$label/g" \
			-e "s/@SOURCE@/$source/g" -e "s/@DEVICE@/$DEV/g" -e "s/@WHERE@/$where/g" \
			-e "s/@ELF@/$(printf '%-14s' SCUMM-$label.elf)/" \
			dists/ps2/README-release.txt | perl -pe 's/\n/\r\n/' > "$tmp/README.txt"
		cp "$elf" COPYING "$tmp/"
		rm -f "$dir/ScummVMM-$VERSION-$label.zip"
		(cd "$tmp" && zip -q -X "../ScummVMM-$VERSION-$label.zip" SCUMM-$label.elf COPYING README.txt)
		rm -rf "$tmp"
	done
done
[ -n "$TESTBUILD" ] || { echo "GitHub release files:"; ls -l "$OUT"; }
echo "Tester builds (Discord only, not for GitHub):"; ls -l "$PROFOUT"
