@echo off
rem package.bat: builds everything and makes the two release zips in dist\
setlocal
cd /d "%~dp0"
set NAME=Bluetooth Only AnyLink
if exist dist rmdir /s /q dist
call .\manager\build.bat || exit /b 1
for %%B in (xe rgh) do call :pack %%B || exit /b 1
echo PACKAGE_OK
exit /b 0

:pack
call .\build.bat %1 || exit /b 1
set DIR=dist\%1\%NAME%
mkdir "%DIR%\firmware" || exit /b 1
copy /y build\AnyLink360-%1.xex "%DIR%\plugin.xex" >nul || exit /b 1
copy /y build\Manager\manager.xex "%DIR%" >nul || exit /b 1
copy /y build\Manager\atlas.bin "%DIR%" >nul || exit /b 1
copy /y manager\font\LICENSE.txt "%DIR%\font-license.txt" >nul || exit /b 1
copy /y firmware\*.bin "%DIR%\firmware" >nul || exit /b 1
if %1==xe (set ZIP=Bluetooth-Only-AnyLink-XeUnshackle.zip) else (set ZIP=Bluetooth-Only-AnyLink-RGH-JTAG.zip)
"%SystemRoot%\System32\tar.exe" -a -cf dist\%ZIP% -C dist\%1 "%NAME%" || exit /b 1
exit /b 0
