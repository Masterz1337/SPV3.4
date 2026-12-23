# SPV3.4 - source code and patches

SPV3 is a free campaign overhaul mod for Halo: Custom Edition. This repository holds the source of every
program the SPV3 team wrote for it, and the exact changes made to the programs it builds on, so anyone can
check what SPV3 runs on their PC.

| Folder | What |
|---|---|
| `launcher/` | `SPV3.4.exe`, the launcher and settings app (C#, .NET Framework 4, one file) and its build script |
| `addons/spv3.4_extras/` | SPV3.4 Extras: sharper text and HUD numbers, higher engine limits, crash fixes, Continue for every map, controller improvements (C, built with clang) |
| `addons/spv3.4_extras/physics/` | SPV3 Physics: ragdolls, built on Box3D (MIT licence, see its licence files) |
| `addons/spv3.4_extras/public_test/` | SPV3 Public Test: the tester tool (screenshots, on/off comparisons) |
| `addons/spv3_borderless/` | SPV3 Borderless: lets Halo run in a frameless window at the screen's own size (C, one small file) |
| `addons/spv3_discord/` | SPV3 Discord Status: your mission, difficulty and time played on your Discord profile (C, one small file) |
| `addons/sharp_text/` | SPV3 Sharp Text, the earlier version of SPV3.4 Extras. SPV3.4 ships an empty 1 KB `spv3_sharp_text.dll` in its place (it does nothing; it only replaces an old copy so it can't load) |
| `patches/` | scripts that rebuild the two files changed from other people's programs (`haloce.exe`, OpenSauce's `dinput8.dll`) and check them against the release - see `PATCHES.md` |
| `linux/` | the Steam Deck / Linux installer: one script that adds SPV3 to Steam with Proton and sets up Halo Custom Edition (see `linux/README.txt`) |
| `release/` | the file list and script that make the release zip, so you can see exactly what ships |
| `news.json` | the news line and update list the launcher reads (see `UPDATES.md`) |
| `UPDATES.md` | how the team posts news and updated files |
| `SECURITY.md` | everything SPV3's programs read, write and start on your PC |
| `CREDITS.md` | the people and projects SPV3.4 builds on |
| `licenses/` | licence texts and `THIRD_PARTY_NOTICES.txt`, the list of every component that ships |
| `RELEASE_HASHES.txt` | SHA-256 of every program file in the release |

## Not in this repository

Halo Custom Edition, OpenSauce, Chimera and SPV3's maps and game content belong to their owners and are not
included here. The release zip is published on the Releases page.

## Building

* Launcher: run `launcher\build.bat` on Windows (uses the C# compiler that comes with .NET Framework 4).
* DLLs: run each `build.sh` with clang and lld-link (LLVM 18). No Windows SDK is needed. The physics build
  downloads Box3D (MIT licence) at the commit it was written against.

The SPV3.4 Extras build gives the same machine code as the released DLL (checked; only data addresses differ). The launcher's compiler stamps each build
with a time and ID, so a home build of the launcher is never byte-identical; that's why release builds will
be made by GitHub Actions straight from this repository, with the build log public.

## Licence

SPV3's own code in this repository is under the MIT licence (see `LICENSE`). Halo, OpenSauce, Chimera, Box3D and
SPV3's game content keep their own licences and owners.
