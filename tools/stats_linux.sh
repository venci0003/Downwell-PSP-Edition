#!/bin/bash
REPO="$(pwd)"; cd "$HOME/dwlinux"; DW_STATS=1 ./dwtest "$REPO/pack" 1 0
