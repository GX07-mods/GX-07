@echo off
rem needs Python 3 and:  python -m pip install ziglang==0.17.1
cd /d "%~dp0src"
python -m ziglang cc -target x86-windows-gnu -mcpu=pentium4 -O2 -shared -s -Wno-microsoft -o GX-07.asi plugin.c -lwinmm -luser32
certutil -hashfile GX-07.asi SHA256
pause
