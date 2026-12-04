#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")"
exec flatpak run org.flatpak.Builder --user --disable-rofiles-fuse --jobs=4 --repo=repo build org.kde.kalgebra.Local.json "$@"
