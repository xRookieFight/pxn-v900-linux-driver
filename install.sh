#!/usr/bin/env bash
set -euo pipefail

PACKAGE_NAME="hid-pxn-v900"
PACKAGE_VERSION="1.0.0"
SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [[ $EUID -ne 0 ]]; then
	echo "run as root" >&2
	exit 1
fi

if command -v dkms >/dev/null 2>&1; then
	DEST="/usr/src/${PACKAGE_NAME}-${PACKAGE_VERSION}"
	rm -rf "$DEST"
	mkdir -p "$DEST"
	cp -r "$SRC_DIR"/src "$SRC_DIR"/Makefile "$SRC_DIR"/dkms.conf "$DEST"/
	dkms add -m "$PACKAGE_NAME" -v "$PACKAGE_VERSION"
	dkms build -m "$PACKAGE_NAME" -v "$PACKAGE_VERSION"
	dkms install -m "$PACKAGE_NAME" -v "$PACKAGE_VERSION" --force
else
	echo "dkms not found, doing plain install" >&2
	make -C "$SRC_DIR" install
fi

modprobe hid-pxn-v900 || true
echo "installed ${PACKAGE_NAME} ${PACKAGE_VERSION}"
