@echo off
rem build.bat: makes ..\build\Manager (manager.xex and atlas.bin)
setlocal
if not defined XEDK set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
set PATH=%XEDK%\bin\win32;%PATH%
set INCLUDE=%XEDK%\include\xbox;%XEDK%\include\xbox\sys
set LIB=%XEDK%\lib\xbox
cd /d "%~dp0"
set OUT=..\build\Manager
if not exist %OUT% mkdir %OUT%
python make_atlas.py font\selawkl.ttf font\selawk.ttf %OUT%\atlas.bin || goto fail
fxc /nologo /T vs_3_0 /E vs /Fh ..\build\vs.h shader.hlsl >nul || goto fail
fxc /nologo /T ps_3_0 /E ps /Fh ..\build\ps.h shader.hlsl >nul || goto fail
cl /c /nologo /W3 /O2 /EHsc /MT /GS /D NDEBUG /D _XBOX /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo..\build\manager.obj main.cpp || goto fail
link /nologo /PDBALTPATH:manager.pdb /XEX:NO /OUT:..\build\manager.exe /ignore:4089 d3d9.lib xapilib.lib xboxkrnl.lib ..\build\manager.obj || goto fail
imagexex /nologo /config:xex.xml /out:%OUT%\manager.xex ..\build\manager.exe || goto fail
..\tools\xextool.exe -m r -e d -c u -r a %OUT%\manager.xex >nul || goto fail
echo BUILD_OK %OUT%
exit /b 0
:fail
echo BUILD_FAIL
exit /b 1
