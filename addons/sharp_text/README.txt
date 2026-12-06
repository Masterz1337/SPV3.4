SPV3 Sharp Text v0.7
=================================

What it does
  1. Text. Halo CE draws every letter from a 640x480-sized font and stretches it.
     This DLL keeps Halo's layout, colours and shadows, but draws each letter from
     a high-resolution copy built at your screen's scale.
     - Fonts listed under [fonts] in the ini are rebuilt in memory from
       a TrueType font (QTypePro by default): its letter shapes and spacing, drawn from vector.
       Font tags on disk are not changed.
     - Other fonts are rebuilt from their own pixels with clean edges.
  2. Bitmaps. controls\spv3_hires\*.shb are high-res copies of HUD bitmaps
     (the HUD numbers, rendered at 8x from counter_number_schematics.ai). When
     Halo draws the original, the DLL hands the graphics card the high-res one.

  3. Particles. Raises Halo's 1024-particle limit (max_particles in the ini), the same
     way OpenSauce's particle upgrade did, sized to the free game-state memory the DLL
     measures on its first launch (spv3_sharp_text_particles.ini).

  4. Precision. Keeps Halo's double-precision maths when Direct3D starts (stops geometry
     jittering/flickering far from a map's origin) and applies the decal z-bias slope
     fix everywhere. [precision] in the ini.

Files (all in controls)
  spv3_sharp_text.dll, spv3_sharp_text.ini, QTypePro-CondBook.ttf,
  spv3_hires\counter_number_schematics.shb

Remove
  Delete spv3_sharp_text.dll from "controls" (or set enabled=0 in the ini).

Test
  The \ | key switches everything on/off in game (toggle_key in the ini). The log is
  controls\spv3_sharp_text.log.

Making more high-res bitmaps (e.g. pickup icons)
  python make_hires_sprites.py <tag.bitmap> <source.ai> <tag path> <out.shb> 8
  Works for sprite-sheet bitmaps whose source uses Halo's blue-line cell layout.

Safety
  Only works on Halo CE 1.0.10; it checks the game's code first and does nothing
  if anything doesn't match (the log says why). Nothing on disk is modified.

Source
  sharp_text.c and build.sh (clang + lld-link, no Windows SDK needed).
