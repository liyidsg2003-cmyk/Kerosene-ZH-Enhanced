@echo off
cd /d "%~dp0.."
if not exist build mkdir build
where cl >nul 2>&1 || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\vehshop_colour_test.cpp /Fe:build\vehshop_colour_test.exe /Fo:build\vehshop_colour_test.obj
if errorlevel 1 exit /b 1
build\vehshop_colour_test.exe
