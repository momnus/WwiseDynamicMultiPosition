@echo off
rem Builds the offline measurement. Usage: build.bat <output folder>
setlocal
cd /d "%~dp0"
if "%~1"=="" ( echo usage: build.bat ^<output folder^> & exit /b 1 )
if not defined VCVARS set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined WWISEROOT ( echo ERROR: set WWISEROOT to the Wwise installation & exit /b 1 )
set "VSLANG=1033"
call "%VCVARS%" >nul 2>nul || ( echo ERROR: set VCVARS to vcvars64.bat & exit /b 1 )
if not exist "%~1" mkdir "%~1"
set "TMP=%~f1" & set "TEMP=%~f1"
set "SDK=%WWISEROOT%\SDK"
cl /nologo /std:c++17 /O2 /W4 /EHsc /MD /DNDEBUG /DUNICODE /D_UNICODE /DNOMINMAX /external:W0 /external:I"%SDK%\include" car_test.cpp /Fo"%~f1\\" /Fe:"%~f1\car_test.exe" ^
  /link /nologo /libpath:"%SDK%\x64_vc170\Profile\lib" AkSoundEngine.lib AkMusicEngine.lib AkStreamMgr.lib AkMemoryMgr.lib CommunicationCentral.lib ws2_32.lib ole32.lib user32.lib dxguid.lib advapi32.lib
exit /b %errorlevel%
