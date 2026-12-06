# SPV3 Discord Status

`controls\spv3_discord.dll` shows what you're playing in SPV3 on your Discord profile: the mission or firefight map,
the difficulty and the time on it (or "Main Menu"). It replaces the older `haloce_presence.dll` with new code.

It reads two values from the game (the map name and the difficulty) and sends them to the Discord app on the same PC
through Discord's local pipe. It makes no internet connection itself and sends nothing if Discord isn't running.

Settings (`spv3_discord.ini`): `enabled`, `show_difficulty`, `show_time`, `client_id` (the Discord application whose
uploaded pictures are used), and optional `[names]` / `[images]` per map. Build: `build.sh`.
