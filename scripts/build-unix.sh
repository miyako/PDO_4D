#!/bin/bash
# Builds, tests and stages pdo_4d.so for the PHP whose phpize is on the PATH.
#
#   scripts/build-unix.sh OUTPUT_DIR nts|zts [OPENSSL_PREFIX]
#
# Fails if PHP is not of the kind named, so that no module gets the wrong label.
# With OPENSSL_PREFIX its static libraries are linked in; otherwise the
# system's OpenSSL is used. Works in a copy, so the checkout stays clean.
set -euo pipefail
output=$1
kind=$2
openssl=${3:-yes}
source=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

actual=$(php -n -r 'echo PHP_ZTS ? "zts" : "nts";')
if [ "$actual" != "$kind" ]; then
	echo "this PHP is $actual, not $kind" >&2
	exit 1
fi

mkdir -p "$output"
output=$(cd "$output" && pwd)
tar -C "$source" --exclude .git --exclude site --exclude dist -cf - . | tar -C "$work" -xf -
cd "$work"
phpize >/dev/null
./configure --with-pdo-4d-openssl="$openssl" CFLAGS="${CFLAGS:--O2 -Wall -Wextra -Wno-unused-parameter}"
make -j4

module=$work/modules/pdo_4d.so
if [ "$(uname)" = Darwin ]; then
	exported=$(nm -gU "$module" | awk '{print $3}')
	expected=_get_module
	otool -L "$module"
	if otool -L "$module" | tail -n +2 | grep -v "$module" | grep -qv '/usr/lib/'; then
		echo "the module depends on more than the system libraries" >&2
		exit 1
	fi
else
	exported=$(nm -D --defined-only "$module" | awk '{print $3}')
	expected=get_module
	ldd "$module"
fi
if [ "$exported" != "$expected" ]; then
	echo "unexpected exported symbols: $exported" >&2
	exit 1
fi

export NO_INTERACTION=1 REPORT_EXIT_STATUS=1
make test TESTS="--show-diff -j4 tests"

[ "$(uname)" = Darwin ] && strip -x "$module" || strip --strip-unneeded "$module"
php -d extension="$module" --ri pdo_4d
cp "$module" "$output/"
