# Leonida: Off The Rails

Drive the trains of Leonida! A story mode mod for GTA VI on Linux, for the PengVIn launcher.

Take a freight job or a timetable in career mode, or spawn any train in sandbox. Pick up passengers for pay, earn driver ranks,
uncouple and run around your cars, and explore yards and sidings the game's own trains can't reach. You can even put your car or truck on the rails.

Created by **Amelia**. This mod was made with AI assistance.

> **This is a beta. It can freeze or crash the game, so save before you try it.**

## Download

**[Get the newest version](../../releases/latest)**. Take the file that starts with `OffTheRails-`, not the ones called "Source code".
What changed in each version is in the [changelog](CHANGELOG.md).

## You need

- Your own copy of the game, version **1.0.2.1**.
- The **PengVIn** launcher, and **VISE** from its mod browser. Without VISE this mod does not load.
- A Linux system from about 2024 or newer (glibc 2.38, as in Ubuntu 24.04 or Fedora 39).

## Install

1. Unzip the download and put the `OffTheRails` folder in your mods folder. The launcher's **Mods** tab shows which folder that is.
2. Turn on **VISE** and **Leonida: Off The Rails** in that tab, then start the game.

**To update:** quit the game, delete the old `OffTheRails` folder and put the new one in its place. Leave the `.pengvin` folder alone:
your own track is kept there.

**To remove:** get off the train, turn **Own track** off, quit the game and delete the `OffTheRails` folder.

## First drive

Stand next to the front of a train and press **T**. **W** is power, **S** brakes, **Space** is the emergency brake, and **T** again stops
the train and hands it back. **E** changes the next switch. **F12** opens the train menu with all the controls. The full manual is the `README.md` inside the download.

## Something went wrong?

[Report a bug](../../issues/new/choose). Copy `.pengvin/logs/OffTheRails.log` from your mods folder before you start the game again,
because the report asks for it. Everyone can read a report, so don't post the launcher's own logs without checking them for your name.

## Source code

The code is in this repository under the [MIT licence](LICENSE): you may use, change and share it, as long as you keep the copyright
notice with Amelia's name.

To build it on Linux you need a C++17 compiler and a copy of PengVIn's source, for its mod headers, which are not included here:

```sh
./build.sh path/to/PengVIn        # makes build/OffTheRails
./tests/run.sh path/to/PengVIn    # needs no game
```

## Credits

Created by Amelia, with AI assistance. Uses [VISE](https://github.com/letilav0/VISE) by letilav0, under
[its own MIT licence](LICENSE-VISE-MIT.txt). The object placer's list of names comes from
[Kerosene](https://github.com/ACDevkit/Kerosene), also under an [MIT licence](mod/LICENSE-KEROSENE-MIT.txt).

This is a fan project. It is not made or approved by the makers of the game, and contains none of the game's files.
