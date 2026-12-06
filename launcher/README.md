# SPV3.4 launcher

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
