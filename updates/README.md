# Small updated files

Small updated files (DLLs and launcher builds, anything well under 100 MB) can live here instead of on a GitHub
release or MediaFire. Use one dated folder per update, and lay out the files inside it the same way as in the
SPV3 folder, e.g. `updates/2026-12-14/controls/spv3.4_extras.dll`.

In `news.json`, set that file's `"url"` to its raw link:
`https://raw.githubusercontent.com/Masterz1337/SPV3.4/main/updates/<date>/<path>`.
Each file's `sha256` in `news.json` still has to match. Never change a file in an existing dated folder: put a new
version in a new dated folder.

| Date | File | Goes in | What changed |
|---|---|---|---|
| 2026-12-14 | `spv3.4_extras.dll` (v0.44) | `controls\` | A unit that dies in a vehicle seat, and an AI killed while asleep, now plays Halo's own death animation instead of ragdolling. Turn either off in `controls\spv3.4_extras.ini` under `[ragdoll]` (`skip_vehicle_seat_deaths`, `skip_sleeping_deaths`). |
