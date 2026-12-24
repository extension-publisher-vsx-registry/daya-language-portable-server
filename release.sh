#!/usr/bin/env sh
# Compile every platform and pack the downloads into dist/.
set -e
cd "$(dirname "$0")"
./build-all.sh
rm -rf dist; mkdir -p dist
for os in linux macos; do
  d="dist/daya-3.0-$os"; mkdir -p "$d/runtimes" "$d/package"
  cp runtimes/daya-* "$d/runtimes/"
  cp -R package/pack package/pak "$d/package/"
  cp installer/install.sh LICENSE.txt docs/DAYA3.md "$d/"
  tar -czf "$d.tar.gz" -C dist "daya-3.0-$os"; rm -rf "$d"
done
if command -v makensis >/dev/null; then makensis -V2 installer/daya.nsi; else echo "makensis not found: skipped the Windows setup"; fi
ls -lh dist
