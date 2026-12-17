# Wii Kubb

A 3D Kubb lawn game for the Nintendo Wii, run from the
[Homebrew Channel](https://wiibrew.org/wiki/Homebrew_Channel). Supports GameCube
controllers and Wiimotes.

## Put it on your Wii

1. Get the `apps/wiikubb` folder (from `dist/apps/wiikubb` after a build, or a release zip).
2. Put your Wii's SD card in your PC.
3. Copy the `wiikubb` folder into the `apps` folder at the top of the SD card, so you get
   `SD:/apps/wiikubb/boot.dol`, `meta.xml` and `icon.png`.
4. Put the SD card back in the Wii, open the Homebrew Channel, and pick **Wii Kubb**.

## Build it (command line)

Needs [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the `wii-dev` group.

```sh
export DEVKITPRO=/opt/devkitpro
export DEVKITPPC=$DEVKITPRO/devkitPPC
make package   # produces dist/apps/wiikubb
```

Task status and the Performance ideas table live in [docs/TASKS.md](docs/TASKS.md).
