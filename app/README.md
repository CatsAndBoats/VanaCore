# VanaCore App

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

At the splash, VanaCoreApp.exe reads the newest published App's `app.json` from the latest release
(`releases/latest/download/app.json`: a file download, not GitHub's API, which allows an address 60 calls an hour) and
compares its version with VanaCoreApp.dll's own. The latest release is always a VanaCore, so the workflows keep a copy of
the newest App's `app.json` on it (`.github/scripts/bundle_app.ps1`, when a VanaCore or an App is approved);
one without it reads as nothing newer. A newer App's DLL is downloaded (`releases/download/app-v<version>/VanaCoreApp.dll`), checked
against `app.json`'s SHA-256, its signature and signer (the exe's), and its version, then swapped in; the old DLL stays
beside it as `VanaCoreApp.dll.old` and comes back if the new one won't load. Only the DLL: a release whose API needs a newer
exe is left for the player to download. Anything that fails (no network, GitHub down, a folder that can't be written)
leaves the DLL as it was, says so on the splash in amber, and the app starts. `--no-update` skips the check;
`VANACOREAPP_RELEASES` points it at another releases page (a fork's `https://github.com/<fork>/releases`, for testing).

## VanaCore's version

Where VanaCoreInstaller.exe put VanaCore (its `unins000.dat` beside the App), the App keeps it up to date as it opens: the
newest release's installer, checked (signed, by whoever signed the App) and run silently over the folder (`dll/home_update.cpp`).
None of it asks GitHub's API (`dll/releases.cpp`): the newest is where the releases page's `/latest` lands, its installer
`releases/download/v<version>/VanaCoreInstaller.exe`, the Updates tab's notes the releases feed (`releases.atom`), the versions
the repository's tags. Neither the feed nor the tags say which is a pre-release, so a VanaCore newer than the latest release
and an App newer than the one running are left out; an approved release deletes the older ones never approved, tags too.
Settings > About's **VanaCore version** picks which: Auto (the newest), or any release tagged that has an installer (0.9.10
on). A version picked is written as `[app] vanacore.version=0.9.38` in the
App's `vanacore.ini`, and its release's installer is run, straight away and at every start, whenever the installed VanaCore
isn't that version, older or newer; the head then says VERSION PICKED in place of UP TO DATE. Auto takes it back to the
newest. The installer only adds and overwrites, so going back leaves a newer version's new files where they are. The App
keeps its own two files when they're newer than the ones the installer carries. A zip's VanaCore isn't updated: the
drop-down says so.

## Bundled addons

Addons VanaCore comes with that aren't in its repository or releases (`list()` in `dll/bundled.cpp`; VanaStore is the
first): as the App opens, after VanaCore's own update, each one's feed is read (VanaStore's: `vanastore.json` on
CatsAndBoats/cexi-addons' `vanastore-latest` release) and compared with the `addon.version` in `addons/vanacore/<name>/`. A
newer one, or one that isn't there, is downloaded, checked (the feed's SHA-256, every file in it, its version), unpacked under
`cache/bundled/` and swapped in; the old folder goes to `backups/addons/`. Wherever VanaCore.exe is beside the App (a zip's
VanaCore too), never while its game runs, and never an older version. The
Addons tab has the version and how it went (one that failed: press it to check again).

That tab lists every addon, the ones VanaCore comes with first (`kOwn` in `dll/home_addons.cpp`). `vana` (always on, no switch),
`vanastore` and `keybinds` load by themselves: their switch writes `[addons] <name>=1` or `0` in the server's settings file.

Another addon is another line in the list: its folder, its name, a line about it, its feed and where its packages come from.

## Releasing

`.github/workflows/app.yaml`, run by hand, releases the App on its own: its own version (`VCAPP_DLL_VERSION` in
`shared/version.h`, the patch number raised by the workflow), its own GitHub releases (`app-v<version>`, never marked
latest), no VanaCore build or release. One run does it all:

- **build**: builds, signs and publishes a GitHub pre-release of the App for testers (the App's own update check and
  its Updates tab skip pre-releases).
- **approve**: the run waits on the `production` environment until a required reviewer approves it.
- **publish**: the pre-release's files go into the vanacore build on R2 and the latest VanaCore release's zip (its
  notes then say "Includes VanaCore App x.y.z") and installer, then the release is published.

