#!/usr/bin/env bash
# SPV3.4 - Steam Deck / Linux installer. Written by Claude for the SPV3 Team, 2026-12-05.
#
# Run it once, in Desktop Mode, from the SPV3.4 folder you unzipped:
#   double-click "Install SPV3 on Steam Deck" in the linux folder,  or in Konsole:  bash linux/install_steamdeck.sh
#
# What it does (nothing outside your home folder, no root password):
#   1. finds Steam and a Proton version (asks Steam to install Proton Experimental if there is none);
#   2. closes Steam for a moment, adds "SPV3" to your Steam library as a non-Steam game that runs with Proton,
#      with the launch option OpenSauce needs (WINEDLLOVERRIDES="dinput8=n,b;dsound=n,b") and SPV3's pictures;
#   3. makes that game's Proton setup and, if Halo Custom Edition isn't installed in it yet, adds the one Windows
#      library Halo's installer needs (mfc42.dll, from Microsoft's Visual C++ 6 runtime) and runs Halo Custom
#      Edition's own installer, where you type your CD key;
#   4. starts Steam again if it was running before. Then play SPV3 from your library, in Gaming Mode or Desktop Mode.
# Running it again is safe: it updates the same Steam entry and skips what's already done.
# Changed 2026-12-12: every question and error is a desktop dialog box (kdialog or zenity) as well as text in the
# window, so it can't end unseen; it waits with Continue / Choose file... for the Halo Custom Edition installer instead
# of giving up; and it only restarts Steam if Steam was running, without this script's Proton settings in its way.
set -u
TITLE="SPV3.4 installer"

# Opened without a terminal window (e.g. the .sh double-clicked in the file manager)? Open one, so the steps show.
if [ ! -t 0 ] && [ -z "${SPV3_IN_TERMINAL:-}" ] && { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; }; then
  self="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
  for term in konsole xterm; do
    if command -v "$term" >/dev/null 2>&1; then
      SPV3_IN_TERMINAL=1 exec "$term" -e bash "$self" "$@"
    fi
  done
fi

say()  { printf '\n\033[1;36m%s\033[0m\n' "$*"; }
warn() { printf '\033[1;33m%s\033[0m\n' "$*"; }

# Dialog boxes: kdialog (KDE, as on the Steam Deck's desktop), else zenity, else questions in the terminal window.
GUI=""
if [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; then
  if command -v kdialog >/dev/null 2>&1; then GUI=kdialog; elif command -v zenity >/dev/null 2>&1; then GUI=zenity; fi
fi
msg_info() {   # msg_info "text"
  case "$GUI" in
    kdialog) kdialog --title "$TITLE" --msgbox "$1" >/dev/null 2>&1 ;;
    zenity)  zenity --info --title="$TITLE" --width=460 --text="$1" >/dev/null 2>&1 ;;
    *)       [ -t 0 ] && read -r -p "$1 (press Enter) " _ ;;
  esac
}
msg_error() {
  case "$GUI" in
    kdialog) kdialog --title "$TITLE" --error "$1" >/dev/null 2>&1 ;;
    zenity)  zenity --error --title="$TITLE" --width=460 --text="$1" >/dev/null 2>&1 ;;
  esac
}
# ask_continue "text" ["Continue" label]: 0 = Continue, 1 = Cancel
ask_continue() {
  local ok="${2:-Continue}"
  case "$GUI" in
    kdialog) kdialog --title "$TITLE" --yes-label "$ok" --no-label "Cancel" --yesno "$1" >/dev/null 2>&1; return $? ;;
    zenity)  zenity --question --title="$TITLE" --width=460 --ok-label="$ok" --cancel-label="Cancel" --text="$1" >/dev/null 2>&1; return $? ;;
    *)       [ -t 0 ] || return 1
             local a; read -r -p "$1
