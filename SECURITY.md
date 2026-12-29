# What SPV3.4 does on your PC

People have asked whether mod launchers hide spyware. This page lists everything SPV3.4's own programs
read, write and start, so you can check it against the source in this repository.

## The launcher (`SPV3.4.exe`, source in `launcher/`)

**Network:** one request, and you can turn it off. When the launcher opens it downloads one small public file, [`news.json`](news.json) from this repository (through GitHub's file API, `https://api.github.com/repos/Masterz1337/SPV3.4/contents/news.json`, or if that is busy the plain copy at `https://raw.githubusercontent.com/Masterz1337/SPV3.4/main/news.json`), to show the news line and to tell you when updated SPV3 files are out. Unless you choose an automatic install or Install to MCC (below), that plain download is the only thing it does on the internet. It sends nothing about you or your PC (GitHub sees the same request any browser makes), and it has no telemetry or analytics. Settings > Advanced > "Check for News and Updates" turns it off.

**Updates are never installed without you asking.** The launcher compares your SPV3 files with the fingerprints (SHA-256) listed in `news.json` and, if some differ, shows which ones in the UPDATES bar. From there you choose:

- **Manual:** it lists the files and opens their download pages (this repository's Releases page, or MediaFire for big maps) in your browser; you save them into your SPV3 folder yourself.
- **Install Automatically** (launcher 0.26 and newer): only after you click it, and after it has shown you every file and where it will go. It then downloads those files, or the zip that holds them, over https from GitHub (`github.com`, `*.githubusercontent.com`) or MediaFire (`mediafire.com`, `*.mediafire.com`) only; a link to any other site is refused. For a MediaFire page link it first reads that page to find the download link. Downloads go to `_update_tmp\` in your SPV3 folder, and each file's size and SHA-256 are checked against `news.json`; files are moved into place only when all of them check out. A file that is replaced is first moved to `_update_backup\<date time>\`, so nothing is lost. A path that would land outside your SPV3 folder is refused. What happened is written to `profile\update_log.txt`.
- If the update includes the launcher itself, the running `SPV3.4.exe` is renamed `SPV3.4.exe.old` (deleted the next time it starts) and the new one takes its place; the launcher offers to restart itself. It does not run any other downloaded file.

- **Install to MCC** (launcher 0.28 and newer): only after you click it, the launcher downloads one zip with the SPV3 for MCC files from the same sites, checks its size and SHA-256 against `news.json`, and copies the files into your Master Chief Collection folder. MCC's own files that it replaces are kept, everything it installed is listed in `spv3_installed.txt` in the MCC folder, and Remove uses that list to put MCC back.

`news_channel=test` in `spv3_launcher.ini` makes the launcher read `news_test.json` instead of `news.json`: a test channel for trying an update before everyone gets it.

Links on its Community page (and the documents page) open in your own web browser or PDF reader, only when you click them.

**Files it writes - all inside the SPV3 folder (except Install to MCC, above):**

| File | What |
|---|---|
| `spv3_launcher.ini` | your launcher settings |
| `initc.txt` | game settings, run by OpenSauce when the game starts (a hand-made one is kept once as `initc.txt.cl_bak`) |
| `profile\savegames\SPV3\blam.sav` (+ a one-time backup `blam.sav.cl_bak`), `profile\lastprof.txt` | your player profile: created from a built-in template the first time; at each launch the frame-rate, sound quality and (if "SPV3 controller layout" is on) controller settings are written |
| `profile\chimera.bin` | Chimera settings (frame interpolation, frame-rate cap, anisotropic filtering) |
| `profile\OpenSauce\OS_Settings.User.xml` | OpenSauce graphics settings |
| `SPV3_test_report.txt` | the test report (see below): written when you click "test report", after each game run, and when the game fails to start |
| `profile\file_hashes.txt` | fingerprints of your SPV3 files, kept so the update check doesn't re-read big maps every time |
| `_update_tmp\`, `_update_backup\<date time>\`, `profile\update_log.txt`, `SPV3.4.exe.old` | only when you use Install Automatically: downloads being checked, the files an update replaced, the install log, and the previous launcher until the next start |
| `dsound.dll` <-> `dsound.dll.off` | renamed when you turn Enhanced audio (EAX) on or off |
| `haloce.exe` | marked "hidden" so you only see SPV3.4.exe |

The game is started with `-path "<SPV3 folder>\profile"`, so Halo writes its saves there instead of
Documents.

**Windows registry:**

* Writes one value, only for this PC user, when you pick a graphics chip:
  `HKCU\Software\Microsoft\DirectX\UserGpuPreferences`, value named after the game's exe (the same setting
  as Windows Settings > Display > Graphics).
* Reads (never writes): the Halo CE install entry, Steam's folder entry, the .NET version and the graphics chip setting, for the test
  report and to find MCC; the names Windows gives your game controllers.

**Programs it starts:** `haloce.exe` (the game), and your browser / PDF reader when you click a link.

**What it reads from your hardware:** monitors and screen resolution (to offer resolutions and work out the field of
view), the graphics card name (for the graphics chip setting and the test report) and the list of connected game controllers (name and USB vendor/product number, so the controller can
be set up in the profile). None of this leaves your PC unless you send someone the test report.

## The test report (`SPV3_test_report.txt`)

A plain text file in your SPV3 folder. Nothing uploads it: we only see it if you send it to us, and you can read it first. It holds:

* **Your PC:** Windows and .NET version, graphics card name, monitor names, sizes and positions, and whether it is Linux / Steam Deck.
* **Folders:** where SPV3, Halo CE and MCC are installed, and whether the Halo CE and OpenSauce folders in Documents and ProgramData exist.
* **The last game run:** when it started, how long it ran, its exit code, launch options, connected controllers (name and USB vendor/product number) and the last campaign checkpoint.
* **SPV3 itself:** missing game files, number of maps, launcher settings, and the names, sizes and times of the files in the profile folder (not what is in them).

It has no e-mail or IP address, no serial numbers or hardware IDs, and no Steam or Xbox account, and SPV3 gives your PC no ID of its own.
Folder paths can contain your Windows user name, so launcher 0.33 and newer writes `<user>` in its place, here and in
`profile\update_log.txt`. SPV3 for MCC 0.10.49 and newer does the same in `halo1\spv3mcc\spv3mcc.log`. Other logs (the `.log` files in
`controls\` and `spv3menu.log` in the MCC folder) can still show folder paths, so look through them before you post them publicly.

## OpenSauce (`dinput8.dll`)

SPV3 runs on OpenSauce, an older mod by Kornner Studios. The original contacts `os.halomods.com` for its own update check and for a list
of map download servers. In SPV3.4 both addresses are blanked and both requests are switched off (`PATCHES.md`, section 2). If the game
crashes, OpenSauce saves a crash report in `profile\OpenSauce\Reports\CrashRpt\`; it can hold parts of the game's memory. It stays on your PC.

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
