<h1 align="center">Super Smash Bros. Brawl for PlayStation 3</h1>

<p align="center">
  <a href="https://discord.gg/RJD3N5F3x9"><b>Join our Discord</b></a> for help, news and feedback
</p>

> Found a problem? [Tell me here](https://github.com/jpolo1224/brawl-ps3/issues) or on Discord, and add `log.txt` from the game's folder if you can.

Super Smash Bros. Brawl on the PlayStation 3, with **Project + and online play**. It isn't an emulator: the Wii and the PS3 both have PowerPC processors, so the game's own code runs directly on the console.

> **US version only, in English only.** You need the US disc of Brawl (RSBE01), **revision 2**. This goes for both Regular Brawl and Project +. Other regions and revisions will not work. Dolphin shows both in the game's properties.

## What's in it

- **Two games in one package.** Pick Regular Brawl or Project + when you start.
- **Online play in Project +,** through [Brawl Online](https://brawlonline.net). You play against people on PS3 and PC. It uses rollback, so your buttons respond quickly even when the connection is not perfect.
- **Your account on the PS3.** Create one or sign in on the console, no computer needed.
- **Local multiplayer** in both games, with up to four controllers. The first one that presses a button is player 1, the next one player 2, and so on.
- **720p widescreen,** with a 60 FPS target.
- **A settings menu.** Press Select + Start to change the volume, buttons and vibration.
- **Music in the start menu.** Press R1 to switch between two songs. Trophy Gallery comes from your own disc, and Rest Area comes from your copy of Project +. No music is included in the package.

Regular Brawl is offline only.

## What you need

- A PlayStation 3 that can run homebrew, or [ARMSX3](https://github.com/ARMSX2/ARMSX3) on Android.
- Your own copy of Super Smash Bros. Brawl, **US version, revision 2**. The game is not included.
- [Dolphin](https://dolphin-emu.org) on a computer, to extract the disc.
- A USB drive formatted as FAT32, 8 GB or bigger. To copy the game and Project + in one go, 16 GB. No drive that big? [Use FTP](#no-usb-drive-use-ftp).
- About 7 GB of free space on the console, or about 9 GB with Project +.
- For Project +: an internet connection on the console, or your own download of **Project + v3.2.1, Wii Lite**, from the [Project + site](https://projectplusgame.com).

## Set up the game

1. Install `brawl-ps3.pkg` like any other package.
2. In Dolphin, right-click the game and choose **Properties**. In the **Filesystem** tab, right-click the disc and extract all of it.
3. Copy the extracted folder to the USB drive. It has the folders `sys` and `files` in it, and its name doesn't matter.
4. Plug the drive in and start the game. It copies everything to the console, so you only need the drive once.

**Why not the ISO itself?** Wii discs are encrypted, and the port doesn't include Nintendo's keys. Dolphin extracts the disc for you, and you only have to do it once.

### No USB drive? Use FTP

1. Install `brawl-ps3.pkg` and extract the disc with Dolphin, as above.
2. Start an FTP server on the PS3. multiMAN and webMAN both have one.
3. From your computer, copy the `sys` and `files` folders into `/dev_hdd0/game/BTSTPS301/USRDIR/disc/`. Create the `disc` folder if it isn't there.
4. Start the game. It checks the files once, then you can play.

It's about 7 GB, so a wired connection saves a lot of time.

## Add Project +

Set up the game first. Project + uses the same disc files.

**Download it on the PS3.** Choose **Project +** in the start menu. The console downloads the official v3.2.1 Wii Lite release, about 1.5 GB, straight from the Project + team's own page. You can stop and go on later.

**Or copy it from USB.**

1. Unzip your Project + v3.2.1 Wii Lite download.
2. Copy the folder named `Project+` to the USB drive. Leave everything inside it as it is.
3. Plug the drive in and start the game. It asks whether to copy Project +. Choose **Yes**.
4. Choose **Project +** in the start menu.

## Play online

Start Project + and create an account or sign in when it asks. If you skip it, it asks again when you choose Online.

**With friends**, go to **Online**, then **With Friends**:

- **Room, for 2 to 4 players:** one player chooses **Create Room** and gives the others its 4-letter code. They choose **Join Room** and enter it.
- **Direct, for 1 on 1:** each player enters the other's own player code.

**With anyone:** choose **Unranked** or **Ranked** to be matched with another player.

Use a wired connection if you can.

## Controls

| Button | What it does |
| --- | --- |
| Left stick | Move |
| Right stick | Smash attacks |
| Cross | Attack, OK |
| Circle | Special move, back |
| Square or Triangle | Jump |
| L1 or R1 | Grab |
| L2 or R2 | Shield |
| D-pad | Taunts |
| Start | Pause |
| Select + Start | Settings |

**Moving with the D-pad:** set **Move with** to **D-pad** in the settings (Select + Start). The left stick then does nothing. **D-pad, swapped** puts the taunts on the stick. To walk and to do tilt attacks, set one of the buttons to **Walk** and hold it. If only one of you wants the D-pad, pick them under **D-pad player**; the others keep the left stick.

## How you can help

Play a few matches, then [open an issue](https://github.com/jpolo1224/brawl-ps3/issues) with:

- **Your console:** model, and whether it runs CFW or HEN.
- **What you saw:** which game, which characters and stage, and whether it was smooth. Crashes, freezes, wrong colors and sound problems are all worth reporting.
- **Online:** whether you got a match, and who you played (PS3 or PC).
- **The log file:** `dev_hdd0/game/BTSTPS301/USRDIR/log.txt`. Copy it before you start the game again, because every start writes a new one.

"It worked fine" is useful too!

## About the code

No game file is in this repository. The game's code is translated on your own computer from your own disc.

`ps3/gx` is the renderer of [mkwps3](https://github.com/rooklz/mkwps3) by rooklz, with changes. Licence: GPL-3.0 or later (LICENSE), other notices are next to the files they are about.

`online` is the part that plays over the network: [Brawl Online](https://github.com/sarahkittyy/brawlonline.net) by sarahkittyy (GPL-2.0 or later), with parts of Dolphin. `online/fetch.sh` gets its source at the commit the port uses, and `online/patch.py` makes the changes a PS3 needs. The plug-in for Project + is Brawl Online's fork of brawlback-asm by the Brawlback Team (MIT).

## Thank you

To sarahkittyy for [Brawl Online](https://brawlonline.net) and for letting this port use it, to Hero88go and Seimy for the [Wii version of Brawl Online](https://github.com/seiiimy/brawl-online-wii) (GPL-3.0 or later), whose way of playing frames again helped with the rollback here, to the Project + team, to rooklz for the renderer of [mkwps3](https://github.com/rooklz/mkwps3), to the Dolphin team, and to the PS3 homebrew community behind PSL1GHT. None of this would exist without them.

This is a free fan project, not affiliated with or endorsed by Nintendo or Sony.