Press Enter for $ok, or type c then Enter to cancel: " a; [ "$a" != "c" ] && [ "$a" != "C" ]; return $? ;;
  esac
}
# ask_installer "text": prints continue / choose / cancel
ask_installer() {
  local r
  case "$GUI" in
    kdialog) kdialog --title "$TITLE" --yes-label "Continue" --no-label "Choose file..." --cancel-label "Cancel" --yesnocancel "$1" >/dev/null 2>&1
             r=$?; case $r in 0) echo continue;; 1) echo choose;; *) echo cancel;; esac ;;
    zenity)  local out; out="$(zenity --question --title="$TITLE" --width=480 --ok-label="Continue" --cancel-label="Cancel" --extra-button="Choose file..." --text="$1" 2>/dev/null)"
             r=$?; if [ "$out" = "Choose file..." ]; then echo choose; elif [ $r -eq 0 ]; then echo continue; else echo cancel; fi ;;
    *)       if [ -t 0 ]; then local a; read -r -p "$1
Press Enter to continue, or type c then Enter to cancel: " a; if [ "$a" = "c" ] || [ "$a" = "C" ]; then echo cancel; else echo continue; fi
             else echo cancel; fi ;;
  esac
}
pick_file() {   # prints the chosen file (empty if none)
  case "$GUI" in
    kdialog) kdialog --title "Choose halocesetup_en_1.00.exe" --getopenfilename "$HOME/Downloads" "*.exe *.EXE|Windows programs" 2>/dev/null ;;
    zenity)  zenity --file-selection --title="Choose halocesetup_en_1.00.exe" --filename="$HOME/Downloads/" --file-filter="Windows programs | *.exe *.EXE" 2>/dev/null ;;
  esac
}
die() {
  printf '\n\033[1;31m%s\033[0m\n' "$*"
  msg_error "$*

The details are in linux/install_steamdeck_log.txt in your SPV3 folder."
  [ -t 0 ] && read -r -p "Press Enter to close." _
  exit 1
}

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SPV="$(cd "$HERE/.." && pwd)"
LOG="$HERE/install_steamdeck_log.txt"
exec > >(tee "$LOG") 2>&1
say "SPV3.4 for Steam Deck / Linux"
echo "SPV3 folder: $SPV"
[ -f "$SPV/SPV3.4.exe" ] && [ -f "$SPV/haloce.exe" ] || die "SPV3.4.exe / haloce.exe not found in $SPV. Unzip the whole SPV3.4 download first, then run this from its linux folder."
command -v python3 >/dev/null || die "python3 is missing (it is part of SteamOS; on other Linux systems install python3)."

# ---- 1. Steam and Proton
STEAM=""
for d in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
  [ -d "$d/steamapps" ] && { STEAM="$(cd "$d" && pwd -P)"; break; }
done
echo "Dialogs: ${GUI:-none (questions in this window)}"
[ -n "$STEAM" ] || die "Steam was not found. Install Steam, sign in once, then run this again."
echo "Steam: $STEAM"

LIBS="$(python3 - "$STEAM" <<'PY'
import re,sys,os
s=sys.argv[1]; out=[s]
try:
    t=open(os.path.join(s,'steamapps','libraryfolders.vdf'),encoding='utf-8',errors='replace').read()
    out+= [p.replace('\\\\','\\') for p in re.findall(r'"path"\s+"([^"]+)"',t)]
except Exception: pass
seen=[]
for p in out:
    if p not in seen and os.path.isdir(os.path.join(p,'steamapps','common')): seen.append(p)
print('\n'.join(seen))
PY
)"
PROTON_DIR=""; TOOL=""
for want in "Proton - Experimental:proton_experimental" "Proton 10.0:proton_10" "Proton 9.0 (Beta):proton_9" "Proton 9.0:proton_9" "Proton 8.0:proton_8"; do
  name="${want%%:*}"; tool="${want##*:}"
  while IFS= read -r lib; do
    [ -x "$lib/steamapps/common/$name/proton" ] && { PROTON_DIR="$lib/steamapps/common/$name"; TOOL="$tool"; break 2; }
  done <<< "$LIBS"
done
if [ -z "$PROTON_DIR" ]; then
  warn "No Proton found. Steam will now install Proton Experimental (free, from Valve)."
  steam "steam://install/1493710" >/dev/null 2>&1 &
  msg_info "Steam is installing Proton Experimental (free, from Valve), which SPV3 needs.

When Steam has finished downloading it, run \"Install SPV3 on Steam Deck\" again."
  echo "When Steam has finished downloading Proton Experimental, run this installer again."
  exit 1
fi
echo "Proton: $PROTON_DIR ($TOOL)"
WINEBIN="$PROTON_DIR/files/bin"; [ -d "$WINEBIN" ] || WINEBIN="$PROTON_DIR/dist/bin"

