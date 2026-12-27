@echo off
rem build.bat CheckpointPlugin.dll ControllerInputOverlay.dll output.exe
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d %~dp0
copy /y "%~1" a.dll >nul && copy /y "%~2" b.dll >nul
> setup.rc echo 1 24 "setup.manifest"
>> setup.rc echo 101 10 "a.dll"
>> setup.rc echo 102 10 "b.dll"
rc /nologo setup.rc && cl /nologo /std:c++17 /EHsc /O1 /MT /W4 /DUNICODE /D_UNICODE setup.cpp setup.res /Fe:"%~3" /link /SUBSYSTEM:WINDOWS /MANIFEST:NO user32.lib shell32.lib advapi32.lib comctl32.lib ole32.lib
echo installer exit %errorlevel%
