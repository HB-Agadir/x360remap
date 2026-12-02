![X360Remap](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/banner.webp)

# X360Remap 1.4.2 Preview

> **A preview.** It builds on 1.4.1 with what you asked for most: install it anywhere, use it with only a controller, see what you change before it is saved, and send a report in one click. Tested on one console (Slim) so far: your reports decide what goes into the final version.

> **Testers wanted:** share your logs, feedback and videos in the **[1.4.2 testers discussion](https://github.com/HB-Agadir/x360remap/discussions/12)**.

> **Offline only.** Taking a modified console onto Xbox Live can get it banned by Microsoft.

## Downloads

- **`X360Remap_1.4.2-pre_console.zip`** - the console files: `X360Remap.xex` (plugin), the `X360RemapStudio` folder with `X360RemapStudio.xex`, and `X360Remap_Guide.html` (full guide in **English and Arabic**). No optional file any more: the front USB ports work by themselves.
- **`X360RemapStudio-1.4.2-pre-win64.zip`** - X360Remap Studio for Windows.

**Version check:** the Studio's *Support* page and the first line of `X360Remap_plugin.log` must both say **1.4.2-pre**. Always install the plugin and the Studio **together**.

## Highlights

### Works on a fresh install, on any drive
- **Install anywhere:** internal hard drive, external drive or **USB stick**, in your own folders and sub-folders. The Studio can be started straight from the file browser, without adding it to Aurora.
- **Mouse and keyboard in the Studio on every console.** On some consoles the plugin cannot open `HDD:` and the Studio received no mouse or keyboard at all. The Studio now reads them straight from the plugin's memory, on any drive, with no file in between.
- **Every mouse works in the Studio**, not only the first one found (some mice moved in games but not in the Studio).
- **Front USB ports without replug, by default.** About 40 s after power-on the plugin restarts the two front ports of the Slim, one after the other: a keyboard, mouse or dongle plugged in at power-on comes back by itself. Nothing to copy any more. The Wi-Fi card is not touched; rear ports still need a replug.

### In-game display
- **No more flicker:** the drawing is now done by the GPU right after the game's own picture, by default. In 30 FPS games the controller drawing and the console info used to tremble.
- **Console info, your way:** choose what is shown (FPS, temperatures, clock, USB, free disk, free memory, network), in a **row or a column**, in any **corner**.
- The preview picture of the page is built in.

### Controllers
- **Original Xbox 360 controllers** (wired or wireless) and **USB controllers** on the Controller page: remap, **turbo** and **macros per game**. Original controllers are remapped in games only, so the dashboard and the Guide stay normal.
- **Players separate or merged** from the Controller page, or with **Scroll Lock** in game.
- **The whole Studio works with a controller only:** LB / RB change page, the stick or D-pad moves, A selects, B goes back. A controller can even remap itself.

### Nothing changes behind your back
- **Every remap asks first:** after you press the new key or button, the Studio shows *"In games, A will come from: Space"* with **Confirm / Cancel**. The controller wizard asks once at the end; Cancel puts all the old buttons back.
- **Leaving the Studio the usual way:** a small cross at the top right, **B** on the main page, or the Guide button. Nothing in the Studio moves while the Guide is open.

### Problem reports
- When the plugin notes a real problem, the Studio offers to **send a report** the next time you open it. **Nothing is sent without your OK**, and no personal data is sent.
- **Send a report** any time: *How it works > Something does not work?* on the console, or *Logs > Send a report* in the Windows Studio.

### A Studio that explains itself
- **How it works** is rebuilt: 5 topics (get started, the pages, in-game shortcuts, game profiles, problems), each with a button to the right page. The **Game profiles** page and **Scroll Lock** are finally explained.
- **New look:** an animated Xbox 360 style background and icons on every topic.

### Windows Studio
- Welcome page: play on the **console**, in **Xenia**, or **both**.
- **Direct aim** page for Xenia, and a virtual controller for Xenia.
- **Send a report** from the Logs window.

## Screenshots

| | |
|---|---|
| ![Keyboard & mouse](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/studio_keyboard_mouse.webp) | ![Game profiles](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/studio_game_profiles.webp) |
| ![Controller](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/studio_controller.webp) | ![In-game display](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/studio_ingame_display.webp) |
| ![Console info options](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/studio_console_info_options.webp) | ![How it works](https://raw.githubusercontent.com/HB-Agadir/X360Remap/main/docs/media/studio_how_it_works.png) |

## Install

1. Copy `X360Remap.xex` and the `X360RemapStudio` folder to your console (hard drive or USB stick, any folder).
2. In DashLaunch, load the plugin **and xbdm**, and remove hiddriver360 if present.
3. Reboot. Start the Studio from Aurora or straight from the file browser.

Or let the Windows Studio do it from your PC: *File > Install X360Remap on the console*.

## Known issues

- The automatic front-port restart follows the Slim's port map. On a Fat console it may restart other ports: tell us what you see (the log says which ports).
- Rear USB ports still need a replug when a device was plugged in at power-on.
- Quitting some games through the Guide (Aurora Home) can hang the picture (seen with Metro 2033). Power the console off and on.

## Thanks

To every tester who sent logs, videos and reports: this version is built on them.

Support the project: [ko-fi.com/x360remap](https://ko-fi.com/x360remap)
