# Better AnyLink 360

Use Bluetooth controllers and headphones on a modded Xbox 360 with a USB Bluetooth adapter.

This is built on [AnyLink 360](https://github.com/Tupapa2712/AnyLink360) by Tupapa2712. We rewrote most of it and fixed what was broken: Xbox controllers no longer drop after a minute, input delay is lower, everything is in English, and it has a new, simple Manager. It has about 80% less code.

## Install

1. Download the zip for your console from [Releases](https://github.com/HG-ERIK/Better-AnyLink-360/releases/latest): `XeUnshackle` for ABadAvatar / XeUnshackle, `RGH-JTAG` for RGH or JTAG.
2. Unzip it and copy the `Better AnyLink 360` folder to your USB stick or hard drive.
3. In DashLaunch, set `plugin.xex` from that folder as **plugin 1** and save. If plugin 1 is already used, move that plugin to a free slot.
4. Plug in the Bluetooth adapter and restart the console.

## Use

Wait about a minute after the console starts. Open `manager.xex`, hold the pairing button on your controller or headphones until the light flashes, and choose Search. Paired devices are saved.

## Tested

Tested on a Jasper with XeUnshackle, an ASUS USB-BT500 adapter and an Xbox Series controller. The RGH/JTAG build, headphones and PlayStation controllers are included but not tested yet.

To uninstall, remove the plugin line in DashLaunch and delete the folder.

## Build

Needs the Xbox 360 XDK. Run `package.bat`; the zips end up in `dist`.

## Credits

Original project by [Tupapa2712](https://github.com/Tupapa2712/AnyLink360), which has no license file. The Manager uses Microsoft's Selawik font (SIL Open Font License).
