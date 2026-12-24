@echo off
rem build.bat xe | rgh     xe: XeUnshackle, rgh: RGH/JTAG (adds the USB security patch)
setlocal
if "%~1"=="xe" (set SEC=0) else if "%~1"=="rgh" (set SEC=1) else (echo usage: build.bat xe ^| rgh& exit /b 1)
if not defined XEDK set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
set BIN=%XEDK%\bin\win32
set PATH=%BIN%;%PATH%
set INCLUDE=%XEDK%\include\xbox;%XEDK%\include\xbox\sys
set LIB=%XEDK%\lib\xbox
cd /d "%~dp0"
set OBJ=build\obj-%1
if not exist %OBJ% mkdir %OBJ%
del /q %OBJ%\*.obj 2>nul

cl /c /nologo /MP4 /W3 /O2 /GF /EHsc /MT /GS /Gy /fp:fast /fp:except- /GR- /D NDEBUG /D _XBOX /D ANYLINK_INCLUDE_USBDSEC=%SEC% /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OBJ%\ src\*.cpp || goto fail
link /nologo /DLL /PDBALTPATH:AnyLink360.pdb /BASE:0x91D00000 /XEX:NO /ALIGN:128,4096 /DEF:AnyLink360.def /ENTRY:_DllMainCRTStartup /OUT:%OBJ%\AnyLink360.dll /MAP:%OBJ%\AnyLink360.map /OPT:REF /OPT:ICF /ignore:4089 xapilib.lib xboxkrnl.lib %OBJ%\*.obj || goto fail
imagexex /nologo /config:AnyLink360.xml /out:build\AnyLink360-%1.xex %OBJ%\AnyLink360.dll || goto fail
tools\xextool.exe -m r -e d -c u -r a build\AnyLink360-%1.xex >nul || goto fail
echo BUILD_OK build\AnyLink360-%1.xex
exit /b 0
:fail
echo BUILD_FAIL
exit /b 1
