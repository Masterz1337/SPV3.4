# SPV3.4 launcher

**Version note (2026-12-28):** the source here is launcher 0.32 (its fingerprint is in `RELEASE_HASHES.txt`). 0.32 has a bigger update window that works with a controller (Steam Deck), and a warning when it is started from inside the zip or with files missing; 0.31 made Install to MCC find MCC on any drive (or lets the player choose the folder) and download the MCC files listed as `mcc_kit` in news.json; 0.30.1 lets Install to MCC update an older SPV3 menu DLL left by a test install; 0.30 adds controller and mouse & keyboard presets in Settings (SPV3's layout and MCC's Halo: CE layouts, written to the Halo CE profile at launch); 0.29 stopped writing campaign-resume lines to initc.txt; 0.28 added the Install to MCC page.

`SPV3.4.exe` replaces the old SPV3 loader. One C# file (`Spv3Launcher.cs`), Windows Forms, .NET Framework 4 -
nothing to install on a normal Windows PC.

What it does before starting the game:
- writes the game settings to `initc.txt` (run by OpenSauce), Chimera's `chimera.bin` and OpenSauce's settings file;
- gives a new player the ready-made `SPV3` profile (`spv3_profile.sav`) and, with "SPV3 Controller Layout" on,
  registers the first connected controller and sets SPV3's button layout on every launch;
- sets the Windows graphics preference for `haloce.exe` when "High-Performance GPU" is on;
- starts `haloce.exe` with `-path <SPV3 folder>\profile`, so nothing is written to Documents.

Everything it reads and writes is listed in [`SECURITY.md`](../SECURITY.md).

Files: `Spv3Launcher.cs` (all the code), `spv3.ico`, `home.jpg`, `logo.png`, `controller.png` (pictures from the old
SPV3 loader), `spv3_profile.sav` (the template player profile). Build: run `build.bat`.
