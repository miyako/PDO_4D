#!/bin/bash
# Builds static OpenSSL libraries for this Mac's architecture.
#   scripts/build-openssl-macos.sh PREFIX
set -euo pipefail
version=3.5.10
sha256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
prefix=$1
export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-13.0}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
curl -fsSL "https://github.com/openssl/openssl/releases/download/openssl-$version/openssl-$version.tar.gz" -o openssl.tar.gz
echo "$sha256  openssl.tar.gz" | shasum -a 256 -c -
tar xzf openssl.tar.gz
cd "openssl-$version"
./Configure "darwin64-$(uname -m)-cc" no-shared no-tests no-apps no-docs no-module no-legacy \
	--prefix="$prefix" --libdir=lib --openssldir=/etc/ssl
make -j"$(sysctl -n hw.ncpu)" >/dev/null
make install_sw >/dev/null
ls -l "$prefix/lib"
