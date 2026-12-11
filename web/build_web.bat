@echo off
rem Builds the WebAssembly version into web\dist.
rem Needs the Emscripten SDK: https://emscripten.org/docs/getting_started/downloads.html
rem   git clone https://github.com/emscripten-core/emsdk.git C:\emsdk
rem   cd C:\emsdk && emsdk install latest && emsdk activate latest
rem Then run this file from an "Emscripten Command Prompt" (or after C:\emsdk\emsdk_env.bat).
setlocal
cd /d "%~dp0.."
call emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release || goto :err
cmake --build build-web || goto :err
if not exist web\dist mkdir web\dist
copy /y build-web\index.html web\dist\ >nul
copy /y build-web\index.js   web\dist\ >nul
copy /y build-web\index.wasm web\dist\ >nul
xcopy /y /i /q build-web\sounds web\dist\sounds >nul
echo.
echo Done. Double-click web\play.bat to play.
goto :eof
:err
echo Build failed.
exit /b 1