# ---- 2. close Steam, add the SPV3 entry (shortcut, Proton, launch options, pictures)
STEAM_WAS_RUNNING=0
if pgrep -x steam >/dev/null || pgrep -x steamwebhelper >/dev/null; then
  STEAM_WAS_RUNNING=1
  say "Closing Steam for a moment (it can't be open while its game list is changed)..."
  steam -shutdown >/dev/null 2>&1
  for i in $(seq 1 60); do pgrep -x steam >/dev/null || break; sleep 1; done
  pgrep -x steam >/dev/null && die "Steam did not close. Exit Steam yourself (Steam menu > Exit), then run this again."
fi

APPID="$(python3 - "$STEAM" "$SPV" "$TOOL" <<'PY'
import os,sys,struct,zlib,re,shutil,glob
steam,spv,tool=sys.argv[1:4]
exe='"%s"'%os.path.join(spv,'SPV3.4.exe'); name='SPV3'
appid=(zlib.crc32((exe+name).encode())&0xffffffff)|0x80000000        # same rule Steam uses for non-Steam games
signed=appid-(1<<32)
opts='WINEDLLOVERRIDES="dinput8=n,b;dsound=n,b" %command%'
art=os.path.join(spv,'linux','art')

# binary VDF (shortcuts.vdf)
def rd(b,i):
    d={}
    while True:
        t=b[i]; i+=1
        if t==8: return d,i
        e=b.index(b'\0',i); k=b[i:e].decode('utf-8','replace'); i=e+1
        if t==0: v,i=rd(b,i)
        elif t==1: e=b.index(b'\0',i); v=b[i:e].decode('utf-8','replace'); i=e+1
        elif t==2: v=struct.unpack_from('<i',b,i)[0]; i+=4
        else: raise ValueError('vdf type %d'%t)
        d[k]=v
def wr(d):
    o=b''
    for k,v in d.items():
        kb=k.encode()+b'\0'
        if isinstance(v,dict): o+=b'\0'+kb+wr(v)+b'\x08'
        elif isinstance(v,int): o+=b'\x02'+kb+struct.pack('<i',v)
        else: o+=b'\x01'+kb+str(v).encode()+b'\0'
    return o

users=[u for u in glob.glob(os.path.join(steam,'userdata','*')) if os.path.basename(u).isdigit() and os.path.basename(u)!='0']
if not users: sys.exit('no Steam user found (sign in to Steam once first)')
for u in users:
    cfg=os.path.join(u,'config'); os.makedirs(cfg,exist_ok=True)
    p=os.path.join(cfg,'shortcuts.vdf'); sc={}
    if os.path.exists(p):
        b=open(p,'rb').read()
        shutil.copyfile(p,p+'.spv3_backup')
        try: top,_=rd(b,0); sc=top.get('shortcuts',{})
        except Exception: sc={}
    keep=[v for v in sc.values() if not (isinstance(v,dict) and (v.get('AppName')==name or v.get('appname')==name))]
    icon=os.path.join(art,'icon.png') if os.path.exists(os.path.join(art,'icon.png')) else os.path.join(spv,'SPV3.4.exe')
    keep.append({'appid':signed,'AppName':name,'Exe':exe,'StartDir':'"%s"'%spv,'icon':icon,'ShortcutPath':'',
                 'LaunchOptions':opts,'IsHidden':0,'AllowDesktopConfig':1,'AllowOverlay':1,'OpenVR':0,'Devkit':0,
                 'DevkitGameID':'','DevkitOverrideAppID':0,'LastPlayTime':0,'FlatpakAppID':'','tags':{}})
    out={'shortcuts':{str(i):v for i,v in enumerate(keep)}}
    open(p,'wb').write(wr(out)+b'\x08')
    # library pictures (the old SPV3 loader's art, as it is)
    g=os.path.join(cfg,'grid'); os.makedirs(g,exist_ok=True)
    for src,dst in (('home.jpg','%d.jpg'%appid),('home.jpg','%d_hero.jpg'%appid),('logo.png','%d_logo.png'%appid)):
        s=os.path.join(art,src)
        if os.path.exists(s): shutil.copyfile(s,os.path.join(g,dst))
    # Steam Input layout for SPV3 on the Deck: Steam's own "Gamepad with Mouse Trackpad" template - the game still gets
    # the gamepad, and the right trackpad moves the mouse (launcher, menus). Steam reads this when it starts. A layout
    # the player made or downloaded for SPV3 is kept; only a template choice (or none) is replaced.
    cs=os.path.join(steam,'steamapps','common','Steam Controller Configs',os.path.basename(u),'config')
    os.makedirs(cs,exist_ok=True)
    cp=os.path.join(cs,'configset_controller_neptune.vdf')
    want='\t"%s"\n\t{\n\t\t"template"\t\t"controller_neptune_gamepad+mouse.vdf"\n\t}\n'%name.lower()
    ct=open(cp,encoding='utf-8',errors='replace').read() if os.path.exists(cp) else ''
    m2=re.search(r'\n[ \t]*"%s"\s*\{([^{}]*)\}[ \t]*'%re.escape(name.lower()),ct,re.I)
    if m2 and '"template"' not in m2.group(1):
        print('Steam Input: your own SPV3 controller layout is kept',file=sys.stderr)
    else:
        if m2: ct=ct[:m2.start()]+ct[m2.end():]
        if '{' in ct:
            shutil.copyfile(cp,cp+'.spv3_backup')
            i=ct.index('{')+1
            ct=ct[:i]+'\n'+want+ct[i:].lstrip('\r\n')
        else:
            ct='"controller_config"\n{\n'+want+'}\n'
        open(cp,'w',encoding='utf-8').write(ct)
        print('Steam Input: SPV3 set to "Gamepad with Mouse Trackpad"',file=sys.stderr)

