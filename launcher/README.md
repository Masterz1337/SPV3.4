# SPV3.4 launcher

**Version note (2026-12-12):** the source here is launcher 0.27, the build testers have (built 2026-12-07; its fingerprint is in `RELEASE_HASHES.txt`). The next build, 0.27.1, adds a warning when the FOV is set above the calculated value and ignores a `profile\lastprof.txt` that points outside the SPV3 folder (an extracted copy of another folder could otherwise put the controller layout into the wrong profile); it will be published here when it goes out.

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
