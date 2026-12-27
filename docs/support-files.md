# Sending your support files

If you've been asked for your support files, this is how to make them. It's one button, and it gives you one file,
`support-files.zip`, to send to whoever is helping you.

Follow the part for how you start the game:

- [VanaCore App](#vanacore-app): Retail, or any private server you've added to the App
- [CatsEyeXI Launcher](#catseyexi-launcher)

Or make it [in the game](#in-the-game), however you start it.

## Before you start

- **Make the problem happen first, then make the zip soon after.** Some files only go in if they're from the last 3 days.
- **If the game has frozen, wait 30 seconds before you close it.** VanaCore uses that time to record where it got stuck.
- The game can be open or closed when you make the zip.

## VanaCore App

The steps are the same for Retail and private servers. One zip covers all of them, so it doesn't matter which server is
picked.

1. Open the **VanaCore App**.
2. Click the **gear** at the top right, beside the X.
3. Click the **LOGS** tab.
4. Click **Package Support Files**.
5. A folder opens with `support-files.zip` selected. [Send that file](#sending-it).

To find it again later, look in the `support` folder where VanaCore is installed (the folder with `VanaCore.exe` in it).

## CatsEyeXI Launcher

1. Open the **CatsEyeXI Launcher** and stay on the **Home** page.
2. Click **Help & Logs** at the bottom left.
3. Click the green **Package Support Files** button.
4. A folder opens with `support-files.zip` in it, and the launcher says the files have been packaged.
   [Send that file](#sending-it).

To find it again later, look in the `support` folder where the launcher is installed.

The same button is in VanaCore's settings: click the **VanaCore logo** beside the account selector on Home, and it's on the
**Bugs & Support** tab. Use that one if you've been asked for [crash dumps](#crash-dumps).

## In the game

1. Type `/logs`.
2. Click **Package Support Files**.
3. A folder opens with `support-files.zip` selected. [Send that file](#sending-it).

It has what the VanaCore App's zip has, and goes in the `support` folder where VanaCore is installed.

## Sending it

Send `support-files.zip` on Discord to the person helping you, or in the support thread they pointed you to. Please say:

- **What happened**, and what you expected instead.
- **When it happened**, with your time zone, so it can be found in the logs.
- **Where you were and what you were doing**: the zone, and the menu, spell or addon you were using.
- **Which server you play on**: Retail, CatsEyeXI or another.
- **Whether it happens every time**, or only now and then.

A screenshot or short video helps too if it's something you can see.

Each new zip replaces the last one. If you're sending more than one, send the first before you make the next.

## What's in the zip

| | VanaCore App | CatsEyeXI Launcher |
| --- | --- | --- |
| VanaCore's logs | Yes | Yes |
| VanaCore's settings, with the username and password lines taken out | Yes | Yes |
| The lists of addons and plugins that load when the game starts | Yes | Yes, Ashita's too |
| The launcher's log, settings and lists of installed files | | Yes |
| A week of crashes, power losses and hardware errors from Windows | Yes, unless you turn it off | No |
| Your passwords | No | No |
| Chat logs | No | No |
| Crash dumps | No | Only if you tick the box |

The logs can include your character names, and folder names from your PC (which may include your Windows username). If you'd
rather not post that in public, send the zip in a direct message. It's an ordinary zip, so you can open it and look first.

The list from Windows is `windows-events.txt`. It has only the game's and VanaCore's own crashes, not other programs', and not your
Windows username. To leave it out, click the **gear** in the VanaCore App, then **SETTINGS**, and turn off **Windows events**.

If you've been asked to turn on packet logging (**Addon packets**, or `packets.addons=1`), those logs are in the zip too
and can include chat your addons sent. Send that zip in a direct message.

## Crash dumps

A crash dump is a large `.dmp` file VanaCore saves when the game crashes. Only send one if you're asked for it.

**Never post a crash dump in public.** It's a copy of part of the game's memory, so it can hold your login session, your
character and your chat. Send it in a direct message, only to the person who asked.

**VanaCore App:** crash dumps are never in the zip, so send them separately.

1. Click the **gear**, then **LOGS**, then **Open Folder**.
2. Find the newest file whose name starts with `crash-` and ends in `.dmp`. For a freeze it starts with `freeze-`, and for a
   DLSS or FSR crash, `dlss-crash-`.
3. Send that file. If it's too big for Discord, right-click it and compress it to a zip first.

**CatsEyeXI Launcher:**

1. On Home, click the **VanaCore logo** beside the account selector.
2. On the **Bugs & Support** tab, tick **Include Crash Dumps**.
3. Click **PACKAGE SUPPORT FILES**. The crash dumps are now in the zip, so this one goes in a direct message.

The box unticks itself when you close the launcher.

## If something goes wrong

**The zip can't be written.** The last one is probably still open. Close it and any program using it, then try again.

**There are no VanaCore logs.** Logging is on unless it's been turned off. In game, type `/vana logs on`, make the problem
happen again, then make a new zip.

**The App or launcher won't open.** Send the log file itself:

- VanaCore App: `logs\vanacore.log`, in the folder where VanaCore is installed.
- CatsEyeXI Launcher: `cexi.log`, in the folder where the launcher is installed, and
  `catseyexi-client\VanaCore\logs\vanacore.log`.

Don't zip up the whole `logs` folder: it can hold your chat logs and crash dumps.
