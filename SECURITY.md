# What SPV3.4 does on your PC

People have asked whether mod launchers hide spyware. This page lists everything SPV3.4's own programs
read, write and start, so you can check it against the source in this repository.

## The launcher (`SPV3.4.exe`, source in `launcher/`)

**Network:** none. The launcher sends nothing over the internet and has no telemetry or analytics.
Links on its Community page (and the documents page) open in your own web browser or PDF reader, only
when you click them. *(A later version will read two small public files from this repository - `news.json`
and `version.json` - to show news and tell you when an update exists. That will be the only network
request, it sends nothing about you, and it will be listed here first.)*

**Files it writes - all inside the SPV3 folder:**

| File | What |
|---|---|
| `spv3_launcher.ini` | your launcher settings |
| `initc.txt` | game settings, run by OpenSauce when the game starts (a hand-made one is kept once as `initc.txt.cl_bak`) |
| `profile\savegames\SPV3\blam.sav` (+ a one-time backup `blam.sav.cl_bak`), `profile\lastprof.txt` | your player profile: created from a built-in template the first time; at each launch the frame-rate, sound quality and (if "SPV3 controller layout" is on) controller settings are written |
| `profile\chimera.bin` | Chimera settings (frame interpolation, frame-rate cap, anisotropic filtering) |
| `profile\OpenSauce\OS_Settings.User.xml` | OpenSauce graphics settings |
| `SPV3_test_report.txt` | only when you click "test report" |
| `dsound.dll` <-> `dsound.dll.off` | renamed when you turn Enhanced audio (EAX) on or off |
| `haloce.exe` | marked "hidden" so you only see SPV3.4.exe |

The game is started with `-path "<SPV3 folder>\profile"`, so Halo writes its saves there instead of
Documents.

**Windows registry:**

* Writes one value, only for this PC user, when you pick a graphics chip:
  `HKCU\Software\Microsoft\DirectX\UserGpuPreferences`, value named after the game's exe (the same setting
  as Windows Settings > Display > Graphics).
* Reads (never writes): the Halo CE install entry, Steam's folder entry and the .NET version, for the test
  report; the names Windows gives your game controllers.

**Programs it starts:** `haloce.exe` (the game), and your browser / PDF reader when you click a link.

**What it reads from your hardware:** screen resolution (to offer resolutions and work out the field of
view) and the list of connected game controllers (name and USB vendor/product number, so the controller can
be set up in the profile). None of this leaves your PC.

## SPV3's game DLLs (source in `addons/`)

`spv3.4_extras.dll`, `spv3_physics.dll` and `spv3_public_test.dll` are loaded by the game from `controls\`.
None of them imports or loads any network function, so they cannot open a connection. Each one's full
list of Windows imports is in its `build.sh` (the `.def` lines). The ones a reviewer will want explained:

| Function | Why |
|---|---|
| `VirtualProtect`, `FlushInstructionCache` | to change Halo's code in memory (sharper text, higher limits, fixes). Nothing on disk is patched. |
| `LoadLibraryA` / `GetProcAddress` | only these: `xinput1_4/1_3/9_1_0.dll` and `winmm.dll` (controller state), `shell32.dll` (to find Documents if the game wasn't started with `-path`), `d3dx9_43.dll` (tester screenshots), SPV3's own `spv3_physics.dll` (from `controls\`), and a few kernel32 functions that don't exist on old Windows |
| `SendInput` | presses Escape when you press Start on a controller (Halo PC only opens its menu from Escape), and the menu keys for controller navigation - only while Halo is the window in front |
| `GetAsyncKeyState` | the on/off test key (`\`) |
| `CreateFontA`, `GetGlyphOutlineW`, `AddFontResourceExA` | drawing sharper text from the font in `controls\` |

`spv3_borderless.dll` does nothing unless the launcher starts the game in Borderless mode (it sets `SPV3_BORDERLESS=1` for the game only). Then it changes three spots in Halo's code in memory so the window has no frame and may be the size of the screen, and calls `SetProcessDPIAware` so Windows doesn't stretch the picture on PCs with display scaling. It writes `controls\spv3_borderless.log`.

`spv3_discord.dll` shows your mission, difficulty and time played on your Discord profile. It reads only the map name and difficulty from the game, and sends them to the Discord app on your own PC through Discord's local pipe (`\\.\pipe\discord-ipc-0`). It makes no internet connection itself and sends nothing if Discord isn't running. Turn it off with `enabled=0` in `controls\spv3_discord.ini`.

Files they write: their own `.ini` / `.log` files in `controls\`, the physics cache in
`controls\spv3_physics_cache\`, and (public test build only) screenshots in `screenshots_tester\`.
They read OpenSauce's settings file in the profile folder.

## Checking a release yourself

* `RELEASE_HASHES.txt` lists the SHA-256 of every program file in the release. On Windows:
  `Get-FileHash <file>` in PowerShell.
* `PATCHES.md` and `patches/` rebuild the two files we changed from other people's programs.
* Build the launcher and DLLs yourself from this source and compare.

## Reporting a problem

Found something that looks wrong? Please open an issue on this repository (or a private security advisory
for anything that could put players at risk).
