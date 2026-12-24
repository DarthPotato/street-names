@echo off
rem Builds StreetNames.asi with MSVC (x64). Run from any folder.
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
rc /nologo /fo build\font.res src\font.rc || exit /b 1
cl /nologo /O2 /MT /std:c++17 /EHsc /W4 /DNDEBUG /I sdk\inc src\streetnames.cpp /Fo:build\ /link /DLL /OUT:build\StreetNames.asi build\font.res sdk\lib\ViceHook.lib || exit /b 1
