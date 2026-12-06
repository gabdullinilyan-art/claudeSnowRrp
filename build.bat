@echo off
rem Run from "x86 Native Tools Command Prompt for VS" (32-bit!)
cl /nologo /O2 /LD /EHsc /MT /std:c++17 /utf-8 SnowFX.cpp /Fe:SnowFX.dll /link user32.lib d3d9.lib
copy /Y SnowFX.dll SnowFX.asi
pause
