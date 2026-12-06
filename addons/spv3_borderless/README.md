# SPV3 Borderless

`controls\spv3_borderless.dll` lets Halo Custom Edition 1.0.10 run in a frameless window at the screen's own
resolution (Display Mode "Borderless" in the launcher). It does nothing unless the launcher started the game in that
mode (environment variable `SPV3_BORDERLESS=1`, set for the game only).

When active it changes three spots in Halo's code in memory before the window is made (nothing on disk): the window
style (no frame), and the two checks that would swap a desktop-sized window for 640 x 480. It also tells Windows the
game handles display scaling itself. Each spot is checked against Halo 1.0.10's original bytes first; the addresses
and bytes are listed at the top of `spv3_borderless.c`. It writes `controls\spv3_borderless.log`.

Build: `build.sh` (clang + lld-link, no Windows SDK).
