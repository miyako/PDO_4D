#!/bin/bash
# Turns the staged modules into the release's archives.
#
#   scripts/package.sh VERSION STAGE_DIR OUTPUT_DIR
#
# STAGE_DIR holds linux-x86_64-8.4-nts/pdo_4d.so, darwin-arm64-8.4-nts/pdo_4d.so,
# windows-8.4-nts-vs17/php_pdo_4d.dll and so on. The names are those that PIE,
# the PHP extension installer, looks for.
set -euo pipefail
version=$1
stage=$(cd "$2" && pwd)
mkdir -p "$3"
output=$(cd "$3" && pwd)
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for directory in "$stage"/*/; do
	IFS=- read -r os a b c <<<"$(basename "$directory")"
	case $os in
		linux) name=php_pdo_4d-${version}_php$b-$a-linux-glibc-$c file=pdo_4d.so ;;
		darwin) name=php_pdo_4d-${version}_php$b-$a-darwin-bsdlibc-$c file=pdo_4d.so ;;
		windows) name=php_pdo_4d-$version-$a-$b-$c-x86_64 file=php_pdo_4d.dll ;;
		*) echo "unknown target: $directory" >&2; exit 1 ;;
	esac
	rm -rf "$work/zip"
	mkdir "$work/zip"
	cp "$directory/$file" "$root/LICENSE" "$root/THIRD_PARTY_NOTICES.md" "$work/zip/"
	if [ "$os" = windows ]; then
		cp "$directory/$file" "$work/zip/$name.dll" # where PIE expects it
	fi
	(cd "$work/zip" && zip -qX "$output/$name.zip" ./*)
done

# GitHub's own source archives leave submodules out.
mkdir -p "$work/src"
git -C "$root" archive --format=tar --prefix="pdo_4d-$version/" HEAD | tar -C "$work/src" -xf -
git -C "$root/third_party/SQLlib_4D" archive --format=tar --prefix="pdo_4d-$version/third_party/SQLlib_4D/" HEAD \
	| tar -C "$work/src" -xf -
rm -rf "$work/src/pdo_4d-$version/site" "$work/src/pdo_4d-$version/.github"
tar -C "$work/src" -czf "$output/php_pdo_4d-$version-src.tgz" "pdo_4d-$version"
(cd "$output" && shasum -a 256 -- *.zip *.tgz >SHA256SUMS)
ls -l "$output"
