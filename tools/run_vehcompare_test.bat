@echo off
rem Runs the live-comparison rules test from work/Kfix (data/parts_compare.tsv is read relative to Kfix).
cd /d "%~dp0.."
if not exist build mkdir build
where cl >nul 2>&1 || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\vehcompare_test.cpp /Fe:build\vehcompare_test.exe /Fo:build\vehcompare_test.obj
if errorlevel 1 exit /b 1
build\vehcompare_test.exe
