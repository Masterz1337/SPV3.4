SPV3.4 ON STEAM DECK (and other Linux PCs with Steam)
=====================================================

You need: a Steam Deck (or Linux PC with Steam), the SPV3.4 download, and your Halo PC CD key
(not the CD itself). About 30 GB of free space.

1. Switch to Desktop Mode (Steam button > Power > Switch to Desktop).
2. Unzip the SPV3.4 download somewhere you'll keep it, for example /home/deck/Games/SPV3.4
   (or a folder on your SD card). Don't move the folder afterwards.
3. Open the folder's "linux" folder and double-click "Install SPV3 on Steam Deck".
   If it asks whether to run or trust it, choose Execute / Continue.
   (Or in Konsole:  bash "/home/deck/Games/SPV3.4/linux/install_steamdeck.sh")
4. Follow the window and its pop-up boxes. The first time it:
     - opens the download page for the Halo Custom Edition installer - save it to Downloads, then click Continue
       (or "Choose file..." if you saved it somewhere else; it waits as long as you need);
     - installs Protontricks (a free helper from Flathub) and one Windows library Halo's installer needs;
     - runs Halo Custom Edition's installer: type your CD key, keep the suggested folder, finish it.
   If Steam is open, it closes and reopens by itself while SPV3 is added to your library.
5. Go back to Gaming Mode. SPV3 is in your library under Non-Steam. Press Play: the SPV3 launcher opens
   (touchscreen and trackpads work), then press Play SPV3.

Good settings for the Deck: Resolution "Native" (1280 x 800), Display Mode "Full Screen", Frame Rate 60 FPS,
SPV3 Controller Layout ticked.

If something goes wrong:
  - Run the installer again - it's safe, it only redoes what's missing.
  - The installer writes linux/install_steamdeck_log.txt. In the launcher, Settings > Advanced > Write Test Report
    writes SPV3_test_report.txt; it says whether Proton and the OpenSauce launch option are active.
  - SPV3 needs the launch option  WINEDLLOVERRIDES="dinput8=n,b;dsound=n,b" %command%  (the installer sets it;
    check Steam > SPV3 > Properties > Launch Options).

What the installer changes: only files in your home folder - Steam's game list (shortcuts.vdf) and Proton
setting for SPV3 (config.vdf; both are backed up as *.spv3_backup), SPV3's pictures in Steam, and SPV3's own Proton
setup in steamapps/compatdata. It never asks for a password and installs nothing system-wide.