VanaCore always carries the newest published App (`.github/scripts/bundle_app.ps1`): `release.yaml` puts it in every
package, and again when a VanaCore release is approved.

The exe stays the same signed file while `VCAPP_EXE_VERSION` is the last published App's: the workflow uses that release's
exe again and only the DLL is new. Raise `VCAPP_EXE_VERSION` when the exe has to change, and always with
`VANACOREAPP_API` (the workflow stops if the API changed and the exe's version didn't).

## Servers

The rail down the left picks the server, and everything right of it is that server's: its Overview, Accounts, Addons, Pivot
and Graphics, and START. Retail is always first (PlayOnline as installed, with its own login: `VanaCore.exe --retail`).
PlayOnline does Retail's login, so in place of accounts it has profiles, picked beside START the same way: a name and a
settings file each (`vanacore.ini`, always there, then `vanacore.profile-<n>.ini`, each made as a copy of the one in use),
listed in `[app.profiles]` as `<n>=<name>|<file>`, `[app] profile` the one picked; START passes `--ini <file>`, and each can
have a desktop shortcut. A profile's PlayOnline slot (`[client] retail.slot` in its file) has VanaCore log in to that member of
PlayOnline's list, with the slot's password and, for an account with two-step login, its One-Time Password key (what its
authenticator app was set up with: VanaCore makes the six digits), both typed in the profile's form and kept in Windows
Credential Manager (`VanaCore/PlayOnline/slot <n>` and `VanaCore/PlayOnline/slot <n>/otp`), never in a file; the form's Open
Instructions opens the player's guide to the key, [docs/one-time-password.md](../docs/one-time-password.md). A profile's Auto Start switch puts its file in `[app.autostart]` (`<n>=<file>`), and AUTO START
(orange, after START on Retail) starts every one of those as START would, each its own PlayOnline logging in to its PlayOnline
slot: one after another, the next 2 seconds (Settings' Auto Start delay: `[app] autostart.gap=<seconds>`, 1 to 120) after the one before has its
`pol.exe` running (or its VanaCore.exe has ended), so each one's administrator prompt comes up on its own and the
PlayOnlines boot apart; each logs in by itself meanwhile. Each PlayOnline is watched for 10 seconds after it comes up: one
that has gone by then (PlayOnline can shut itself as it starts, with no window and no message) is started again after the
rest, once. The App shuts once the last has been watched, or shows on its Errors tab which didn't start. The gear at the rail's foot is VanaCore's own Settings (written to every server's and profile's
settings file) and Logs.

