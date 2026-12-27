@echo off
rem Prevodi LB, WR i UR u bin\<konfiguracija>. Upotreba: prevedi.bat [Debug^|Release]
setlocal
cd /d "%~dp0"
set "KONF=%~1"
if "%KONF%"=="" set "KONF=Debug"
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "usebackq delims=" %%i in (`vswhere -latest -products * -find MSBuild\**\Bin\MSBuild.exe`) do set "MSB=%%i"
if not defined MSB echo GRESKA: MSBuild nije pronadjen & exit /b 1
"%MSB%" IKP-LB.sln /nologo /v:minimal /t:Rebuild /p:Configuration=%KONF% /p:Platform=x64
