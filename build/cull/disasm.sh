#!/bin/bash
# usage: disasm.sh <code entry name>  (needs the harness built in ~/dwlinux)
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
DW_DISASM="$1" "$HOME/dwlinux/dwtest" "$REPO/pack" 1 0
