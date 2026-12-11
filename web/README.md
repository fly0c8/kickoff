# Kickoff in the browser (WebAssembly)

`dist\` holds a ready-built browser version: `index.html`, `index.js`, `index.wasm` and the crowd
recordings in `sounds\` (the page loads them before the game starts).

## Play it

Double-click **`play.bat`**. It starts a small local web server (PowerShell, nothing to install) and opens
http://localhost:8080 in your browser. Click the start screen once: browsers only allow sound after a click.

Browsers refuse to run WebAssembly straight from `file://`, so opening `index.html` directly does not work.
Any web server will do, e.g. `python -m http.server` inside `dist\`.

**Xbox controller:** plug it in and press any button once: browsers only show a controller to a page after that.

## Put it online

Upload everything in `dist\` (including the `sounds` folder) to any static web host (GitHub Pages, itch.io as an HTML5 game, Netlify, your own server).

**Live at <https://runwayperformance.com:8083/>.** On Linux with Emscripten installed, `deploy/deploy.sh` rebuilds
the game, uploads it to `/var/www/kickoff` on the server and swaps it in; the previous version stays in
`/var/www/kickoff.prev`. Caddy serves that folder (`deploy/Caddyfile.kickoff`, appended to `/etc/caddy/Caddyfile`).

## Rebuild after changing the code

1. Install the Emscripten SDK once:
   `git clone https://github.com/emscripten-core/emsdk.git C:\emsdk`, then in `C:\emsdk`: `emsdk install latest` and `emsdk activate latest`.
2. Run **`build_web.bat`** from an *Emscripten Command Prompt* (or after `C:\emsdk\emsdk_env.bat`).
   It configures with `emcmake cmake`, builds, and copies the result into `dist\`.

Desktop and browser builds come from the same source: `src/main.cpp` hands the main loop to the browser
when built with Emscripten (`PLATFORM_WEB`), and `web/shell.html` is the page around the game.
