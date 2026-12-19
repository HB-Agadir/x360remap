![X360Remap](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/banner.webp)

# X360Remap 1.4.3

> **Testers wanted:** share your logs, feedback and videos in the **[1.4.3 testers discussion](https://github.com/HB-Agadir/x360remap/discussions/17)**.

> **Offline only.** Taking a modified console onto Xbox Live can get it banned by Microsoft.

Play Xbox 360 games with a USB keyboard and mouse: the console sees a normal controller.
Three parts in this release: the console plugin, the console Studio, and the Studio for Windows
(now an MSI installer). All three show **1.4.3** on their Support page / log.

## Tested on the console (one Slim, X360Remap installed on a USB stick)

- **Direct aim** (the mouse moves the game camera, no stick emulation): Metro 2033 and
  Metro Last Light. In Metro 2033 the camera search found the camera, the player confirmed it,
  and the line was saved and used after a restart.
- **Console Studio, Games page**: your library is now a row of large covers you move through with the
  controller or the mouse. Each game has its own page: direct aim, keys, turbo and macros, mouse
  settings. The pages are named Remap and Games like on Windows, and "How it works" lists the new shortcuts.
- **Shared camera lines**: a line found by one player can be sent from the Studio for Windows
  and fetched by others, from the game page. It is marked "test" until 5 different players found
  the same one. The Studio for Windows asks once, at the first start, if you want to share
  the lines you find. Nothing is shared without your yes.
- **Health Check** in Troubleshooting, with a description you can type with the USB keyboard
  (accents, Shift, AltGr). Send a report from there.
- **Keyboard and mouse dongles** (one receiver): keyboard and mouse play as one player.
- **Controllers**: a USB controller that already worked (0079:0006) still works.
- **Devices plugged at power-on** start working by themselves, without replugging: the plugin
  restarts only the USB ports that hold a controller, keyboard or mouse. A USB stick or hard drive
  is never restarted, on any port (tested with the stick on a front port where a keyboard was used).
- **Swap players (Win+Shift+S)**: the controller becomes player 1 and the keyboard and mouse
  player 2, both keep working. Press again to swap back. The choice stays after a restart.
- **USB port assistant** (Troubleshooting): each plug now names its own port, even after a quick
  replug; ports already named show green at once. Use "Start again" once if your old map looked off.
- **Studio for Windows**:
  - redesigned: Remap, Games (your Aurora library with covers), PC overlay, guide;
  - play in Xenia with direct aim, using the game profile's sensitivity and invert;
  - F5/F6/F7 are no longer used while you play from the Studio (they are Xenia shortcuts);
    F12 off gives the mouse clicks back to the PC;
  - "Put the Studio's cover in Aurora" in Install & repair: the Studio gets its own tile in Aurora.

## Should work, not tested by us yet (Known issues)

- **Controllers that refused to start** (two reports of 15 December: 2563:0575 and 3537:2106).
  The plugin now skips the step those controllers refuse. Tested only on the PC with recorded
  data, not on those controllers. If yours still does not work, send a report from the Health Check.
- **DS4 / PS4 controller keep-alive** (issue #14): waiting for the tester's log.
- **Four more USB controllers** set up from x360ce's most-used settings: not tried on real pads.
- **Setting up an unknown USB controller from the PC** (guided stick and trigger capture): not tried on a real pad yet.
- **Public camera list**: shared lines are published once a day in `cameras/` of this repository,
  without any player id. New in this release, not run yet on real sharing between 5 players.
- **MSI installer**: built and checked on one PC.
- **Dashboard / kernel**: only 17559 (the last one) is supported. On 17526 or older the plugin
  does not start: update your console to 17559 (for example with J-Runner).
- **Console without a hard drive, or Fat / E models**: we test on one Slim only. Tell us your model
  in the GitHub discussion.

## Problem reports

The Studio sends a problem report only when you click Send a report. It contains the plugin and
Studio logs, your console model, your USB port map, the plugin lines of launch.ini and what you
typed. IP addresses and your Windows user folder are hidden. You can add your name and GitHub login
in the Studio for Windows (Console connection > Problem reports) so we can answer you on GitHub.
Reports go to a private place first; a solved one may be published without your personal data.
Shared camera lines: if you said yes, the Studio for Windows sends each new line you find by itself,
with the game's name and a random number that counts you once (not your name or email). Yes or no, it
asks the server for the lines of the games in your library. Change your choice in File > Address sharing.

## Install

- Console: `X360Remap_1.4.3_console.zip`. Copy `X360Remap.xex` and the `X360RemapStudio` folder
  (see `X360Remap_Guide.html` in the zip, English and Brazilian Portuguese), or let the Studio for Windows install it.
  The zip also has the Studio's Aurora cover in `Aurora_cover`; the guide says where it goes.
- Windows: run `X360RemapStudio-1.4.3-x64.msi`, or unzip `X360RemapStudio-1.4.3-win64.zip` to use it
  without installing.
- Install the plugin and the console Studio together: both must show 1.4.3.
