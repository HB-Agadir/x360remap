![X360Remap](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/banner.webp)

# X360Remap 1.4.3

**The Studio for Windows is rebuilt: your whole library as covers, one page per game, an overlay for Xenia, and an installer.** On the console, the Games page gets the same covers, and devices plugged in at power-on now start by themselves.

> **Testers wanted:** share your logs, feedback and videos in the **[1.4.3 testers discussion](https://github.com/HB-Agadir/x360remap/discussions/17)**.

> **Offline only.** Taking a modified console onto Xbox Live can get it banned by Microsoft.

## Downloads

| File | For |
|---|---|
| **`X360Remap_1.4.3_console.zip`** | The Xbox 360: plugin, console Studio, Aurora cover, illustrated guide |
| **`X360RemapStudio-1.4.3-x64.msi`** | Windows, with an installer (new) |
| **`X360RemapStudio-1.4.3-win64.zip`** | Windows, without installing |

## New Studio for Windows

### All your games on one page

![Games page: console and PC games as covers](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/1.4.3/win_games.webp)

- **Your console's Aurora library and your PC games together**, as covers you browse with the wheel, the arrows or a letter.
- It finds **ISO, extracted folders, GOD and XBLA** games in the folders you choose.
- Covers come from XboxUnity, from Aurora, or from your own picture.
- **Play in Xenia** and **Camera Finder** are right under the cover.

### One page per game

![Game page of Metro 2033](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/1.4.3/win_game_page.webp)

- Sensitivity, dead zone, smoothing, curve, stick layout and mouse method, **saved for that game only**.
- It tells you at a glance if **direct aim** is ready, on the console and in Xenia.
- Direct aim in Xenia now uses the sensitivity and invert of the game's profile.

### Direct aim found by one player helps the others

- When Camera Finder finds a game's camera, you can **share the line**. Other players get it on the game's page and press **Try it**.
- A line is marked **confirmed once 5 different players have it**. The [public list](https://github.com/HB-Agadir/x360remap/tree/main/cameras) is updated once a day.
- **You choose:** the Studio asks once, and shares nothing without your yes.

### An overlay for Xenia

![In-game display page](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/1.4.3/win_display.webp)

- Your **keyboard and mouse drawn over the game**, with the keys of the running game's profile.
- **FPS, CPU, GPU and memory** on screen. **F8** shows or hides everything.
- F5, F6 and F7 are free again for Xenia. **F12** turns aiming off and gives the mouse back to the PC.

### Easier to set up

![How it works page](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/1.4.3/win_guide.webp)

- **How it works** is now one page with three paths: play on the PC, play on the console, set up the console.
- **Install & repair:** choose the hard drive or a USB stick.
- **Studio cover in Aurora:** one click in the *File* menu.
- **Unknown USB controller?** Plug it into the PC and the Studio guides you through the sticks, triggers and buttons.
- The Remap page is clearer, and **Send** turns green when there are changes to send.

## New on the console

| Games | One page per game |
|---|---|
| ![Console Games page](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/guide/img/games_en.webp) | ![Console game page](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/guide/img/game_en.webp) |

- **Games as large covers**, with the controller or the mouse. Each game has its page: direct aim, keys, turbo and macros, mouse settings.
- **No more replugging:** a controller, keyboard or mouse plugged in at power-on starts by itself after about 40 seconds, on any port of the console. Behind a USB hub, replug it. A USB stick or hard drive is never restarted.
- **Slim restarting about 5 s after Aurora loads:** 1.4.2 reset two fixed USB ports, which is wrong on some Slims. 1.4.3 resets only the ports where it sees your devices.
- **Swap players with Win+Shift+S:** the controller becomes player 1 and the keyboard and mouse player 2. Press again to swap back.
- **Keyboard and mouse dongles** (one receiver for both) play as one player.
- **Health Check** in Troubleshooting: describe the problem with your USB keyboard and send the report from the console.
- **USB port assistant:** a drawing of your console shows which port is which.
- **Illustrated guide** in English and Brazilian Portuguese, in the zip.

## What we tested

On one Slim console (dashboard 17559, X360Remap on a USB stick) and one PC:

- Direct aim in **Metro 2033** and **Metro Last Light** on the console.
- The new Games pages, the start at power-on, Win+Shift+S, the dongles, the Health Check and the USB port assistant.

## Known issues

- **Dashboard 17559 only.** On 17526 or older the plugin does not start: update the console first (for example with J-Runner).
- **Controllers that refused to start** (2563:0575 and 3537:2106): a fix is included, but not tried on the real controllers.
- **Slim restart of 1.4.2:** not confirmed yet by the tester who reported it.
- **DS4 / PS4 controller** (issue #14): a change is included, waiting for a tester's log.
- **Four more USB controllers** were added, and the guided setup of an unknown controller is new: neither was tried on real controllers.
- **Fat and E consoles, and consoles without a hard drive**, were not tested. Tell us your model in the discussion.
- **MSI installer:** checked on one PC only.

## Install

1. **Console:** unzip `X360Remap_1.4.3_console.zip` and follow `X360Remap_Guide.html`, or let the Studio for Windows install it.
2. **Windows:** run the `.msi`, or unzip the `-win64.zip`.
3. Install the plugin and the console Studio **together**: both must show **1.4.3**.

<details>
<summary><b>What is sent, and when</b></summary>

- **Problem reports** leave only when you click *Send a report*. They hold the plugin and Studio logs, your console model, your USB port map, the plugin lines of `launch.ini` and what you typed. IP addresses and your Windows user folder are hidden. You can add your name and GitHub login so we can answer you. Reports go to a private place first; a solved one may be published without your personal data.
- **Camera lines:** if you said yes, the Studio for Windows sends each new line you find, with the game's name and a random number that counts you once. Not your name or email.
- Yes or no, the Studio asks the server for the lines of the games in your library. Change your choice in *File > Address sharing*.

</details>
