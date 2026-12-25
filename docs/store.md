# Store
Game > Store finds games, downloads them to `~/Games/<system>/<name>` and adds them to the list.
`games/zrn-store` does the work, `src/shell/store.c` shows it. Only Windows, PS1, PS2 and PS3 games
are shown; nothing else is filtered in your own sources. Add what you may use.

## Sources
Store > Sources > Add Source. Kept in `~/.config/zrn-xmb/store.conf`: `source = ADDRESS`, one per
line; `own = no` hides the list that comes with the menu. https, or http inside your own network
(private addresses). No logins. The Internet Archive itself is only there as that list
(`games/store.json`, checked item by item); adding archive.org shows it again.

### A server: https://their.own.url
| Asked | Answer |
|---|---|
| `/advancedsearch.php?q=TEXT&fl[]=identifier&fl[]=title&fl[]=system&rows=N&page=N&output=json` | `{"response": {"numFound": 1, "docs": [{"identifier": "crate", "title": "Crate", "system": "windows"}]}}` |
| `/metadata/crate` | `{"metadata": {"title": "Crate", "system": "windows"}, "files": [{"name": "crate.zip", "size": "123", "sha1": "..."}]}` |
| `/download/crate/crate.zip` | the file |

`q=*:*` asks for everything. A folder of a system asks for its short name and for everything;
at most 100 items per question.
- `system`: `windows`, `ps1`, `ps2`, `ps3`. Without it the names, `subject` and the kind of file
  decide; items that stay unclear are not shown.
- Every archive (.zip .7z .rar), disc image, .exe or .cue with its .bin files is one game.
  With `"start": "folder/game.exe"` in the metadata all files together are one.
- `size` and `sha1` are optional, but checked when they are there.
- An item with only a `.torrent` file, or `"magnet"` in its metadata, is a torrent.

### A list: an address that ends in .json
As `games/store.json`: `name`, `base`, `games` with `id`, `name`, `system`, `files` (`url`; optional
`size`, `sha1`, `into`, `as`), optional `version`, `author`, `about`, `licence`, `unpacked`, `start`.
`url` may be a `.torrent` or a `magnet:` link. Without `start` the game is looked for in the files.

## Torrents
`transmission-cli` downloads into a hidden folder in `~/Games`, uploads at most 50 KB/s meanwhile,
and is stopped when everything is there. After 10 minutes without progress it gives up.

## Test
    games/test/test_store.py
