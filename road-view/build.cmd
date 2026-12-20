@echo off
cd /d "%~dp0"
cl /nologo /EHsc /std:c++20 /utf-8 /O2 /W3 viewer.cpp user32.lib gdi32.lib shell32.lib /Fe:RoadView.exe /link /SUBSYSTEM:WINDOWS /STACK:4194304