# Proton for this game (config.vdf, text VDF)
c=os.path.join(steam,'config','config.vdf')
t=open(c,encoding='utf-8',errors='replace').read() if os.path.exists(c) else ''
entry='\t\t\t\t\t"%d"\n\t\t\t\t\t{\n\t\t\t\t\t\t"name"\t\t"%s"\n\t\t\t\t\t\t"config"\t\t""\n\t\t\t\t\t\t"priority"\t\t"250"\n\t\t\t\t\t}\n'%(appid,tool)
t=re.sub(r'\t*"%d"\s*\{[^{}]*\}\n?'%appid,'',t)                          # an older SPV3 entry
m=re.search(r'"CompatToolMapping"\s*\{\n',t)
if m:
    shutil.copyfile(c,c+'.spv3_backup')
    t=t[:m.end()]+entry+t[m.end():]; open(c,'w',encoding='utf-8').write(t); print(appid)
else:
    print(str(appid)+' NOMAP')
PY
)" || die "Could not add SPV3 to Steam: $APPID"
NOMAP=0; case "$APPID" in *NOMAP) NOMAP=1; APPID="${APPID%% *}";; esac
echo "Steam entry: SPV3 (id $APPID)"

# ---- 3. the Proton setup for this game, and Halo Custom Edition inside it
COMPAT="$STEAM/steamapps/compatdata/$APPID"
mkdir -p "$COMPAT"
export STEAM_COMPAT_DATA_PATH="$COMPAT" STEAM_COMPAT_CLIENT_INSTALL_PATH="$STEAM" SteamAppId="$APPID" SteamGameId="$APPID"
export WINEPREFIX="$COMPAT/pfx"   # so "wineserver -w" really waits for programs in SPV3's Proton setup
if [ ! -f "$COMPAT/pfx/system.reg" ]; then
  say "Making the Proton setup for SPV3 (first time only, about a minute)..."
  "$PROTON_DIR/proton" run wineboot -u >/dev/null 2>&1
fi
[ -f "$COMPAT/pfx/system.reg" ] || die "Proton could not make its setup. See $LOG"

ce_installed() { grep -qi 'Microsoft Games\\\\Halo CE\]' "$COMPAT/pfx/system.reg"; }
if ce_installed; then
  say "Halo Custom Edition is already installed for SPV3."
