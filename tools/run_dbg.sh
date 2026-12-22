#!/bin/bash
REPO="$(pwd)"; cd "$HOME/dwlinux"
DW_PRESS="900:32769:3,1000:32784:90" ./dwtest "$REPO/pack" 1300 1 > out.txt 2>&1; echo "exit=$?"; grep -v "^frame \|^\[ops\|calls$" out.txt | tail -5; wc -l out.txt; ulimit -s
