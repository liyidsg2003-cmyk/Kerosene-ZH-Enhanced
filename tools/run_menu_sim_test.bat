@echo off
cd /d "%~dp0.."
if not exist build mkdir build
where cl >nul 2>&1 || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /I src tests\menu_sim_test.cpp /Fe:build\menu_sim_test.exe /Fo:build\menu_sim_test.obj
if errorlevel 1 exit /b 1
build\menu_sim_test.exe
