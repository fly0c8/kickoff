# Kickoff

(c) 2026 ZeroC8

A fast, top-down arcade football game in the spirit of **Kick Off** on the Amiga.
C++17 + [raylib 5.5](https://www.raylib.com/). No asset files: all graphics and sound effects are generated in code.

## Build & run (Windows)

You need **Visual Studio 2022** (with "Desktop development with C++", which includes CMake) and an internet connection the first time (CMake downloads raylib 5.5 automatically).

**Visual Studio:** *File → Open → Folder…* → pick this folder → wait for CMake to configure → choose **Kickoff.exe** as the startup item → **F5**.

**Command line** (Developer PowerShell):

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\Kickoff.exe
```

Linux/macOS work the same way (`cmake -B build && cmake --build build && ./build/Kickoff`).

## Play in the browser

A WebAssembly build is in `web\dist`. Double-click `web\play.bat` to play it in your browser.
See `web/README.md` for putting it online and rebuilding it.

## How to play

1. Title screen → **A**.
2. **Choose your starting player** on the formation map (4-4-2). After kick-off it works like Kick Off: the yellow circle
   is always on the team-mate who has the ball, otherwise on the team-mate nearest the ball (keeper included).
3. **Y** changes difficulty, **X** changes half length, **A** kicks off.

| Action | Xbox controller | Keyboard |
|---|---|---|
| Move | Left stick / D-pad | WASD / arrows |
| Sprint (uses stamina) | RT | Shift |
| Pass (along the ground, to the team-mate in the stick direction) | A | J / Space |
| **Without the ball:** ask the team-mate on the ball for a pass | A | J / Space |
| Wide pass: long ball in the air (hold for distance) | B | L |
| Sharp shot: hard and low (hold for extra power) | Y | I |
| **Without the ball:** attack: dash at the opponent with the ball and steal it (keeper: dive when nobody has the ball) | X | K |
| **Aftertouch** | Move the stick right after a shot or wide pass: sideways bends it, pulling back lifts it, pushing forward dips it | |
| Pause | Start | Enter / P |
| Fullscreen | | F11 / Alt+Enter |

**The crowd** reacts to the game: it gets louder the closer your team gets to the opponent's goal,
groans "oooh" at near misses (wide shots, saves, the woodwork), roars with relief when a dangerous attack
on your goal is cleared, explodes when you score, deflates when they score, and sings terrace songs
when play is calm.

All crowd sounds (drum, chants, roars) are synthesised on the first start and cached in a `cache` folder next
to the exe, so later starts are instant.

### Real stadium recordings (included)

The `sounds` folder contains real CC0 stadium recordings (FC St. Pauli's Millerntor, Chilean fans with drums,
Brighton, a Dutch "oehh"), see `sounds/CREDITS.md`. The build copies the folder next to the exe automatically.
If a file is missing, the game falls back to its synthesised crowd.

### Using your own recordings

Any synthesised crowd sound can be replaced by a real recording. Create a `sounds` folder next to `Kickoff.exe`
(or in the folder you start it from) and drop in `.wav`, `.ogg`, `.mp3` or `.flac` files with these names:

| File | Used for |
|---|---|
| `crowd.*` | background murmur (loops) |
| `excite.*` | roar while your team attacks (loops) |
| `goal.*` | you score |
| `awaygoal.*` | they score |
| `groan.*` | near miss "oooh" |
| `relief.*` | danger cleared |
| `chant*.*` | songs, as many as you like (`chant1.ogg`, `chant_drums.wav`, ...) |

Good sources for free recordings: freesound.org (filter by the CC0 licence) and pixabay.com/sound-effects.
Check the licence of every file before you publish the game.

**Rocket shot:** a full-power sharp shot (hold Y until the bar is full) that is between the posts and not
straight at the keeper is a guaranteed goal: nobody can touch it, and it leaves a flaming trail.

The rules are kept arcade-simple: throw-ins, corners, goal kicks, kick-offs, half time with switching ends. There are no fouls, no offside and no penalties yet.

## Code tour

| File | What's in it |
|---|---|
| `src/Config.h` | Every tuning constant (pitch size, speeds, ball physics, camera zoom, `GameSpeed`) |
| `src/Input.*` | `InputDevice` → `PadState` abstraction (gamepad + keyboard) |
| `src/Ball.*` | Ball flight / bounce / rolling physics with height (z) |
| `src/Match.*` | The match: rules, players, possession, tackles, kicks, aftertouch, AI |
| `src/MatchDraw.cpp` | Pitch, crowd, players, ball, HUD, radar |
| `src/Audio.*` | Procedurally generated sounds: kick, whistle, post, and the crowd (murmur, excitement, groans, relief, songs) |
| `src/Game.*` | Screens: title → position select → match → pause / full time |

The simulation runs at a fixed 120 Hz, independent of the frame rate.

## Adding local multiplayer later

The match already handles a list of `Human`s. Each one has its own `InputDevice`, team and position. `autoSwitch = true` (single player) jumps to the nearest
player; `autoSwitch = false` locks a human to one position, so several people can each play their own position.
To add a second player, push another `Human` in `Game::StartMatch()` with `device.gamepad = 1`, `device.keyboard = false`
and the team/slot they picked. The AI automatically stops controlling any player a human is driving.
The missing piece is a join screen where each controller picks its team and position.
