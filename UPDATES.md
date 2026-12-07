# Posting news and updated files for SPV3.4

The SPV3.4 launcher reads one file from this repository, [`news.json`](news.json), every time it opens. It uses it to:

* show the **news line** on its home screen, and
* compare the player's SPV3 files with the **files** listed there. If any differ, it shows an orange
  **"Update available"** button with the list of files and where to get them.

The launcher never downloads anything by itself: players download the files and save them into their SPV3 folder.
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

For these files leave `"url": ""` in their lines - the launcher sends players to the newest release.

### 4. Upload the big map files to MediaFire

1. Upload the map to the SPV3 MediaFire account.
2. Open the file's MediaFire page and copy its address (`https://www.mediafire.com/file/...`).
3. Paste it into that file's line: `"url": "https://www.mediafire.com/file/..."`.

### 5. Update news.json

Open [`news.json`](news.json) on GitHub, click the pencil, and:

1. **`"files"`**: paste the lines between the `[` and `]`.
   * Put a comma after every line except the last one.
   * If a file is already in the list from an earlier update, **replace its old line** (one line per file).
2. **`"update_notes"`**: one or two sentences players see above the file list, e.g. `"Fixes the a10 crash and adds the new firefight map."`
3. **`"message"`**: announce it in the news line, e.g. `"SPV3.4.1 is out - click Update available to get it."`
4. If `SPV3.4.exe` changed: set **`"latest_launcher"`** to its version, e.g. `"0.26"`.
5. Commit changes.

### 6. Check it

Open the launcher on a PC that still has the **old** files (not the development folder - updates aren't checked
in a folder that has `tags\`). The orange button should appear and list the new files. Click **Download**:
it opens the GitHub release page and the MediaFire page of each big map.

If the news line says *"No news right now"*, `news.json` has a typing mistake (usually a missing comma or quote):
open it on GitHub and compare it with the example below.

---

## What players do

1. Click the orange **Update available** button in the launcher.
2. Click **Download**: the download pages open in the browser (GitHub for small files, MediaFire for big maps).
   Double-clicking one file in the list opens just its page.
3. Save each file into the SPV3 folder, in the sub-folder shown in the list (**Open SPV3 Folder** opens it),
   replacing the old file. Close the game first; if `SPV3.4.exe` is updated, close the launcher too.
4. Click **Check Again**: when everything matches, the button disappears.

---

## Example news.json

```json
{
  "message": "SPV3.4.1 is out - click Update available to get it.",
  "message_link": "https://github.com/Masterz1337/SPV3.4/releases/latest",
  "latest_launcher": "0.26",
  "update_page": "https://github.com/Masterz1337/SPV3.4/releases/latest",
  "update_notes": "Fixes the a10 crash and adds the new firefight map.",
  "files": [
    { "path": "SPV3.4.exe", "sha256": "53b2...4693", "size": 1118208, "url": "" },
    { "path": "maps/a10.map", "sha256": "3f2a...c91e", "size": 187654321, "url": "https://www.mediafire.com/file/xxxxxxxx/a10.map/file" }
  ]
}
```

(`_about` at the top of the real file is just a note; the launcher ignores it.)
