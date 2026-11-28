#!/usr/bin/env bash
# Builds the Arch package inside the dev container and writes it to ./dist.
# Usage (from the repository root): docker compose run --rm package
set -euo pipefail

src=/src
work=$(mktemp -d /tmp/schmancyzones-pkg.XXXXXX)
version=$(sed -n 's/^pkgver=//p' "$src/packaging/arch/PKGBUILD")

mkdir -p "$HOME"
cp "$src/packaging/arch/PKGBUILD" "$src/packaging/arch/schmancyzones.install" \
    "$src/packaging/arch/schmancyzones-kwin.hook" "$work/"

# Source tarball of the working tree without build output. (git archive cannot be
# used here: in a git worktree, .git points outside the container's bind mount.)
tar -C "$src" -czf "$work/schmancyzones-$version.tar.gz" \
    --exclude=./.git --exclude='./build*' --exclude=./dist \
    --exclude=./tests/integration/artifacts --exclude=./tests/integration/generated \
    --exclude=__pycache__ \
    --transform "s,^\.,schmancyzones-$version," .

mkdir -p "$src/dist"
cd "$work"
PKGDEST="$src/dist" makepkg --force --nodeps --noconfirm
ls -1 "$src/dist"
