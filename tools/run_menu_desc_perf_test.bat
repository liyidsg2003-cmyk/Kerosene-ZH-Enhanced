@echo off
rem Runs the menu description performance/count test from work/Kfix (P1 review items 6/7).
cd /d "%~dp0.."
if not exist build mkdir build
where cl >nul 2>&1 || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\menu_desc_perf_test.cpp /Fe:build\menu_desc_perf_test.exe /Fo:build\menu_desc_perf_test.obj
if errorlevel 1 exit /b 1
build\menu_desc_perf_test.exe
