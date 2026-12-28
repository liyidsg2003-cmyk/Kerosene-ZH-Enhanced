@echo off
setlocal
cd /d "%~dp0.."
where cl >nul 2>&1 || (echo Open an x64 Native Tools Command Prompt for VS 2022. & exit /b 1)
if not exist build mkdir build
for %%T in (menu_input_gate menu_sim menu_desc_perf event_plan race_tyre kit_restore factory live_restore vehsmart vehcompare vehgeom vehshop_colour vehshop_random vehstats vehratings incar_scan textqueue textinput random_paint editor_delete tap_rescue travel_rules camera_track scene_codec ms_parser display_rules title_values) do (
  cl /nologo /std:c++17 /EHsc /utf-8 /Isrc tests\%%T_test.cpp /Fe:build\%%T_test.exe /Fo:build\%%T_test.obj || exit /b 1
  build\%%T_test.exe || exit /b 1
)
