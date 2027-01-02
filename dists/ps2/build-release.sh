#!/bin/sh
# ScummVMM - build-release.sh
#
# Builds the release ELFs for every storage device. Each ELF is also packaged
# as a .psu (dists/ps2/make-psu.py) and as a zip with COPYING and a README.txt
# made from dists/ps2/README-release.txt.
#
#   dists/ps2/build-release.sh [outdir]        (default: build/release)
#
# TESTBUILD=<date> labels the builds as a test build of that date instead of
# the release version:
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
source="tag v$VERSION"
if [ -n "$TESTBUILD" ]; then
	VERSION=test-$TESTBUILD
	source="main branch, $TESTBUILD"
fi
mkdir -p "$OUT"

for dev in usb mx4sio mmce; do
	DEV=$(echo $dev | tr a-z A-Z)
	label=$DEV; objdir=build/release-obj-$dev; dir=$OUT
	elf=$dir/SCUMM-$label.elf
	log=$dir/build-$(echo $label | tr A-Z a-z).log
	echo "Building $elf"
	docker run --rm -v "$PWD:/src" -w /src ps2dev-build /bin/sh -c \
		"make -j6 STORAGE=$dev BUILDDIR=$objdir OUTPUT=$elf > $log 2>&1" \
		|| { tail -n 30 "$log"; exit 1; }
	python3 dists/ps2/make-psu.py "$elf" "$label" "$dir/ScummVMM-$VERSION-$label.psu"
	case $dev in
		usb)    where="games on a USB drive" ;;
		mx4sio) where="SD card in an MX4SIO adapter, slot 2" ;;
		mmce)   where="SD card in an MMCE device, slot 1" ;;
	esac
	# one zip per device: a folder with the .elf, the .psu, the licence and the readme
	name=ScummVMM-$VERSION-$label
	tmp=$dir/zip-$label/$name
	rm -rf "$dir/zip-$label" && mkdir -p "$tmp"
	sed -e "s/@VERSION@/$VERSION/g" -e "s/@LABEL@/$label/g" \
		-e "s/@SOURCE@/$source/g" -e "s/@DEVICE@/$DEV/g" -e "s/@WHERE@/$where/g" \
		-e "s/@ELF@/$(printf '%-14s' SCUMM-$label.elf)/" \
		dists/ps2/README-release.txt | perl -pe 's/\n/\r\n/' > "$tmp/README.txt"
	cp "$elf" "$dir/$name.psu" COPYING "$tmp/"
	rm -f "$dir/ScummVMM-$VERSION-$label.zip"
	(cd "$dir/zip-$label" && zip -q -r -X "../$name.zip" "$name")
	rm -rf "$dir/zip-$label"
done
echo "Finished:"; ls -l "$OUT"
