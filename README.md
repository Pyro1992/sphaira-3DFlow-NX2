# sphaira-3DFlow-NX2

A fork of [Sphaira](https://github.com/NaGaa95/sphaira), the homebrew menu, for the Nintendo Switch 2. It adds a
**Games & Emulators** tab: ports and emulators get a 3D cover flow of their own, and the homebrew list stays tidy.

![The Games & Emulators tab](assets/screenshots/games_flow.jpg)

Based on Sphaira 1.1.6. Everything else works as in the original.

## Installation

Download `sphaira.nro` from the [releases](https://github.com/Pyro1992/sphaira-3DFlow-NX2/releases) and copy it to
`/switch/sphaira/sphaira.nro` on the SD card. To have it open instead of the homebrew menu, also copy it to
`/hbmenu.nro` (keep the old file as `/switch/hbmenu.nro`). It is only for the Nintendo Switch 2.

## What this fork changes

### Games & Emulators tab

- **Your own sorting:** open the options (`X`) of a program and set `Category` to Game or Emulator. It moves to the new
  tab and leaves the homebrew list. Set it back to Homebrew at any time. `Choose programs` marks several at once.
- **3D view in four styles:** Cover Flow, Ring, Shelf and Stack. Press the left stick to change it.
- **Covers and title pictures:** no account or API key needed. Console games get their box from the free
  [Libretro collection](https://github.com/libretro-thumbnails) (about 17,800 games), PC games their pictures from
  Steam. For more choice, there is [SteamGridDB](https://www.steamgriddb.com) with a free API key. You can also choose a picture from the SD card, or put
  `cover.png` and `hero.png` (or `.jpg`) next to the `.nro`. Without a picture the icon of the program is shown.
- **Filter, order and look:** all, games or emulators; sorted by last played, name, size or most played, with favourites
  first. Background, reflections and animations can be changed or turned off.

The online search is on by default and sends the names of the marked programs to Steam (and to SteamGridDB if you
entered a key). Covers of the Libretro collection are downloaded from GitHub,
and opening the info page searches Wikipedia. Turn it off with `Find pictures online` in the options of the tab.

If the wrong game or none is found, type its full name under `Pictures`, `Name for the search`.

### Info page

Press `Down` (or touch `Info`) for the year, the play time and a description of the game. The text comes from Wikipedia in
the language of the console, or in English if there is none, and is kept on the SD card.

![The info page](assets/screenshots/info_page.jpg)

### Statistics

Press `Up` on a game to see how often it was started, the total play time, the last and the longest session, and a chart
of the last 14 days. Counting begins with the first start from this version.

![The statistics of a game](assets/screenshots/statistics.jpg)

### 3D view for the homebrew list

The homebrew list can have the same look: open its options (`X`), choose `3D View` and turn it on. It is off by default.
`ZL` / `ZR` jump five programs, pressing the left stick changes the style. It shows the icons, or your own `cover.png`
and `hero.png` next to the `.nro`, and does not search for anything online.

`Case size` chooses between square cases, which the icon fills, and tall ones:

![The homebrew list in the 3D view, icon only](assets/screenshots/homebrew_3d_icons.jpg)

![The homebrew list in the 3D view, tall cases](assets/screenshots/homebrew_3d_cases.jpg)

### Other changes

- Tabs at the top of the screen that switch the menus by touch.
- The new tab is the default right-hand menu. If you already use Sphaira, your saved choice is kept: change it in the
  theme options.
- The update check looks at the releases of this repository, so an update never replaces it with the official version.
- The new texts are available in English and German.

### Controls of the tab

| Button | Action |
|:--|:--|
| `Left` / `Right` or swipe | Choose a program |
| `A` | Launch |
| `X` | Options |
| `Up` | Statistics |
| `Down` | Info page |
| `ZL` / `ZR` | All, games, emulators |
| Press left stick | Change the style |
| Press right stick | Mark as favourite |

### Building this fork for Switch 2

This needs an `ounce-devkit` with `libounce/cmake/Switch2.cmake`, plus the dependencies listed
[further below](#building-from-source).

```sh
git clone https://github.com/Pyro1992/sphaira-3DFlow-NX2.git
cd sphaira-3DFlow-NX2
cmake -B build-switch2 -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/libounce/cmake/Switch2.cmake -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build-switch2 --parallel 8
```

Please report problems with the changes above in the issues of this fork, not to the authors of Sphaira.

---

The rest of this page is the original readme of Sphaira.

## Sphaira

A homebrew menu for the Nintendo Switch.

[See the GBATemp thread for more details / discussion](https://gbatemp.net/threads/sphaira-hbmenu-replacement.664523/).

[We have now have a Discord server!](https://discord.gg/pBybbdasfQ) Please use the issues tab to report bugs, as it is much easier for me to track.

## Showcase

|                          |                          |
:-------------------------:|:-------------------------:
![Img](assets/screenshots/homebrew.jpg) | ![Img](assets/screenshots/games.jpg)
![Img](assets/screenshots/appstore.jpg) | ![Img](assets/screenshots/appstore_page.jpg)
![Img](assets/screenshots/file_browser.jpg) | ![Img](assets/screenshots/launch_options.jpg)
![Img](assets/screenshots/themezer.jpg) | ![Img](assets/screenshots/web.jpg)
![Img](assets/screenshots/ownfoil_main.jpg) | ![Img](assets/screenshots/ownfoil_details.jpg)

## Bug reports

For any bug reports, please use the issues tab and explain in as much detail as possible!

Please include:

- CFW type (i assume Atmosphere, but someone out there is still using Rajnx);
- CFW version;
- FW version;
- The bug itself and how to reproduce it.

## FTP

FTP can be enabled via the network menu. It uses the same config as ftpsrv `/config/ftpsrv/config.ini`. [See here for the full list
of all configs available](https://github.com/ITotalJustice/ftpsrv/blob/master/assets/config.ini.template).

## MTP

MTP can be enabled via the Network menu.

## File association

Sphaira has file association support. Let's say your app supports loading .png files, then you could write an association file, then when using the file browser, clicking on a .png file will launch your app along with the .png file as argv[1]. This was primarly added for rom loading support for emulators / frontends such as RetroArch, MelonDS, mGBA etc.

```ini
path=/switch/your_app.nro
supported_extensions=jpg|png|mp4|mp3
```

The `path` field is optional. If left out, it will use the name of the ini to find the nro. For example, if the ini is called mgba.ini, it will try to find the nro in /switch/mgba.nro and /switch/folder/mgba.nro.

See `assets/romfs/assoc/` for more examples of file assoc entries.

## Installing (applications)

Sphaira can install applications and mod packages (nsp, xci, nsz, xcz, msp) from various sources (sd card, gamecard, ftp, usb).

For informantion about the install options, [see the wiki](https://github.com/ITotalJustice/sphaira/wiki/Install).

### Usb (install)

Sphaira uses its own USB protocol, not the tinfoil one (since 1.0.0), so tools that only support the tinfoil protocol, such as [ns-usbloader](https://github.com/developersu/ns-usbloader) and [fluffy](https://github.com/fourminute/Fluffy), do not work with it. Use the provided python script found [here](tools/usb_install.py). Install its requirements with `pip install -r tools/requirements.txt`, then run `python tools/usb_install.py game.nsp` while the USB install menu is open on the Switch.

### Ftp (install)

Once you have connected your ftp client to your switch, you can upload files to install into the `install` folder.

### Usb HDD (install)

Connected USB mass storage devices show up in the file browser (and as a dump location) under `mounts:/`,
installing from them works the same as installing from the sd card.

Supported filesystems are FAT12/16/32, exFAT and NTFS. NTFS is provided by
[NTFS-3G](https://github.com/tuxera/ntfs-3g) and can be turned off at build time with `-DENABLE_NTFS=OFF`.
EXT2/3/4 is supported as well but off by default, enable it with `-DENABLE_EXT4=ON`.

A few NTFS notes:

- Always eject the drive properly on Windows. If the journal is left dirty, sphaira replays it on mount, but only
  when `HDD write protect` is off.
- A drive left behind by Windows fast startup / hibernation is not mounted by default. `Mount hibernated NTFS`
  in the HDD options forces it, at the cost of the saved Windows session.
- NTFS is noticeably slower than exFAT. For installing large files, exFAT is the better choice.

### Ownfoil (install)

[Ownfoil](https://github.com/a1ex4/ownfoil) is a self-hosted Nintendo Switch library manager, automating library curation tasks and making backups available to install directly on your console.

Local servers are found automatically on the network, so there is no ip or port to type in. Each server can have both a local and a remote address, over http or https, and signs in with a user account.

The library is browsed by *content*, not by files: pick a game, a version and the dlc you want, and Sphaira works out which files it needs, however they are bundled (several nsp, or a multi content nsp / xci).  
Only what you picked is downloaded and installed. nsp, nsz, xci and xcz are supported, and a download survives a broken connection, resuming for up to 60s.

Entries are listed under `New games`, `Updates`, `DLC`, `All games` and `Search`, paginated and sortable. All artwork is served by the Ownfoil server, so the switch never connects to Nintendo's servers.

## Building from source

You will first need to install [devkitPro](https://devkitpro.org/wiki/Getting_Started).

Next you will need to install the dependencies:
```sh
sudo pacman -S switch-dev deko3d switch-cmake switch-curl switch-glm switch-zlib switch-mbedtls switch-ntfs-3g
```

`switch-ntfs-3g` is only needed for NTFS support on USB HDDs, configure with `-DENABLE_NTFS=OFF` to build without it.
For EXT2/3/4 support (`-DENABLE_EXT4=ON`) you also need `switch-lwext4`.

Also you need to have on your environment the packages `git`, `make`, `zip` and `cmake`

Once devkitPro and all dependencies are installed, you can now build sphaira.

```sh
git clone https://github.com/ITotalJustice/sphaira.git
cd sphaira
cmake --preset MinSizeRel
cmake --build --preset MinSizeRel
```

The output will be found in `build/MinSizeRel/sphaira.nro`

### Using Docker

If you would rather not install and manage devkitPro on your machine, the nro can be built in a docker container instead, with the following tool:

```sh
tools/nro-builder/build.sh [Release|Dev|Lite] [--send]
```

The first run builds the image, which holds the same devkitA64 toolchain the release workflow uses, plus ninja and ccache.
The first build takes longer but after that only what you changed is compiled.

`Release` is the default and is what the release workflow publishes. `Dev` skips LTO, so a one file change is immediate.

The output will be found in `build/<preset>/sphaira.nro`. Add `--send` to send it straight to the console over `nxlink` (enable it in the Network options) and follow its log.

## Credits

- [borealis](https://github.com/natinusala/borealis)
- [stb](https://github.com/nothings/stb)
- [yyjson](https://github.com/ibireme/yyjson)
- [nx-hbmenu](https://github.com/switchbrew/nx-hbmenu)
- [nx-hbloader](https://github.com/switchbrew/nx-hbloader)
- [deko3d-nanovg](https://github.com/Adubbz/nanovg-deko3d)
- [libpulsar](https://github.com/p-sam/switch-libpulsar)
- [minIni](https://github.com/compuphase/minIni)
- [GBATemp](https://gbatemp.net/threads/sphaira-hbmenu-replacement.664523/)
- [hb-appstore](https://github.com/fortheusers/hb-appstore)
- [haze](https://github.com/Atmosphere-NX/Atmosphere/tree/master/troposphere/haze)
- [nxdumptool](https://github.com/DarkMatterCore/nxdumptool) (for gamecard bin dumping and rsa verify code)
- [Liam0](https://github.com/ThatNerdyPikachu/switch-010editor-templates) (for ticket / cert structs)
- [libusbhsfs](https://github.com/DarkMatterCore/libusbhsfs)
- [libnxtc](https://github.com/DarkMatterCore/libnxtc)
- [oss-nvjpg](https://github.com/averne/oss-nvjpg)
- [nsz](https://github.com/nicoboss/nsz)
- [themezer](https://themezer.net/)
- [nx-versions](https://github.com/16BitWonder/nx-versions)
- [NX-Update-Checker](https://github.com/16BitWonder/NX-Update-Checker)
- Everyone who has contributed to this project!

---

The changes of this fork were created with help from AI (Claude) to speed up development.
