@echo off
rem The Windows build; only through _shared/build_turn.py, which takes turns with the other ports (tools/build.sh).
rem KC_CMAKE_ARGS: configure first, e.g. "-DREXGLUE_BUILD_TESTS=ON"; never downloads anything.
rem KC_CODEGEN: manifests to generate code from afterwards, with the generator just built (tools/locals.sh).
cd /d "%~dp0.."
if "%KC_BUILD_DIR%"=="" set KC_BUILD_DIR=out\build\win-amd64-relwithdebinfo
if not "%KC_CMAKE_ARGS%"=="" call .\devenv.bat cmake -S . -B %KC_BUILD_DIR% -DFETCHCONTENT_FULLY_DISCONNECTED=ON %KC_CMAKE_ARGS%
call .\devenv.bat cmake --build %KC_BUILD_DIR% --parallel 8 %*
set RC=%ERRORLEVEL%
if not "%RC%"=="0" goto end
for %%m in (%KC_CODEGEN%) do call :gen %%m
:end
echo kc build: cmake rc=%RC%
exit /b %RC%
:gen
call .\devenv.bat third_party\rexglue-sdk\out\win-amd64\rexgluerd.exe --force codegen --ignore-stamp %1
if errorlevel 1 set RC=1
echo kc build: codegen %1 errorlevel %ERRORLEVEL%
exit /b 0
