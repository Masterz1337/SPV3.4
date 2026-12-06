r"""Rebuild SPV3.4's OpenSauce DLL (dinput8.dll) from the stock OpenSauce DLL.

Usage:  python patch_opensauce_dinput8.py <stock dinput8.dll> <output dinput8.dll>

Every change is a fixed-size byte replacement at a fixed offset. Before writing, the script checks
that the input is the expected stock file and that each spot holds the expected old bytes, and
afterwards it checks the output against the hash of the file SPV3.4 ships. No code is added.

Changes (see PATCHES.md for the reasons):
  1. Three shader checksums (OpenSauce checks its shader files by MD5) changed to the MD5s of the
     CEnshine-fixed shader files SPV3 ships in shaders\.
  2. Three data-file paths changed from $(CommonAppData) (C:\\ProgramData\\Kornner Studios\\Halo CE\\) to
     $(WorkingDirectory) (the game folder), so OpenSauce needs no installer.
  3. OpenSauce settings menu key F7 (0x07) -> numpad * (0x59), main menu and in game.
  4. The "OpenSauce" bar along the bottom of the main menu is not loaded.
"""
import hashlib, sys

STOCK_SHA256 = "437d1aa11fd8a82da1d49339c7c9b750ef81fba01e219954cdc882a91c593761"
RESULT_SHA256 = "d1c5fc34fff6cfc0084c3629d036361151e0130124a4a82b8dd0d6dcbac11f2f"

PATCHES = [
    # 1. shader MD5s (inside the embedded XML file list at 0x100008)
    (0x100093, b"MD5>f28c04ba35ddfd604003a4da1f086386<", b"MD5>7587cf227f39189cca1adf47a8bc0856<"),  # EffectCollection_ps_2_a.enc
    (0x100146, b"MD5>33a976a2c63f34e074577b8aec7879ff<", b"MD5>098686aaaac257e5dcfbf36a5e220a27<"),  # EffectCollection_ps_2_b.enc
    (0x1001F7, b"MD5>b96e6d97e076db701de0a172608e481d<", b"MD5>6e5000cca2533160eff01bd588857b77<"),  # vsh_OS.enc
    # 2. data-file paths: "\t\t\t<Path>$(CommonAppData)" -> "<Path>$(WorkingDirectory)" (same length: tabs dropped)
    (0x1002BD, b"\t\t\t<Path>$(CommonAppData)", b"<Path>$(WorkingDirectory)"),  # shaders\pp_shaders.shd
    (0x100360, b"\t\t\t<Path>$(CommonAppData)", b"<Path>$(WorkingDirectory)"),  # shaders\gbuffer_shaders.shd
    (0x100402, b"\t\t\t<Path>$(CommonAppData)", b"<Path>$(WorkingDirectory)"),  # OpenSauceUI.pak
    # 3. menu key: push 7 -> push 0x59
    (0x34785, b"\x6A\x07\x6A\x0F", b"\x6A\x59\x6A\x0F"),  # main-menu settings screen
    (0x34B85, b"\x6A\x07\x6A\x4F", b"\x6A\x59\x6A\x4F"),  # in-game settings screen
    # 4. bottom bar: its two "push 2" (load / show) -> "push 0"
    (0x348DE, b"\x6A\x02\x89\x4A\x04\x6A\x02", b"\x6A\x00\x89\x4A\x04\x6A\x00"),
]


def main(src, dst):
    data = bytearray(open(src, "rb").read())
    h = hashlib.sha256(data).hexdigest()
    if h != STOCK_SHA256:
        sys.exit("Input is not the expected stock OpenSauce dinput8.dll (sha256 %s)" % h)
    for off, old, new in PATCHES:
        assert len(old) == len(new)
        if data[off:off + len(old)] != old:
            sys.exit("Unexpected bytes at 0x%X" % off)
        data[off:off + len(new)] = new
        print("0x%06X  %s  ->  %s" % (off, old.hex(" "), new.hex(" ")))
    h = hashlib.sha256(data).hexdigest()
    open(dst, "wb").write(data)
    print("output sha256", h, "(matches SPV3.4)" if h == RESULT_SHA256 else "(DOES NOT match SPV3.4)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
