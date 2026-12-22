#!/bin/bash
cd "$(dirname "$0")"
gcc -o /tmp/ct ct.c && /tmp/ct
