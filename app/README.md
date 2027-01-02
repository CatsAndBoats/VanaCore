# VanaCore App

<p align="center">
  <img src="../assets/launcher_preview.png" alt="The VanaCore Launcher with a retail profile and a private server profile" width="900">
</p>

A Windows app for starting VanaCore, in two signed files:

- **VanaCoreApp.exe**: the splash, the update check (to come), then loads VanaCoreApp.dll. Kept small and changed rarely,
  since a new signed exe starts its certificate's reputation over.
- **VanaCoreApp.dll**: every view and all the logic. Updated freely, and in future by the exe itself.

They agree on `shared/app_api.h`: plain C, a version number (`VANACOREAPP_API`) the exe checks before calling the DLL.
Both link the CRT in (/MT), so the two files are all it needs.

## Building

Visual Studio 2022 (v143), x86:

```
msbuild app\VanaCoreApp.sln -p:Configuration=Release -p:Platform=x86
```

Both land in `app\build\Release\` (Debug in `app\build\Debug\`), each with its `.pdb`.

## Updating

At the splash, VanaCoreApp.exe asks GitHub for the newest published App release (`app-v<version>`, not a draft) and
compares it with VanaCoreApp.dll's own version. A newer one is downloaded (the release's `VanaCoreApp.dll`), checked
against `app.json`'s SHA-256, its signature and signer (the exe's), and its version, then swapped in; the old DLL stays
beside it as `VanaCoreApp.dll.old` and comes back if the new one won't load. Only the DLL: a release whose API needs a newer
exe is left for the player to download. Anything that fails (no network, GitHub down, a folder that can't be written)
leaves the DLL as it was, says so on the splash in amber, and the app starts. `--no-update` skips the check;
`VANACOREAPP_RELEASES` points it at another releases list (a fork's, for testing).

## VanaCore's version

Where VanaCoreInstaller.exe put VanaCore (its `unins000.dat` beside the App), the App keeps it up to date as it opens: the
newest release's installer, checked (signed, by whoever signed the App) and run silently over the folder (`dll/home_update.cpp`).
Settings > About's **VanaCore version** picks which: Auto (the newest), or any published release with an installer (0.9.10 on,
read with the Updates tab's list of GitHub's releases). A version picked is written as `[app] vanacore.version=0.9.38` in the
App's `vanacore.ini`, and its release's installer is run, straight away and at every start, whenever the installed VanaCore
isn't that version, older or newer; the head then says VERSION PICKED in place of UP TO DATE. Auto takes it back to the
newest. The installer only adds and overwrites, so going back leaves a newer version's new files where they are. The App
keeps its own two files when they're newer than the ones the installer carries. A zip's VanaCore isn't updated: the
drop-down says so.

## Addon updates

CatsEyeXI's own VanaCore addons (`list()` in `dll/bundled.cpp`: VanaStore, Auction House, Clawmark, Party Finder, VanaCam,
VanaMaps, VanaRadio) are kept up to date from CatsAndBoats/cexi-addons: as the App opens, after VanaCore's own update, the
repository's `addons.json` is read and each one's version compared with the `addon.version` in `addons/vanacore/<name>/`.

- Checked: those installed that any server's or profile's boot script loads (`/addon load`), and one just switched on in the
  Addons tab. VanaStore, which VanaCore comes with, always, and it's installed when it isn't there. One that's off is left alone.
- A newer one's `manifests/<id>.json` lists its files with a size and hash each: those that differ are downloaded and checked,
  the new folder made ready under `cache/bundled/` and swapped in. The old folder goes to `backups/addons/`; files the player
  added to it (sounds, pictures) come along.
- Only a higher version counts: a change released in cexi-addons without raising its version doesn't reach players here, and
  an edited copy of the same or a newer version isn't touched. Nor is a folder that's a link.
- Both lists and the files are plain files on raw.githubusercontent.com, not GitHub's API or its releases.

Wherever VanaCore.exe is beside the App (a zip's VanaCore too), and never while its game runs. The Addons tab has each one's
version and how it went (one that failed: press it to check again).

That tab lists every addon, the ones VanaCore comes with first (`kOwn` in `dll/home_addons.cpp`). `vana` (always on, no switch),
`vanastore` and `keybinds` load by themselves: their switch writes `[addons] <name>=1` or `0` in the picked account's settings file.

With Retail picked, an addon that can't work there has an amber "NOT FOR RETAIL" by its name, and its row says "This addon
won't work on retail. Retail development is still a work in progress." when pointed at; its switch works as any other's. Which
ones: `"no_retail": true` in the addon's `flags` in cexi-addons' `addons.json`, whatever its framework, read with the versions
above. A private server's Addons tab has none of it.

Another addon is another line in the list: its folder, its name, and whether VanaCore comes with it.

## Releasing

`.github/workflows/app.yaml`, run by hand, releases the App on its own: its own version (`VCAPP_DLL_VERSION` in
`shared/version.h`, the patch number raised by the workflow), its own GitHub releases (`app-v<version>`, never marked
latest), no VanaCore build or release. One run does it all:

- **build**: builds, signs and publishes a GitHub pre-release of the App (the App's own update check and
  its Updates tab skip pre-releases).
- **publish**: straight after it, with nothing to approve, the pre-release's files go into the vanacore build on R2
  and the latest VanaCore release's zip (its notes then say "Includes VanaCore App x.y.z") and installer, then the release is published.

VanaCore always carries the newest published App (`.github/scripts/bundle_app.ps1`): `release.yaml` puts it in every
package. When VanaCore is released too, run `release.yaml` alone with its **app** box ticked (`-f app=true`): it builds
the App beside VanaCore, with app.yaml's own build, and publishes both together.

The exe stays the same signed file while `VCAPP_EXE_VERSION` is the last published App's: the workflow uses that release's
exe again and only the DLL is new. Raise `VCAPP_EXE_VERSION` when the exe has to change, and always with
`VANACOREAPP_API` (the workflow stops if the API changed and the exe's version didn't).

## Servers

The rail down the left picks the server, and everything right of it is that server's: its Overview, Accounts, Addons and
Pivot, and START. Retail is always first (PlayOnline as installed, with its own login: `VanaCore.exe --retail`).
PlayOnline does Retail's login, so in place of accounts it has profiles, picked beside START the same way: a name and a
settings file each (`vanacore.ini`, always there, then `vanacore.profile-<n>.ini`, each made as a copy of the one in use),
listed in `[app.profiles]` as `<n>=<name>|<file>`, `[app] profile` the one picked; START passes `--ini <file>`, and each can
have a desktop shortcut. Graphics are each profile's and account's own: the screen button on its row, or Graphics on its
Edit page, opens them, written to that one's settings file whichever is picked. A profile's PlayOnline slot (`[client] retail.slot` in its file) has VanaCore log in to that member of
PlayOnline's list, with the slot's password and, for an account with two-step login, its One-Time Password key (what its
authenticator app was set up with: VanaCore makes the six digits), both typed in the profile's form and kept in Windows
Credential Manager (`VanaCore/PlayOnline/slot <n>` and `VanaCore/PlayOnline/slot <n>/otp`), never in a file; with more than one PlayOnline
installed the form has a PlayOnline Region too (`[client] retail.region`), Europe's and Japan's slots kept apart from North
America's (`VanaCore/PlayOnline/EU/slot <n>`, `JP/`); the form's Open
Instructions opens the player's guide to the key, [docs/one-time-password.md](../docs/one-time-password.md). With two profiles or more, each has a Multi Start switch, which puts its file in `[app.autostart]` (`<n>=<file>`), and the
profile list beside START has Multi-Account at its top (`[app] multi=1` while it's picked, `0` once a profile is, there or by
its row on the Profiles tab; the list shows six profiles and scrolls to the rest; switching
a second profile's Multi Start on picks it, as does an App that finds two or more on and no `multi` yet): START then reads START (n) and
starts every profile with Multi Start on as START would, each its own PlayOnline logging in to its PlayOnline slot: one after
another, the next 2 seconds (Settings' Multi-Account delay: `[app] autostart.gap=<seconds>`, 1 to 120) after the one before
has its `pol.exe` running (or its VanaCore.exe has ended), so each one's administrator prompt comes up on its own and the
PlayOnlines boot apart; each logs in by itself meanwhile. With one profile there's no Multi-Account: START starts it once.
Each profile is started once a run, never again (a second PlayOnline on a member that's still logged in logs the first
out). The App shuts once the last one's PlayOnline is up, or shows on its Errors tab which didn't start. The gear at the rail's foot is VanaCore's own Settings (written to every server's and profile's
settings file) and Logs.

A private server lives in `servers\<id>\`:

- `server.ini`: `[server]` name, host, version (the XI Loader version its login reports; empty: Auto), link, icon, files
  (`own` or `retail`), folder (its own client's FINAL FANTASY XI folder) and account (the one picked); `[accounts]`
  `<n>=<user>|<password>`, the password sealed for the Windows user (DPAPI, as hex: another user or PC can't open it, and
  the account asks for it again), and `[accounts.files]` `<n>=<file>`, the settings file of an account whose file isn't named
  by its user (below).
- `vanacore.ini`: a copy of Retail's when it's made, without the App's `[app]` sections; what its accounts' settings files
  start from, and used itself only while there's no account.
- `vanacore.<hash>.ini`: an account's settings file, the one its game plays with (the hash: the first 12 hex digits of the
  SHA-256 of the account's name, lowercased, as the CatsEyeXI Launcher names them). The first account's, and every account's
  from before they had their own, starts as a copy of the server's `vanacore.ini`, a later one's as a copy of the picked
  account's. The same account can be added twice, one for each screen say: the second's file has 12 random digits in place of
  the hash, so each keeps its own resolution and settings (two from when they shared a file get one each as the App opens).
  Renaming the account keeps its file, deleting the account puts it in the Recycle Bin.
- In all of them, its own client's `[client] pol=` and `ffxi=` are set; on the retail install they're taken out (the
  registry's). Their `[addons] boot=` names one boot script, the server's, so its accounts load the same addons.
- its icon, copied in (`icon-<n>.png`).

The App writes these files, `vanacore.ini` and the profiles' whole or not at all (`dll\ini_file.cpp`): a new file put in the old
one's place, under the lock the game's own writes take, a list (profiles, servers, accounts) in one write. A list it couldn't
read as it opened is never saved over, and one another App window has changed is loaded again at the next click.

The App's `vanacore.ini` lists them in order in `[app.servers]` (`<n>=<id>`), and `[app] server` is the one picked (empty:
Retail). START logs in as XI Loader does: `VanaCore.exe --server <host> --user <user> --password <password>`,
`--loginversion` the version picked (`auto` for Auto: the one the server asks for), `--lang JP` or `EU` for such an install,
`--ini servers\<id>\vanacore.<hash>.ini`.

An account with a one-time password (two-factor) needs nothing from the App: VanaCore.exe asks for the code in its own
console window (which it brings to the front) when the server wants it, and offers to trust the computer for 30 days.
VanaCore.exe also takes XI Loader's `--otp <code>`, `--trust`, `--fingerprint SHA256:...` (the key the server must
present; otherwise the first one seen is kept in `login\servers.ini`), `--authport`, `--dataport`, `--viewport` and `--profileport` (a
server's own ports; the last its PlayOnline profile server's, for 2.2 and up) and `--hairpin`, which the App doesn't pass
yet; a server with other ports, a key to hold it to or the hairpin fix can have them as `[server] authport=`,
`dataport=`, `viewport=`, `profileport=`, `fingerprint=` and `hairpin=1` in its account's settings file meanwhile. Started with no `--user` or `--password`, VanaCore.exe shows XI Loader's menu (make an
account, change a password, set up a one-time password) in its console.

Add a server (the rail's +) fills the form from the directory (`res\server_directory.json`, built in as a resource;
icons as `SERVER_*` resources; a listing's `signin` makes its servers sign in on the website, its `button` the label), from another launcher's folder (its FINAL FANTASY XI, `xiloader.exe`'s version, its Ashita boot
configs' `--server`, `polplugins\DATs` overlays for Pivot, and its Ashita and Windower addons, copied over by
`migrate.h` when it's saved), or by hand.

A listing with a `setup` (Unbound XI's) has **Set Up** in place of Add (`home_setup.cpp`, `setup.cpp`). It finds the
install of the server's own launcher (the folder in the launcher's settings, else the usual one, else **Choose...**) and
shows what's installed already and what will be. **Continue** then:

- plays from its FINAL FANTASY XI, and points Pivot at the overlays folder in it with the server's own overlay first.
  Nothing in the install is changed or copied, so the launcher's updates are used as they are;
- has the server's boot script load the server's own VanaCore addon, which is downloaded and installed then, and brought
  up to date each time the App opens (`package.cpp`: VanaCore's own package checks, `src\core\addonpkg.cpp`). It waits while
  a game runs, a linked folder is left alone, and when the download fails the version there stays in use;
- a server already added for that host has Set Up on its Overview, till it's set up and again if its game goes missing. It
  is set up in place: its accounts, its addons and its other overlays are kept.

The server's Overview says when its launcher has an update for the server's own game files, with Open Launcher beside it
(`game_update.cpp`). It is the launcher's own check: its public list of those files against the ones there, by size and
SHA-256, as the App opens or comes to the front again, in the background and never while a game runs. The launcher is what
installs it. When the list can't be had or read, the card says Installed, as if there were no check, and START never waits.

The server is pointed at the install again when its launcher moves it (`[server] follow=1` in its `server.ini`; `0` once its
folder was picked by hand). **Open Launcher**, there and on the server's Overview, opens the launcher while it's installed.

Addons: one collection for every server (`addons\ashita`, `addons\windower`, `addons\vanacore`, `plugins\...`), and each
server picks what loads at its start. Its settings file's `[addons] boot=boot.<id>.txt` names its own boot script
(`scripts\boot.<id>.txt`, made as a copy of Retail's `boot.txt`; for a server added From an install with Ashita or Windower,
made from that install's boot script instead), which VanaCore runs in place of `boot.txt`. The Addons
tab's switches add or take out its `/addon load <name> <kind>` (`/plugin load`) lines; From Ashita / From Windower add to
the collection and put the loads in the server's script.

### Adding your server to the directory

A server lists itself with a pull request that adds an entry to `app\res\server_directory.json`:

- `name`: what the App calls it.
- `host`: its login server.
- `version`: its XI Loader version, or `""` for Auto.
- `link`: its website or Discord.
- `client`: `"own"` when its launcher installs its own FINAL FANTASY XI, `"retail"` when it plays on the retail install.
- `icon`: optional. A square PNG added to `res\` and as a `SERVER_<NAME>` line in `dll\VanaCoreApp.Dll.rc`, named here
  without `res:`. Leave it `""` for the server's initials.
- `signin`: only for a server whose launcher signs in on its website instead of a name and password. `site` is the
  website's origin, which serves `/api/launcher/session/start`, `status`, `play` and `logout` as Unbound XI's does. `button`
  is the Sign In button's label, for example `"Sign in with Discord"`.
- `setup`: only for a server with its own launcher and client, for Set Up. Paths may have `%APPDATA%` and the like in them.
  - `settings`, `key`: the launcher's settings (a JSON file) and the text in it that is the game's folder.
  - `folder`: where the launcher puts the game unless it's told otherwise.
  - `launcher`: the launcher's `.exe`, where its installer puts it.
  - `overlays`, `overlay`: the Pivot overlays' folder in the game's folder, and the server's own overlay in it.
  - `updates`, `realm`: the launcher's list of that overlay's files (`game-updates-v2.json`, as Unbound XI's is: schema 1 or
    2), and where the server says which of the list's profiles it has (`meritProfile`). Without `updates` there's no check.
  - `addon`: the server's VanaCore addon. `name` is its folder's, `title` what the App calls it, `package` the https address
    of its `.vcaddon`. Raise the version in its `addon.json` for players to get a new one.

## Addons tab

At the top: a search box (by name, as you type; Esc or its X empties it), a filter button for the active ones only, a pencil
that opens the server's boot script and a folder button for the addons folder. The search and the filter work together.

**From Ashita** and **From Windower** bring a player's setup over: they pick the folder they played with (Ashita's or
Windower's own, or the one it's in), are told what was found and asked, then it's copied in the background with a bar.
Nothing VanaCore's folder has already is replaced, so running it again adds only what's new. A server with its own client
from another launcher's install (Unbound XI's `Game\` folder, with Ashita in it) uses that install without asking for a
folder, and can start its boot script over with the install's (Yes), the old one kept as `<boot>.before-migrate`, or add
them to it (No).

- Ashita: `addons\<name>` to `addons\ashita`, `plugins\*.dll` to `plugins\ashita` (not Addons or Sequencer), `config\addons`,
  `config\plugins` and a copied plugin's `config\<name>` to `config\`, the other scripts to `scripts\`. `scripts\default.txt`
  (else the script a `config\boot\*.ini` names) goes into `boot.txt`: `/load <p>` as `/plugin load <p> ashita`, `/addon load
  <a>` with `ashita` when it was copied, `/input <command>` (alone or a bind's) as the command, the rest as it is.
- Windower: `addons\<name>` to `addons\windower` (an addon's `data\` with it), `plugins\*.dll` to `plugins\windower`, the
  other scripts to `scripts\`. `scripts\init.txt` and the launcher's autoloaded plugins (`settings.xml`) go into `boot.txt`:
  `lua load <a>` as `/addon load <a> windower`, `load <p>` as `/plugin load <p> windower`, `bind`, `alias`, `wait`, `exec` and
  `input` as VanaCore's, an addon's command with `//` as in Windower (`assist me` as `//assist me`: `/assist` is the game's),
  Windower's own settings (`console_*`, `game_*`) as comments. A `//` line is a comment in Windower's scripts and stays one.
  Before 0.1.13 it was run as a command (`/Addons not loaded through the launcher` opened `/addons` at every start, a `// lua
  load` taken out was loaded): at its start the App makes those lines, in the `# From Windower (...)` part of each boot
  script, the comments they were again, from that `init.txt` (Windower's own `init.txt`'s comments when it's gone), keeping
  the script first as `<name>.txt.before-comments`.

Ashita's `addons\libs` is left out (VanaCore carries the libraries). Windower's is too, but for what VanaCore doesn't carry,
copied to `addons\windower\libs`: a library from elsewhere (HealBot's `lor\`). LuaSec (`ssl`) stays behind, its `ssl.dll`
can't load into VanaCore's LuaJIT. `boot.txt` gets the lines at its end under a `# From ...`
comment, without the addons and plugins it loads already, and is first kept as `boot.txt.before-migrate` (once).

## In a Steam library

Add VanaCoreApp.exe (or VanaCore.exe) to Steam with Games > Add a Non-Steam Game, then start it once: the App gives that
shortcut a cover, a header, a logo and a wide picture. Restart Steam if they don't show. Pictures you've set yourself are left
alone, and ones you take away stay away (`cache\steam_art.txt` remembers which shortcuts have had theirs; delete it to get them
again).

## Layout

| Folder | What's in it |
|---|---|
| `exe/` | VanaCoreApp.exe: `main.cpp` (start, update check, loading the DLL), `splash.cpp` |
| `dll/` | VanaCoreApp.dll: `exports.cpp` (`VanaCoreAppApi`, `VanaCoreAppRun`), `home.cpp` (the first view), `home_addons.cpp` + `migrate.cpp` (the Addons tab), `home_servers.cpp` (the Servers tab), `home_setup.cpp` + `setup.cpp` + `package.cpp` (Set Up from a server's own launcher's install, and its addon), `home_settings.cpp` (the Settings tab), `home_bundled.cpp` + `bundled.cpp` (the addon updates), `steam_art.cpp` (the pictures in a Steam library) |
| `shared/` | `app_api.h` (exe and DLL), `ui.cpp` (the .vcaddon card's look, compiled into both), `version.h` |
| `res/` | VanaCore's icon and logo, and `themes\` (the backgrounds, one picked at random each start: `make_themes.py` makes them and `themes.rc` from `assets\appthemes`, so a picture added there is in after running it and rebuilding), and `steam\` (the pictures for a Steam library, made from `assets\` by `make_steam.py`) |
