# Credits

SPV3.4 is made by the **SPV3 Team**. The code in this repository builds on the work of many people in the Halo
modding community. Thank you to all of them.

## Projects SPV3.4 builds on

| Project | By | What SPV3.4 uses | Licence |
|---|---|---|---|
| [OpenSauce](https://bitbucket.org/KornnerStudios/opensauce-release) | Kornner Studios, with code contributions from ChokingVictim | the engine extension SPV3 runs on (`dinput8.dll`, shaders, in-game settings) | GPL v3 |
| [CEnshine](https://github.com/Sledmine/censhine) | Sledmine, with MangoFizz (Composer), MrChromed, MarkMcFuzz, Mata and the c20 contributors | Xbox-accurate shader fixes in SPV3's shader files | none stated |
| [Chimera](https://github.com/SnowyMouse/chimera) | Kavawuvi / SnowyMouse and contributors | frame interpolation, frame-rate cap, fixes | GPL v3 |
| [DSOAL](https://github.com/kcat/dsoal) and [OpenAL Soft](https://github.com/kcat/openal-soft) | Chris Robinson and contributors | optional EAX 3D sound | LGPL |
| [Box3D](https://github.com/erincatto/box3d) | Erin Catto | physics engine inside SPV3 Physics | MIT |
| Halo CE Box3D physics mod | Halo CE Box3D contributors | ragdoll rigs and platform code for SPV3 Physics | MIT |
| [SPV3 Loader](https://github.com/HaloSPV3/SPV3.Loader) and [HXE](https://github.com/HaloSPV3/HXE) | Emilian "Miris" Roman, Noah "BinToss" Sherwin and the SPV3 loader contributors | the old launcher: its pictures (logo, background, controller drawing), the SPV3 controller layout, graphics presets, mission resume table, DOOM/Photo mode weapon positions (`doom.bin`, `photo.bin`) | zlib |
| SPV3 Discord Rich Presence (HCE.DRP) | giraffe and the SPV3 loader contributors | the original Discord status for SPV3, its Discord application and map pictures; SPV3 Discord Status replaces it with new code | - |
| [CrashRpt](https://crashrpt.sourceforge.net) | the CrashRpt project authors | crash reports (comes with OpenSauce) | New BSD |
| Ogg Vorbis | Xiph.Org Foundation | sound decoding (comes with Halo Custom Edition) | BSD-style |

Full licence texts and the list of every file that ships are in [`licenses/`](licenses/) -
start with [`licenses/THIRD_PARTY_NOTICES.txt`](licenses/THIRD_PARTY_NOTICES.txt).

## Halo

Halo: Combat Evolved (c) Microsoft Corporation. SPV3 was created under Microsoft's
["Game Content Usage Rules"](https://www.xbox.com/en-US/developers/rules) using assets from Halo: Combat Evolved and
other Halo games, and it is not endorsed by or affiliated with Microsoft. Halo Custom Edition by Gearbox Software.

## Tools

Parts of the code and documentation in this repository were written with the help of Claude (Anthropic), working
for the SPV3 Team. Every change was reviewed and tested by the team.
