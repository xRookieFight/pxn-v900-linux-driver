#!/usr/bin/env bash
set -euo pipefail

PACKAGE_NAME="hid-pxn-v900"
PACKAGE_VERSION="1.0.0"
SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [[ $EUID -ne 0 ]]; then
	echo "run as root" >&2
	exit 1
fi

modprobe -r hid-pxn-v900 2>/dev/null || true

if command -v dkms >/dev/null 2>&1 && dkms status -m "$PACKAGE_NAME" | grep -q "$PACKAGE_NAME"; then
	dkms remove -m "$PACKAGE_NAME" -v "$PACKAGE_VERSION" --all || true
	rm -rf "/usr/src/${PACKAGE_NAME}-${PACKAGE_VERSION}"
else
	make -C "$SRC_DIR" uninstall || true
fi

depmod -a
echo "removed ${PACKAGE_NAME}"
