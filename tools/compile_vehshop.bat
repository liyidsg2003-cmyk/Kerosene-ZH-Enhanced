@echo off
call "D:\tools\VS2022\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /I"sdk\vicehook\inc" /Isrc /Fo:build\vehshop_check.obj /c src\vehshop.cpp 2>&1
