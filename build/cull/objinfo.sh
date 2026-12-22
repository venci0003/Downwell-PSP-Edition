#!/bin/bash
# usage: objinfo.sh <object name>...  (needs the harness built in ~/dwlinux)
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
for n in "$@"; do DW_OBJINFO="$n" "$HOME/dwlinux/dwtest" "$REPO/pack" 1 0 2>&1 | grep -E "^object|no such"; echo; done
