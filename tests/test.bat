@echo off
rem Builds the stand-in ViceHook and runs the offline tests on build\StreetNames.asi (run build.bat first).
rem   test.bat [a SignPainter font file, or -] [a picture of every font to make] [its background]
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0.."
set O=build\tests
if not exist %O%\old mkdir %O%\old
set C=cl /nologo /O1 /MD /std:c++17 /EHsc /W3 /wd4996 /DUNICODE
%C% /LD tests\standin.cpp /Fo:%O%\ /Fe:%O%\ViceHook.dll || exit /b 1
%C% /LD /DOLD_HOOK tests\standin.cpp /Fo:%O%\old\ /Fe:%O%\old\ViceHook.dll || exit /b 1
%C% tests\run.cpp /Fo:%O%\ /Fe:%O%\run.exe %O%\ViceHook.lib || exit /b 1
copy /y %O%\run.exe %O%\old\run.exe >nul
set F=%~1
if "%F%"=="" set F=-
%O%\run.exe %O%\work build\StreetNames.asi "%F%" %2 %3 || exit /b 1
%O%\old\run.exe %O%\old\work build\StreetNames.asi "%F%" || exit /b 1
