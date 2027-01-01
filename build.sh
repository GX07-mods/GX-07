#!/bin/sh
# needs Python 3 and:  python3 -m pip install ziglang==0.17.1
cd "$(dirname "$0")/src" && python3 -m ziglang cc -target x86-windows-gnu -mcpu=pentium4 -O2 -shared -s -Wno-microsoft -o GX-07.asi plugin.c -lwinmm -luser32
