# Posting news and updated files for SPV3.4

The SPV3.4 launcher reads one file from this repository, [`news.json`](news.json), every time it opens. It uses it to:

* show the **news line** on its home screen, and
* compare the player's SPV3 files with the **files** listed there and show the result in the **UPDATES bar**
  under the news. When files differ, the bar offers two buttons:
  * **Review / install manually** - the list of files, where each one goes, and their download pages.
  * **Install automatically** - first lists every file, its size, where it comes from and the full path it will be
    installed to; when the player clicks Install it downloads them, checks each against its `sha256`, and only then
    puts them in place (old files are kept in `_update_backup\` in the SPV3 folder).

Nothing is downloaded unless the player clicks one of those buttons.
Small files go on this repository's **Releases** page; big map files go on **MediaFire**.

---

## A. Post a news message (2 minutes)

1. Open [`news.json`](news.json) on GitHub and click the **pencil** (Edit this file).
2. Change the text after `"message":` - keep the quotes around it.
   * To make the news line open a page when clicked, put the address in `"message_link":` (or leave it `""`).
3. Click **Commit changes...**, then **Commit changes** again.
4. Open the launcher: the new message is in the NEWS bar. (If GitHub is busy the launcher may show the previous
   message for up to 5 minutes.)

---

## B. Release updated files

### 1. Get the files ready

Put the updated files where they belong in your SPV3.4 folder (the same place they go on a player's PC,
e.g. `maps\a10.map`, `controls\spv3.4_extras.dll`, `SPV3.4.exe`).

### 2. Get their news.json lines

Select the updated files in Explorer and **drag them onto `_claude_spv3_news_entry.bat`** (in the SPV3.4 folder).
It shows one line per file, already copied to the clipboard (and saved in `_claude_spv3_news_entry.txt`), like:

```
    { "path": "maps/a10.map", "sha256": "3f2a...c91e", "size": 187654321, "url": "" }
```

`sha256` is the file's fingerprint: never type or change it by hand - always make it with the .bat.

### 3. Upload the small files to GitHub

Anything up to about 100 MB (the launcher, DLLs, small maps):

1. On the repository page, click **Releases**, then **Draft a new release**.
2. **Choose a tag:** type a new version, e.g. `v3.4.1`, and click *Create new tag*.
3. **Release title:** e.g. `SPV3.4.1 - fixes for The Pillar of Autumn`. In the description, list what changed and
   **which folder each file goes in** (GitHub shows all files in one list, without folders).
4. Drag the files into **Attach binaries**, wait for them to finish uploading, then click **Publish release**.

For these files leave `"url": ""` in their lines. The launcher sends manual players to the newest release, and
**Install automatically** downloads the file **with the same name** from the newest release - so attach files to the
latest release with their exact names. (Two files with the same name in different folders: give one of them its own
`"url"`, the file's download link from the release page.)

### 3b. Or keep small files in this repository

Instead of a release, a small file can go in [`updates/`](updates/README.md): one dated folder per update, laid out
like the SPV3 folder (e.g. `updates/2026-12-14/controls/spv3.4_extras.dll`). Give its line the raw link as its
`"url"`: `https://raw.githubusercontent.com/Masterz1337/SPV3.4/main/updates/2026-12-14/controls/spv3.4_extras.dll`.

### 4. Upload the big map files to MediaFire

1. Upload the map to the SPV3 MediaFire account.
2. Open the file's MediaFire page and copy its address (`https://www.mediafire.com/file/...`).
3. Paste it into that file's line: `"url": "https://www.mediafire.com/file/..."`. Automatic install finds the download
   button on that page by itself.

### 4b. Many files at once: one zip (e.g. a batch of maps)

Instead of uploading every map on its own, you can put them in **one zip**:

1. Make the zip so the files sit where they go in the SPV3 folder - e.g. `maps\a10.map`, `maps\a30.map`,
   `controls\spv3.4_extras.dll`. (Everything inside one top folder, e.g. `SPV3.4 beta 3\maps\a10.map`, works too.)
2. **Drag the zip onto `_claude_spv3_news_entry.bat`.** It reads the zip and writes one `"packages"` entry: the zip's
   name, fingerprint and size, plus every file inside it with its own fingerprint. (A big zip takes a minute.)
3. Upload the zip to MediaFire and paste its link into that entry's `"url"`. (A zip on the latest GitHub release:
   leave `"url": ""` - the launcher fetches the release file with the zip's name.)
4. In news.json, paste the entry between the `[` and `]` of `"packages"` (add `"packages": [ ]` next to `"files"` if
   it isn't there yet). One entry per zip; replace the old entry when you make a new zip for the same files.

Players see each file inside the zip in the install list, with where it goes. The launcher downloads the zip once,
checks its fingerprint, unpacks only the files that player needs, checks each one, and installs them like single
files. Don't list a file in both `"files"` and a zip.

### 5. Update news.json

Open [`news.json`](news.json) on GitHub, click the pencil, and:

1. **`"files"`**: paste the lines between the `[` and `]`.
   * Put a comma after every line except the last one.
   * If a file is already in the list from an earlier update, **replace its old line** (one line per file).
2. **`"update_notes"`**: one or two sentences players see above the file list, e.g. `"Fixes the a10 crash and adds the new firefight map."`
3. **`"message"`**: announce it in the news line, e.g. `"SPV3.4.1 is out - see the UPDATES bar below to install it."`
4. If `SPV3.4.exe` changed: set **`"latest_launcher"`** to its version, e.g. `"0.26"`.
5. Commit changes.

### 6. Check it

Open the launcher on a PC that still has the **old** files (not the development folder - updates aren't checked
in a folder that has `tags\`). The UPDATES bar should say *Update available* with both buttons.
**Review / install manually** > **Download** opens the GitHub release page and the MediaFire page of each big map.
**Install automatically** should list every file as *new file* or *replaces old*; a file marked *manual only* has a
problem in its news.json line (point at it to see why - usually a missing `sha256`). Try an install on that test PC:
each line should end *installed*. Its log is in `profile\update_log.txt`.

If the news line says *"No news right now"*, `news.json` has a typing mistake (usually a missing comma or quote):
open it on GitHub and compare it with the example below.

---

## What players do

**Automatically:** close the game, click **Install automatically** in the UPDATES bar, look over the list (each file
and the folder it goes to), then click **Install**. If the launcher itself was updated, click **Restart Launcher**.

**By hand:**

1. Click **Review / install manually** in the UPDATES bar.
2. Click **Download**: the download pages open in the browser (GitHub for small files, MediaFire for big maps).
   Double-clicking one file in the list opens just its page.
3. Save each file into the SPV3 folder, in the sub-folder shown in the list (**Open SPV3 Folder** opens it),
   replacing the old file. Close the game first; if `SPV3.4.exe` is updated, close the launcher too.
4. Click **Check Again**: when everything matches, the bar says *Your SPV3 files are up to date*.

---

## Example news.json (with a zip)

```json
{
  "message": "SPV3.4.1 is out - see the UPDATES bar below to install it.",
  "message_link": "https://github.com/Masterz1337/SPV3.4/releases/latest",
  "latest_launcher": "0.26",
  "update_page": "https://github.com/Masterz1337/SPV3.4/releases/latest",
  "update_notes": "Fixes the a10 crash and adds the new firefight map.",
  "files": [
    { "path": "SPV3.4.exe", "sha256": "53b2...4693", "size": 1118208, "url": "" },
    { "path": "maps/a10.map", "sha256": "3f2a...c91e", "size": 187654321, "url": "https://www.mediafire.com/file/xxxxxxxx/a10.map/file" }
  ],
  "packages": [
    {
      "name": "spv3.4_beta3_maps.zip", "url": "https://www.mediafire.com/file/yyyyyyyy/spv3.4_beta3_maps.zip/file", "sha256": "9c1d...07ab", "size": 912345678,
      "files": [
        { "path": "maps/a30.map", "sha256": "b81e...2f10", "size": 201234567 },
        { "path": "maps/a50.map", "sha256": "44c0...9e3d", "size": 254321098 }
      ]
    }
  ]
}
```

(`_about` at the top of the real file is just a note; the launcher ignores it.)
