# What SPV3.4 changes in other people's files

SPV3.4 ships a few files that started life as someone else's program. This page lists every change we
made to them, byte for byte, and the `patches/` scripts rebuild each shipped file from the original and
check the result against the hash of the file in the release. If the hashes match, the shipped file
contains nothing beyond what is written here.

We do not put other people's programs in this repository. You need your own copy of the originals
(Halo Custom Edition 1.0.10 and OpenSauce) to run the scripts. Python 3 is all they need.

## 1. `haloce.exe` (Halo Custom Edition 1.0.10) -> shipped as `haloce.exe`

| | SHA-256 |
|---|---|
| original `haloce.exe` (2,404,352 bytes) | `363c65dd97d414f3cb867c1bf13dfa67c99f938094d856f6706f954aa9b60403` |
| SPV3.4 `haloce.exe` (2,408,448 bytes) | `15a7f56213e9b2156dba5fdba0de50d4eb1c7efb74e39b9d27bed094e621db5b` |

Script: `patches/patch_haloce_gpu.py`

* Adds one 4 KB data section, `.gpu`, at the end of the file. It holds two exported values,
  `NvOptimusEnablement = 1` and `AmdPowerXpressRequestHighPerformance = 1`. NVIDIA and AMD laptop drivers
  read these to run a game on the fast graphics chip instead of the built-in one.
* Updates the PE header to match: section count, image size, export table address and the new section's
  header (17 bytes).
* No game code or data is changed, and nothing new runs: the section is data only (readable, not executable).

## 2. `dinput8.dll` (OpenSauce for Halo CE, Kornner Studios, GPLv3) -> shipped as `dinput8.dll`

| | SHA-256 |
|---|---|
| OpenSauce `dinput8.dll` as installed for SPV3.3 (1,113,088 bytes) | `437d1aa11fd8a82da1d49339c7c9b750ef81fba01e219954cdc882a91c593761` |
| SPV3.4 `dinput8.dll` (same size) | `c5ffbbfca526fd81afbe472e667dfe42896595f2d5bb61caf3ea752d9323e06c` |

Script: `patches/patch_opensauce_dinput8.py`. Every change replaces bytes with the same number of bytes;
the file size does not change.

| File offset | What | Before | After |
|---|---|---|---|
| 0x100093, 0x100146, 0x1001F7 | OpenSauce checks its three shader files (`shaders\EffectCollection_ps_2_a.enc`, `..._ps_2_b.enc`, `vsh_OS.enc`) by MD5. These are the MD5s of the CEnshine-fixed shader files SPV3 ships. | stock MD5s | new MD5s |
| 0x1002BD, 0x100360, 0x100402 | Where OpenSauce looks for `pp_shaders.shd`, `gbuffer_shaders.shd` and `OpenSauceUI.pak`. The stock DLL looks in `C:\ProgramData\Kornner Studios\Halo CE\`, which is why OpenSauce needed an installer. SPV3.4 keeps them in the game folder. | `\t\t\t<Path>$(CommonAppData)` | `<Path>$(WorkingDirectory)` |
| 0x34786, 0x34B86 | OpenSauce settings menu key (main menu / in game): F7 conflicted with SPV3 controls. | `07` (F7) | `59` (numpad \*) |
| 0x348DF, 0x348E4 | The "OpenSauce" bar along the bottom of the main menu: not loaded / not shown. | `02` | `00` |
| 0xD4690, 0xD4948 | OpenSauce's two web addresses at `os.halomods.com` (update check, list of map download servers). | the addresses | zeros |
| 0x08130 | Length of the update address. | `6A 34` | `6A 00` |
| 0x60226, 0x673EF | The two requests that used those addresses always take OpenSauce's own "no address" path, so nothing is sent even if an old address is saved in `OS_Settings.User.xml`. | `0F 84 89 00 00 00`, `0F 45 CA` | `90 E9 89 00 00 00`, `8B CA 90` |

OpenSauce's source code is public (GPLv3): <https://github.com/yumiris/OpenSauce>. The three data files
SPV3.4 keeps in the game folder come unchanged from that repository
(`shared/Resources/Halo1_CE/HCE_CommonData`).

## 3. OpenSauce shader files (`shaders\*.enc`)

These are OpenSauce's shader files (Kornner Studios, GPLv3; source:
<https://github.com/yumiris/OpenSauce>) with the shader fixes from **CEnshine** by Sledmine, an open-source
project that restores Xbox-accurate rendering to Halo Custom Edition (HLSL source:
<https://github.com/Sledmine/censhine>). SPV3 then moves a few of their colour inputs to constant slots OpenSauce
doesn't use, which the SPV3.4 Extras DLL fills in; the script that does this is
`addons/spv3.4_extras/shader_constant_remap.py`. The unmodified files are kept in `controls\spv3_original_shaders\`.

Three CEnshine shaders have small fixes of ours: the main lightmap shader reads its alpha reference from a constant
OpenSauce doesn't overwrite, the bumped glass shader reads its reflection cube map from sampler 2 (where Halo binds it),
and the water reflection shader skips a fog input that Halo's vertex shaders don't send (Halo applies that fog itself).

## Not in this list

* **Chimera** (`controls\chimera.dll`, 2017 build) and **haloce_presence.dll** ship unchanged.
* **The MCC main-menu test pak** is an experiment that is not part of SPV3.4. Its script will be published
  if it ever ships.
* **SPV3's own DLLs** (SPV3.4 Extras, SPV3 Physics, SPV3 Public Test) are our code: their full source is in
  `addons/`, with the build scripts that make them.
