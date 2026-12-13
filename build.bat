@echo off
rem ============================================================
rem  Build script: compile all src\*.c into game.exe
rem  Usage: run build.bat from the project root
rem ============================================================
setlocal enabledelayedexpansion

set SRCS=
for /r src %%f in (*.c) do set SRCS=!SRCS! "%%f"

if "!SRCS!"=="" (
    echo [ERROR] No .c files found in src\
    exit /b 1
)

rem Locate gcc: prefer PATH, fall back to WinGet-installed WinLibs
set GCC=
where gcc >nul 2>&1
if not errorlevel 1 set GCC=gcc
if not defined GCC (
    for /d %%d in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.*") do set "GCC=%%d\mingw64\bin\gcc.exe"
)
if not defined GCC (
    echo [ERROR] gcc not found in PATH or WinGet WinLibs
    exit /b 1
)

"!GCC!" !SRCS! -std=c99 -Wall -Wextra -Isrc -Isrc\a_core -Isrc\b_combat -Isrc\c_visual -Isrc\d_audio -Ilib\raylib\include -Llib\raylib\lib -lraylib -lopengl32 -lgdi32 -lwinmm -lm -o game.exe

if %errorlevel%==0 (
    echo [BUILD OK] game.exe
) else (
    echo [BUILD FAILED]
    exit /b 1
)
