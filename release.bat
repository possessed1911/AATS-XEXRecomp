@echo off
set "GAME_EXE=aa_ts"
cd /d "%~dp0"
set "OUT=out\build\release"
rem the Visual C++ runtime beside the executable, so a fresh Windows install needs nothing more
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (echo Visual C++ runtime not found: install Visual Studio with the C++ workload & exit /b 1)
if not exist "%OUT%\%GAME_EXE%.exe" call build.bat || exit /b 1
rem the configure step writes where the SDK is
if not exist "%OUT%\sdk_dir.txt" cmake --preset release >nul || exit /b 1
if not exist "%OUT%\sdk_dir.txt" echo %OUT%\sdk_dir.txt was not written, update the SDK. && exit /b 1
set /p SDK=<out\build\release\sdk_dir.txt
del /q "%GAME_EXE%.zip" 2>nul
rem an empty assets folder beside the exe, where the game (files or .iso) goes
rd /s /q "%OUT%\release" 2>nul
mkdir "%OUT%\release\assets"
rem only the runtime DLLs the executables import; xex_recomp.exe needs its own copy, Windows only looks beside the
rem exe it starts
del /q "%OUT%\compiler\*.dll" 2>nul
for %%f in (msvcp140 vcruntime140) do copy /y "%VCRUNTIME%\%%f.dll" "%OUT%\compiler\" >nul
rem the shader compiler DLLs, and the compiler folder without its work folder: no game code goes in the zip, the
rem first start builds it
where 7z >nul 2>nul
if %errorlevel%==0 (
    7z a "%GAME_EXE%.zip" ".\%OUT%\%GAME_EXE%.exe" ".\%OUT%\aa_ts.dll" ".\%OUT%\dxcompiler.dll" ".\%OUT%\dxil.dll" ".\%OUT%\avcodec-*.dll" ".\%OUT%\avutil-*.dll" ".\%OUT%\FFmpeg-LICENSE.txt" ".\%OUT%\release\assets" ".\%OUT%\compiler" .\README.md .\splash.png "%SDK%\THIRD_PARTY.txt" "%VCRUNTIME%\msvcp140.dll" "%VCRUNTIME%\vcruntime140.dll" "%VCRUNTIME%\vcruntime140_1.dll" -xr!work
    exit /b %errorlevel%
)
set "STAGE=%OUT%\release\stage"
rd /s /q "%STAGE%" 2>nul
mkdir "%STAGE%\assets"
copy /y "%OUT%\%GAME_EXE%.exe" "%STAGE%\" >nul
copy /y "%OUT%\%GAME_EXE%.dll" "%STAGE%\" >nul
copy /y "%OUT%\dxcompiler.dll" "%STAGE%\" >nul
copy /y "%OUT%\dxil.dll" "%STAGE%\" >nul
copy /y "%OUT%\avcodec-*.dll" "%STAGE%\" >nul
copy /y "%OUT%\avutil-*.dll" "%STAGE%\" >nul
copy /y "%OUT%\FFmpeg-LICENSE.txt" "%STAGE%\" >nul
copy /y "README.md" "%STAGE%\" >nul
copy /y "splash.png" "%STAGE%\" >nul
copy /y "%SDK%\THIRD_PARTY.txt" "%STAGE%\" >nul
rem copy /y "%VCRUNTIME%\msvcp140.dll" "%STAGE%\" >nul
rem copy /y "%VCRUNTIME%\vcruntime140.dll" "%STAGE%\" >nul
rem copy /y "%VCRUNTIME%\vcruntime140_1.dll" "%STAGE%\" >nul
rem robocopy "%OUT%\compiler" "%STAGE%\compiler" /E /XD work >nul
if errorlevel 8 (rd /s /q "%OUT%\release" 2>nul & exit /b 1)
where tar >nul 2>nul
if %errorlevel%==0 (
    pushd "%STAGE%"
    tar -a -cf "%~dp0%GAME_EXE%.zip" *
    set "RC=%errorlevel%"
    popd
    rd /s /q "%OUT%\release" 2>nul
    exit /b %RC%
)
powershell -NoProfile -Command "Compress-Archive -Path '%STAGE%\*' -DestinationPath '%GAME_EXE%.zip' -Force"
set "RC=%errorlevel%"
rd /s /q "%OUT%\release" 2>nul
exit /b %RC%
