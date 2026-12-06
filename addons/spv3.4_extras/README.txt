SPV3.4 Extras v0.36
===============================

(Formerly "SPV3 Sharp Text".)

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
     measures on its first launch (spv3.4_extras_limits.ini).

  4. Limits. More level triangles (32752) and objects (1024) drawn per frame, and more
     effects alive at once, for less pop-out in big scenes. [limits] in the ini.

  5. Sun size, anisotropic filtering (x16) and Halo PC crash fixes. [fixes] in the ini.

  6. CEnshine model shaders. OpenSauce's shader files (shaders folder) carry CEnshine's
     fixed environment-on-object shaders (fog, fades, cube map alpha). They read Halo's
     colours from slots OpenSauce doesn't use, which this DLL fills in; if you remove the
     DLL, also put back the .cl_bak copies of the shader files and dinput8.dll.

  7. Continue for any map. Halo only remembers checkpoints for its 10 original
     levels (and mistakes spv3a10 for a10). Each map now gets its own number, so the
     stock Continue button / load_saved_game resumes any SPV3 map. [campaign] in the ini.

  8. Precision. Keeps Halo's double-precision maths when Direct3D starts (stops geometry
     jittering/flickering far from a map's origin) and applies the decal z-bias slope
     fix everywhere. [precision] in the ini.

  9. Controller. Halo PC's gamepad support has working aim assist turned off, no real
     deadzone and digital-only movement. [controller] in the ini turns aim assist on
     (while you aim with the stick), adds a stick deadzone and makes the movement
     threshold configurable. [mouse] can turn off Halo's extra mouse acceleration.

 10. Ragdolls (test). [ragdoll] in the ini. When a biped dies its bones become a small
     physics skeleton (bone lengths kept, torso rigid, joints can't fold through
     themselves) that falls and collides with the level using Halo's own collision test.
     Bodies settle after a few seconds and stay where they lie.

 11. Controller button pictures. While you play with a controller, prompts like
     "Hold [X] to pick up" draw the bound button's picture from the HUD's button icons
     (as the Xbox version does) instead of Halo PC's "Button 3" text. [controller] in the ini.

Files (all in controls)
  spv3.4_extras.dll, spv3.4_extras.ini, QTypePro-CondBook.ttf,
  spv3_hires\counter_number_schematics.shb

Remove
  Delete spv3.4_extras.dll from "controls" (or set enabled=0 in the ini).

Test
  The \ | key switches everything on/off in game (toggle_key in the ini). The log is
  controls\spv3.4_extras.log.

Making more high-res bitmaps (e.g. pickup icons)
  python make_hires_sprites.py <tag.bitmap> <source.ai> <tag path> <out.shb> 8
  Works for sprite-sheet bitmaps whose source uses Halo's blue-line cell layout.

Safety
  Only works on Halo CE 1.0.10; it checks the game's code first and does nothing
  if anything doesn't match (the log says why). Nothing on disk is modified.

Source
  spv3_extras.c and build.sh (clang + lld-link, no Windows SDK needed).
