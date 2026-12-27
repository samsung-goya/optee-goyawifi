#!/usr/bin/env bash
# Build OP-TEE OS for the PXA988/PXA986 in a container. Extra arguments go to
# make, e.g. CFG_TEE_CORE_LOG_LEVEL=3.
#   TA_SIGN_KEY  private key for signing TAs (default: goyawifi/ta_sign.pem,
#                created on the first run; keep it secret and back it up)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(dirname "$HERE")"
KEY="$(realpath -m "${TA_SIGN_KEY:-$HERE/ta_sign.pem}")"
IMAGE=optee-goyawifi-build

podman image exists "$IMAGE" || podman build -t "$IMAGE" -f "$HERE/Containerfile" "$HERE"
if [ ! -f "$KEY" ]; then
	(umask 077; openssl genrsa -out "$KEY" 2048)
	echo "Created a new TA signing key: $KEY"
fi
mkdir -p "$HERE/out"
exec podman run --rm --security-opt label=disable -v "$ROOT:/w" \
	-v "$KEY:/ta_sign.pem:ro" -w /w "$IMAGE" \
	make -s -j"$(nproc)" PLATFORM=pxa988 O=/w/goyawifi/out/optee \
	TA_SIGN_KEY=/ta_sign.pem CROSS_COMPILE=arm-linux-gnueabihf- "$@"
