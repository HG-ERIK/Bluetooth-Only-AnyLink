# Bluetooth Only AnyLink

Use Bluetooth controllers and headphones on a modded Xbox 360 with a USB Bluetooth adapter.

This is a fork of [AnyLink 360](https://github.com/Tupapa2712/AnyLink360) by Tupapa2712.

## Why I made this

I tried AnyLink 360 on the Xbox in the basement and it just shit itself. I couldn't
believe it wasn't possible to make it simple and working from the start, so I tried it
myself. Opus 5.6 was able to throw out about 80% of the code, and I fixed the bugs I ran into.

Don't take this as "this one is definitely better". It works on my setup, but I haven't
tested it on much else. If the original works for you, there is no need to switch.

## Bugs I fixed

- Xbox Bluetooth LE controllers dropped after 60 seconds, because the plugin ignored
  a request from the controller.
- Their pairing was only kept in memory, so it was gone after every restart.
- Rumble strength was calculated wrong on those controllers. It treated a 0-65535 value
  as if it was 0-255.
- Button presses could wait up to 16 ms, because the plugin kept going to sleep instead
  of waking up when data arrived.
- Spanish texts showed up with the language set to English.
- The Manager had texts on top of each other.

## Dumb stuff I found in the code

- A function that builds a Bluetooth command, throws it away and reports success.
  The "firmware loading" next to it only checks how big the file is, then says it's ready.
  Nothing even used that file, it was just sitting there.
- A function whose whole job is to return the same value you gave it.
- 3.6 MB of pictures pasted into the source code as 42,000 lines of numbers.
- It saved the last USB port to the config, loaded it back, and then never used it.
- `Sleep(1)` really waits about 14 ms on this console. The original's own comment says so,
  and the code used it anyway.
- The same code copied into several places.
- Seven files for the dongle and its firmware. Now it's one small module.
- The Manager was almost 8,000 lines in one file. Mine is under 400.

## What I threw out

- An FTP server and an internet speed test. In a Bluetooth app. Why?
- Steam Controller support.

These were not dumb, I just wanted a simple Bluetooth plugin. If you use any of them,
stay with the original:

- USB Ethernet adapters (a USB stick with a LAN port, for faster wired internet).
- The Xbox Wireless Adapter.
- Wired headsets (USB, or plugged into the controller).

## Install

1. Download the zip for your console from [Releases](https://github.com/HG-ERIK/Bluetooth-Only-AnyLink/releases/latest): `XeUnshackle` for ABadAvatar / XeUnshackle, `RGH-JTAG` for RGH or JTAG.
2. Unzip it and copy the folder to your USB stick or hard drive.
3. In DashLaunch, set `plugin.xex` from that folder as **plugin 1** and save. If plugin 1 is already used, move that plugin to a free slot.
4. Plug in the Bluetooth adapter and restart the console.

## Use

Wait about a minute after the console starts. Open `manager.xex`, hold the pairing button on your controller or headphones until the light flashes, and choose Search. Paired devices are saved.

## Tested

| What | Tested with |
|---|---|
| Console | Phat Jasper with XeUnshackle |
| Bluetooth adapter | ASUS USB-BT500 (Realtek RTL8761BU) |
| Controller | Xbox Series controller |

Not tested yet: the RGH/JTAG build, headphones, PlayStation controllers, wired
controllers and other Bluetooth adapters.

## It doesn't work for me

Sorry! I only have this one setup to test with. Please
[open an issue](https://github.com/HG-ERIK/Bluetooth-Only-AnyLink/issues/new) and write down
your console, your Bluetooth adapter, your controller or headphones, and what happened.

To uninstall, remove the plugin line in DashLaunch and delete the folder.

## Build

Needs the Xbox 360 XDK. Run `package.bat`; the zips end up in `dist`.

## Credits

Original project by [Tupapa2712](https://github.com/Tupapa2712/AnyLink360), which has no license file. The Manager uses Microsoft's Selawik font (SIL Open Font License).
