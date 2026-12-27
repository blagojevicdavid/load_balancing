@echo off
rem Prevodi i pokrece jedinicne testove (Debug, /W4). Pokretati iz bilo kog foldera.
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto prevedi
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "usebackq delims=" %%i in (`vswhere -latest -products * -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
:prevedi
if not exist ..\obj\testovi mkdir ..\obj\testovi
if not exist ..\bin\testovi mkdir ..\bin\testovi
cl /nologo /W4 /TC /MDd /Zi /D_DEBUG /Fo..\obj\testovi\ /Fd..\obj\testovi\ /Fe..\bin\testovi\test_hashmapa.exe test_hashmapa.c ..\common\hashmapa.c /link ws2_32.lib || exit /b 1
cl /nologo /W4 /TC /MDd /Zi /D_DEBUG /Fo..\obj\testovi\ /Fd..\obj\testovi\ /Fe..\bin\testovi\test_bafer.exe test_bafer.c ..\common\kruzni_bafer.c /link ws2_32.lib || exit /b 1
cl /nologo /W4 /TC /c /MDd /D_DEBUG /Fo..\obj\testovi\ ..\common\mreza.c || exit /b 1
..\bin\testovi\test_hashmapa.exe || exit /b 1
..\bin\testovi\test_bafer.exe || exit /b 1
