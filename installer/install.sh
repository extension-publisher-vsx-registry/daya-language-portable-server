#!/usr/bin/env sh
# Daya installer for Linux and macOS.  Usage: ./install.sh [prefix]   (default ~/.local)
set -e
cd "$(dirname "$0")"
PREFIX="${1:-$HOME/.local}"
case "$(uname -s)" in Linux) os=linux ;; Darwin) os=macos ;; *) echo "Unsupported system"; exit 1 ;; esac
case "$(uname -m)" in x86_64|amd64) arch=x64 ;; arm64|aarch64) arch=arm64 ;; *) echo "Unsupported CPU"; exit 1 ;; esac
rt="runtimes/daya-$os-$arch"
[ -f "$rt" ] || { echo "Missing $rt"; exit 1; }
mkdir -p "$PREFIX/bin" "$PREFIX/share/daya/runtimes" "$PREFIX/share/daya/package"
cp runtimes/daya-* "$PREFIX/share/daya/runtimes/"
cp -R package/pack "$PREFIX/share/daya/package/"
rm -f "$PREFIX/bin/daya"
cp "$rt" "$PREFIX/bin/daya"
chmod +x "$PREFIX/bin/daya" "$PREFIX/share/daya/runtimes/"*
[ "$os" = macos ] && xattr -dr com.apple.quarantine "$PREFIX/bin/daya" "$PREFIX/share/daya" 2>/dev/null || true
"$PREFIX/bin/daya" -v
case ":$PATH:" in *":$PREFIX/bin:"*) ;; *) echo "Add to your shell profile:  export PATH=\"$PREFIX/bin:\$PATH\"" ;; esac
