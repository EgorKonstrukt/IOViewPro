@echo off
REM IOViewPro — Windows build script (MSVC 2022 + Qt 6.8, NMake Makefiles)
REM Adjust the paths below if your Qt/MSVC installation differs.

SET CONFIG=Release
SET BUILD_DIR=build\windows-%CONFIG%
SET DEPLOY_DIR=%BUILD_DIR%\deploy

REM --- Qt: assume C:\Qt\6.8.0\msvc2022_64 ---
SET QT_PREFIX=C:\Qt\6.8.0\msvc2022_64
IF NOT EXIST "%QT_PREFIX%\bin\windeployqt.exe" (
    echo ERROR: Qt windeployqt.exe not found at %QT_PREFIX%
    echo Install Qt 6.8 under C:\Qt or adjust QT_PREFIX below.
    exit /b 1
)
echo -- Qt: %QT_PREFIX%

REM --- MSVC: assume VS 2022 Community ---
SET VSCMD=C:\Program Files\Microsoft Visual Studio\2022\Community
IF NOT EXIST "%VSCMD%\Common7\Tools\VsDevCmd.bat" (
    echo ERROR: VsDevCmd.bat not found at %VSCMD%
    echo Install MSVC 2022 or adjust VSCMD below.
    exit /b 1
)
echo -- MSVC: %VSCMD%
CALL "%VSCMD%\Common7\Tools\VsDevCmd.bat" -arch=amd64

REM --- Configure ---
cmake -S . -B "%BUILD_DIR%" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=%CONFIG% -DCMAKE_PREFIX_PATH="%QT_PREFIX%"
IF %ERRORLEVEL% NEQ 0 (
    echo ERROR: cmake configure failed (%ERRORLEVEL%)
    exit /b 1
)

REM --- Build ---
cmake --build "%BUILD_DIR%" --config %CONFIG%
IF %ERRORLEVEL% NEQ 0 (
    echo ERROR: build failed (%ERRORLEVEL%)
    exit /b 1
)

REM --- Tests ---
ctest --test-dir "%BUILD_DIR%" --output-on-failure -C %CONFIG%
IF %ERRORLEVEL% NEQ 0 (
    echo ERROR: tests failed (%ERRORLEVEL%)
    exit /b 1
)

REM --- Install + windeployqt ---
cmake --install "%BUILD_DIR%" --prefix "%DEPLOY_DIR%" --config %CONFIG%
IF %ERRORLEVEL% NEQ 0 (
    echo ERROR: install failed (%ERRORLEVEL%)
    exit /b 1
)
"%QT_PREFIX%\bin\windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-opengl-sw --compiler-runtime "%DEPLOY_DIR%\IOViewPro.exe"
IF %ERRORLEVEL% NEQ 0 (
    echo ERROR: windeployqt failed (%ERRORLEVEL%)
    exit /b 1
)

echo.
echo OK  runnable app: %DEPLOY_DIR%\IOViewPro.exe
echo     installer input: %DEPLOY_DIR%
echo     (package-inno.ps1 takes -SourceDir %DEPLOY_DIR%)