else
  say "Halo Custom Edition needs to be installed once (you need your Halo PC CD key - not the CD itself)."
  CE_PAGE="https://www.mediafire.com/file/b2bdq7f1odc9d0w/halocesetup_en_1.00.exe/file"
  # the newest finished halocesetup*.exe in Downloads (or one folder down), on the Desktop or in the SPV3 folder;
  # a file a browser is still writing (an empty placeholder, or one with a .part / .crdownload next to it) doesn't count
  find_installer() {
    local f
    ls -t "$HOME"/Downloads/halocesetup*.exe "$HOME"/Downloads/*/halocesetup*.exe "$HOME"/Desktop/halocesetup*.exe "$SPV"/halocesetup*.exe 2>/dev/null |
    while IFS= read -r f; do
      [ -s "$f" ] || continue
      [ -e "$f.part" ] || [ -e "$f.crdownload" ] && continue
      echo "$f"; break
    done
  }
  still_downloading() { ls "$HOME"/Downloads/halocesetup*.exe.part "$HOME"/Downloads/halocesetup*.exe.crdownload "$HOME"/Downloads/*.crdownload 2>/dev/null | head -n1; }
  INST="$(find_installer)"
  if [ -z "$INST" ]; then
    echo "Opening the download page for the Halo Custom Edition installer (halocesetup_en_1.00.exe)..."
    xdg-open "$CE_PAGE" >/dev/null 2>&1 &
    note="The Halo Custom Edition installer (halocesetup_en_1.00.exe) is needed once.

1. Its download page has opened in your web browser. Download it and save it to your Downloads folder.
2. When the download has finished, click Continue.

Saved it somewhere else? Click \"Choose file...\" and pick it."
    while [ -z "$INST" ]; do
      case "$(ask_installer "$note")" in
        continue) INST="$(find_installer)"
                  if [ -z "$INST" ]; then
                    if [ -n "$(still_downloading)" ]; then
                      note="The installer is still downloading. Wait until your browser says it has finished, then click Continue."
                    else
                      note="halocesetup_en_1.00.exe isn't in your Downloads folder yet.

Download it from the page that opened in your browser (open it again here: $CE_PAGE), save it to Downloads, then click Continue. Or click \"Choose file...\" if you saved it somewhere else."
                    fi
                  fi ;;
        choose)   f="$(pick_file)"
                  if [ -n "$f" ] && [ -s "$f" ]; then INST="$f"
                  elif [ -n "$f" ]; then note="That file is empty (maybe still downloading). Pick halocesetup_en_1.00.exe once it has finished downloading."
                  fi ;;
        *)        die "Cancelled. Run \"Install SPV3 on Steam Deck\" again when you have halocesetup_en_1.00.exe - everything done so far is kept." ;;
      esac
    done
  fi
  echo "Installer: $INST"

  # Halo's installer loads PidGen.dll, which needs Microsoft's mfc42.dll - Proton doesn't have it ("Cannot load
  # PidGen.dll"). Get it from Microsoft's own Visual C++ 6 runtime package (the same file winetricks uses), check its
  # fingerprint, and unpack only mfc42.dll into SPV3's Proton setup. Nothing is installed system-wide.
  SYS32="$COMPAT/pfx/drive_c/windows/syswow64"; [ -d "$SYS32" ] || SYS32="$COMPAT/pfx/drive_c/windows/system32"
  if [ ! -f "$SYS32/mfc42.dll" ]; then
    say "Adding mfc42.dll, the Windows library Halo's installer needs..."
    TOOLS="$HERE/tools"; mkdir -p "$TOOLS"
    VC6="$TOOLS/VC6RedistSetup_deu.exe"
    VC6_SHA=c2eb91d9c4448d50e46a32fecbcc3b418706d002beab9b5f4981de552098cee7
    if [ ! -f "$VC6" ] || ! echo "$VC6_SHA  $VC6" | sha256sum -c --status; then
      curl -L --fail --retry 3 -o "$VC6" "https://download.microsoft.com/download/vc60pro/Update/2/W9XNT4/EN-US/VC6RedistSetup_deu.exe" \
        || warn "Could not download Microsoft's Visual C++ 6 runtime."
    fi
    if [ -f "$VC6" ] && echo "$VC6_SHA  $VC6" | sha256sum -c --status; then
      X="$COMPAT/pfx/drive_c/spv3_vc6"; rm -rf "$X"; mkdir -p "$X"
      "$PROTON_DIR/proton" run "$VC6" '/T:C:\spv3_vc6' /C /Q
      "$WINEBIN/wineserver" -w 2>/dev/null
      VCR="$(find "$X" -maxdepth 1 -iname vcredist.exe | head -n1)"
      if [ -n "$VCR" ]; then
        "$PROTON_DIR/proton" run 'C:\spv3_vc6\vcredist.exe' '/T:C:\spv3_vc6\dlls' /C /Q
        "$WINEBIN/wineserver" -w 2>/dev/null
      fi
      MFC="$(find "$X" -iname mfc42.dll | head -n1)"
      [ -n "$MFC" ] && cp -f "$MFC" "$SYS32/mfc42.dll"
      rm -rf "$X"
    else
      warn "The downloaded file didn't match Microsoft's original, so it was not used."
    fi
  fi
  if [ ! -f "$SYS32/mfc42.dll" ]; then
    warn "mfc42.dll is still missing - trying Protontricks (free, from Flathub) instead..."
    flatpak info com.github.Matoking.protontricks >/dev/null 2>&1 || flatpak install --user -y flathub com.github.Matoking.protontricks
    flatpak override --user --filesystem="$STEAM" com.github.Matoking.protontricks >/dev/null 2>&1
    flatpak run com.github.Matoking.protontricks --no-bwrap "$APPID" -q mfc42
  fi
  [ -f "$SYS32/mfc42.dll" ] || die "Couldn't add mfc42.dll, so Halo's installer would fail with 'Cannot load PidGen.dll'. Send linux/install_steamdeck_log.txt to the SPV3 team."
  echo "mfc42.dll: in place"

  say "Starting Halo Custom Edition's installer. Type your CD key, keep the suggested folder, and finish it."
  "$PROTON_DIR/proton" run "$INST"
  "$WINEBIN/wineserver" -w 2>/dev/null
  # Halo's installer can hand over to a second window and return early, so don't give up straight away: wait for the
  # player to finish it, then check again.
  for try in 1 2 3; do
    ce_installed && break
    warn "Halo Custom Edition isn't finished installing yet."
    ask_continue "Halo Custom Edition isn't finished installing yet.

Finish Halo's installer window (type your CD key, keep the suggested folder, click through to the end), then click Continue." \
      || die "Cancelled. Run \"Install SPV3 on Steam Deck\" again to finish installing Halo Custom Edition."
    "$WINEBIN/wineserver" -w 2>/dev/null
  done
  ce_installed || die "Halo Custom Edition doesn't seem to be installed. Run this again to retry. (Log: $LOG)"
  say "Halo Custom Edition installed."
fi

# ---- 4. done
say "SPV3 is in your Steam library."
[ "$NOMAP" = 1 ] && warn "One manual step: in Steam, right-click SPV3 > Properties > Compatibility, tick 'Force the use of...' and choose $TOOL."
echo "Tips: in Gaming Mode the touchscreen and trackpads work in the launcher. Leave 'SPV3 Controller Layout' ticked in the"
echo "launcher: every launch it puts the Steam Deck's controls (through Steam Input) into your profile with the SPV3 layout,"
echo "and removes any other controller. Steam's controller layout for SPV3 is set to 'Gamepad with Mouse Trackpad':"
echo "the right trackpad is the mouse (press it to click) in the launcher and Halo's menus."
echo "Steam Deck screen: Settings > Resolution 'Native' (1280 x 800), Display Mode Full Screen."
# Start Steam again only if this script closed it. Without this script's Proton settings (SteamAppId and the
# others above), so Steam doesn't start up as if it were inside the SPV3 game, and detached from this window.
if [ "$STEAM_WAS_RUNNING" = 1 ]; then
  say "Starting Steam again..."
  env -u STEAM_COMPAT_DATA_PATH -u STEAM_COMPAT_CLIENT_INSTALL_PATH -u SteamAppId -u SteamGameId -u WINEPREFIX \
    setsid steam >/dev/null 2>&1 < /dev/null &
  done_note="SPV3 is in your Steam library (under Non-Steam). Steam is starting again."
else
  done_note="SPV3 is in your Steam library (under Non-Steam). Open Steam, or go back to Gaming Mode, to play."
fi
[ "$NOMAP" = 1 ] && done_note="$done_note

One manual step: in Steam, right-click SPV3 > Properties > Compatibility, tick 'Force the use of...' and choose $TOOL."
msg_info "$done_note"
[ -t 0 ] && read -r -p "Press Enter to close. " _