A private server lives in `servers\<id>\`:

- `server.ini`: `[server]` name, host, version (the XI Loader version its login reports; empty: Auto), link, icon, files
  (`own` or `retail`), folder (its own client's FINAL FANTASY XI folder) and account (the one picked); `[accounts]`
  `<n>=<user>|<password>`, the password sealed for the Windows user (DPAPI, as hex: another user or PC can't open it, and
  the account asks for it again).
- `vanacore.ini`: its settings file, a copy of Retail's when it's made, without the App's `[app]` sections. Its own client's
  `[client] pol=` and `ffxi=` are set in it; on the retail install they're taken out (the registry's).
- its icon, copied in (`icon-<n>.png`).

The App's `vanacore.ini` lists them in order in `[app.servers]` (`<n>=<id>`), and `[app] server` is the one picked (empty:
Retail). START logs in as XI Loader does: `VanaCore.exe --server <host> --user <user> --password <password>`,
`--loginversion` for a version picked, `--lang JP` or `EU` for such an install, `--ini servers\<id>\vanacore.ini`.

An account with a one-time password (two-factor) needs nothing from the App: VanaCore.exe asks for the code in its own
console window (which it brings to the front) when the server wants it, and offers to trust the computer for 30 days.
VanaCore.exe also takes XI Loader's `--otp <code>`, `--trust`, `--fingerprint SHA256:...` (the key the server must
present; otherwise the first one seen is kept in `login\servers.ini`), `--authport`, `--dataport`, `--viewport` and `--profileport` (a
server's own ports; the last its PlayOnline profile server's, for 2.2 and up) and `--hairpin`, which the App doesn't pass
yet; a server with other ports, a key to hold it to or the hairpin fix can have them as `[server] authport=`,
`dataport=`, `viewport=`, `profileport=`, `fingerprint=` and `hairpin=1` in its `vanacore.ini` meanwhile. Started with no `--user` or `--password`, VanaCore.exe shows XI Loader's menu (make an
account, change a password, set up a one-time password) in its console.

Add a server (the rail's +) fills the form from the directory (`kListings` in `dll\home_servers.cpp`, icons as
`SERVER_*` resources), from another launcher's folder (its FINAL FANTASY XI, `xiloader.exe`'s version, its Ashita boot
configs' `--server`, `polplugins\DATs` overlays for Pivot, and its Ashita and Windower addons, copied over by
`migrate.h` when it's saved), or by hand.

Addons: one collection for every server (`addons\ashita`, `addons\windower`, `addons\vanacore`, `plugins\...`), and each
server picks what loads at its start. Its settings file's `[addons] boot=boot.<id>.txt` names its own boot script
(`scripts\boot.<id>.txt`, made as a copy of Retail's `boot.txt`), which VanaCore runs in place of `boot.txt`. The Addons
tab's switches add or take out its `/addon load <name> <kind>` (`/plugin load`) lines; From Ashita / From Windower add to
the collection and put the loads in the server's script.

## Addons tab

**From Ashita** and **From Windower** bring a player's setup over: they pick the folder they played with (Ashita's or
Windower's own, or the one it's in), are told what was found and asked, then it's copied in the background with a bar.
Nothing VanaCore's folder has already is replaced, so running it again adds only what's new.

- Ashita: `addons\<name>` to `addons\ashita`, `plugins\*.dll` to `plugins\ashita` (not Addons or Sequencer), `config\addons`,
  `config\plugins` and a copied plugin's `config\<name>` to `config\`, the other scripts to `scripts\`. `scripts\default.txt`
  (else the script a `config\boot\*.ini` names) goes into `boot.txt`: `/load <p>` as `/plugin load <p> ashita`, `/addon load
  <a>` with `ashita` when it was copied, `/input <command>` (alone or a bind's) as the command, the rest as it is.
- Windower: `addons\<name>` to `addons\windower` (an addon's `data\` with it), `plugins\*.dll` to `plugins\windower`, the other
  scripts to `scripts\`. `scripts\init.txt` and the launcher's autoloaded plugins (`settings.xml`) go into `boot.txt`: `lua load
  <a>` as `/addon load <a> windower`, `load <p>` as `/plugin load <p> windower`, `bind`, `alias`, `wait`, `exec` and `input` as
  VanaCore's, an addon's command with one slash, Windower's own settings (`console_*`, `game_*`) as comments. A `//` line is a
  comment in Windower's scripts and stays one. Before 0.1.13 it was run as a command (`/Addons not loaded through the launcher`
  opened `/addons` at every start, a `// lua load` taken out was loaded): at its start the App makes those lines, in the
  `# From Windower (...)` part of each boot script, the comments they were again, from that `init.txt` (Windower's own
  `init.txt`'s comments when it's gone), keeping the script first as `<name>.txt.before-comments`.

Ashita's `addons\libs` is left out (VanaCore carries the libraries). Windower's is too, but for what VanaCore doesn't carry,
copied to `addons\windower\libs`: a library from elsewhere (HealBot's `lor\`). LuaSec (`ssl`) stays behind, its `ssl.dll`
can't load into VanaCore's LuaJIT. `boot.txt` gets the lines at its end under a `# From ...`
comment, without the addons and plugins it loads already, and is first kept as `boot.txt.before-migrate` (once).

## Layout

| Folder | What's in it |
|---|---|
| `exe/` | VanaCoreApp.exe: `main.cpp` (start, update check, loading the DLL), `splash.cpp` |
| `dll/` | VanaCoreApp.dll: `exports.cpp` (`VanaCoreAppApi`, `VanaCoreAppRun`), `home.cpp` (the first view), `home_addons.cpp` + `migrate.cpp` (the Addons tab), `home_servers.cpp` (the Servers tab), `home_settings.cpp` (the Settings tab), `home_bundled.cpp` + `bundled.cpp` (the bundled addons), `home_update.cpp` + `home_news.cpp` + `releases.cpp` (VanaCore's update, the Updates tab, GitHub's releases) |
| `shared/` | `app_api.h` (exe and DLL), `ui.cpp` (the .vcaddon card's look, compiled into both), `version.h` |
| `res/` | VanaCore's icon and logo |
