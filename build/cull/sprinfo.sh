#!/bin/bash
# usage: sprinfo.sh <sprite name>...  (needs the harness built in ~/dwlinux, e.g. by allab.sh / build_linux.sh)
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
for n in "$@"; do DW_SPRINFO="$n" "$HOME/dwlinux/dwtest" "$REPO/pack" 1 0 2>&1 | grep -E "^sprite|no such"; done
