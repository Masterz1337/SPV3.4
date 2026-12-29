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
  5. OpenSauce's two web addresses (os.halomods.com: update check, map download server list) are blanked and
     the two requests that used them are never sent.
"""
import hashlib, sys

STOCK_SHA256 = "437d1aa11fd8a82da1d49339c7c9b750ef81fba01e219954cdc882a91c593761"
RESULT_SHA256 = "c5ffbbfca526fd81afbe472e667dfe42896595f2d5bb61caf3ea752d9323e06c"

URL_UPDATE = b"http://os.halomods.com/Halo1/CE/Halo1_CE_Version.xml"
URL_MAPS = b"http://os.halomods.com/Halo1/CE/MapDownload/Halo1_CE_MapDownloadMasterServers.xml"

PATCHES = [
    # 1. shader MD5s (inside the embedded XML file list at 0x100008)
    (0x100093, b"MD5>f28c04ba35ddfd604003a4da1f086386<", b"MD5>7ae1c017c43724394cb99e689f591901<"),  # EffectCollection_ps_2_a.enc
    (0x100146, b"MD5>33a976a2c63f34e074577b8aec7879ff<", b"MD5>8305f7d75b50f167913a4c8a86d0ac73<"),  # EffectCollection_ps_2_b.enc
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
    # 5. no contact with os.halomods.com
    (0x08130, b"\x6A\x34", b"\x6A\x00"),                                            # update address: length 52 -> 0
    (0xD4690, URL_UPDATE, bytes(len(URL_UPDATE))),                                  # update address: blanked
    (0xD4948, URL_MAPS, bytes(len(URL_MAPS))),                                      # map server list address: blanked
    (0x60226, b"\x0F\x84\x89\x00\x00\x00", b"\x90\xE9\x89\x00\x00\x00"),              # update check: always take "no address" (an old
                                                                                    # address can be saved in OS_Settings.User.xml)
    (0x673EF, b"\x0F\x45\xCA", b"\x8B\xCA\x90"),                                      # map server list: address always empty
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
