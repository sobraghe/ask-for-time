# Ask for Time

*[Leggi in italiano](README.it.md)*

**A companion app for [PlayGuard](https://github.com/boreale-labs/PlayGuard)** by [JigSawFr](https://github.com/JigSawFr), for modded Nintendo Switch consoles: it lets a child **ask for more play time**. The parent gets a notification on the phone and answers from the [parental control panel](https://github.com/sobraghe/parental-control-panel): accept, give a different amount, or decline.

![The six amounts to choose from](docs/ask.png)

## Works together with PlayGuard

This app is a companion to PlayGuard, not a parental control of its own: **without PlayGuard and its remote access it does nothing.** Each part has its job:

| Part | What it does |
|---|---|
| **[PlayGuard](https://github.com/boreale-labs/PlayGuard)** by [JigSawFr](https://github.com/JigSawFr), on the console | Applies the limits, the bedtime, the blocks and the PIN. Receives the orders through its agent, Boréale. **Required** |
| **[Parental Control panel](https://github.com/sobraghe/parental-control-panel)**, on your phone or computer | Shows PlayGuard's data and sends it your orders. **Required** to answer the requests |
| **Ask for Time (this app)**, on the console | Lets your child ask for more time. It can only ask: you decide in the panel, and PlayGuard adds the time |

The three parts talk through your MQTT broker. The console encrypts the notification and sends it straight to your phone. This is an independent project: for PlayGuard's own questions and problems, go to [its page](https://github.com/boreale-labs/PlayGuard).

## How it works

![From the request to the answer, in four steps](docs/flow.png)

*Demo data. The notification is an illustration: its look depends on the phone.*

1. The child opens the app and chooses 5, 10, 15, 20, 30 minutes or 1 hour.
2. The parents' phones receive a notification.
3. A parent taps it, chooses how many minutes to give, or declines.
4. The time is added by itself. The app shows the answer if it is still open.

## Requirements

- Nintendo Switch with [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere)
- PlayGuard 1.4.0 or later with remote access working. Tested on 1.4.0 and on a development build of the next version. With 1.4.0 the link must not use TLS
- The parental control panel, version 1.0.0 or later

## Install

1. Extract `Ask-for-Time.zip` to the root of the SD card. The app goes in its own folder: `switch/Ask-for-Time/Ask-for-Time.nro`.
2. On the phone, open the panel, go to **Advanced › Requests for more time** and tap **Turn on notifications on this device**. On iPhone and iPad, add the panel to the Home Screen first and open it from there.
3. Leave the panel open and start the app once on the console. The phone receives a confirmation notification.

Repeat step 2 for every phone, then open the app again with the panel open.

## Good to know

- **Ask before the time runs out.** When the console shows the time's up screen, no app can be opened.
- Opening the app from the HOME menu closes the game that is running: save first.
- Three requests a day (from 0.5.0), at most one every 10 minutes. The app shows how many are left. Every request counts, whether the answer is yes or no. A request without an answer expires after 3 hours.
- The app speaks English, Italian, French, German, Spanish, Portuguese and Dutch. It starts in the console's language; press **-** to change it.
- **Updates** (ZR) looks for a new version here on GitHub. From 0.5.0 the app also checks when it opens and tells you if there is one: you choose whether to update now or later. The file is checked (size and SHA-256) before it replaces the old one. Turn on **Include betas** (Y) there to also receive test versions, which may have bugs.

## Privacy

- The notification contains the console's name in the panel and the minutes asked for. The console encrypts it for each phone (Web Push), so Google, Apple or Mozilla deliver it without being able to read it. No other app or server is involved.
- The request also goes through your MQTT broker, like every PlayGuard message.
- The app does not contain the broker's token and does not read or change the parental controls. With PlayGuard 1.4.0, whose agent does not offer its link to other apps, it reads the broker's settings from PlayGuard's own file on the SD card and connects by itself. It does not copy or show them.
- On the SD card it writes only to `config/ask-for-time`. Do not share `notify.txt`: it holds the key to send notifications to your phones.

## Build

You need devkitPro (devkitA64, libnx, switch-tools), Python 3 and zip. Run `./build.sh`: the files end up in `build/`.

The release files were built with a toolchain assembled from the official newlib, libnx and switch-tools sources. **The default devkitPro settings in `build.sh` have not been tried yet**, so reports are welcome. Code comments are in Italian.

## Disclaimer

Use it at your own risk. This is an independent project, not affiliated with Nintendo and not made or endorsed by PlayGuard's author. Please report its problems here, not to PlayGuard.

## Problems and ideas

This is a young project, tried so far on two consoles. If something does not work or you have a suggestion, open an [issue](https://github.com/sobraghe/ask-for-time/issues). **Never attach `notify.txt` or `link.conf`**: they hold keys and tokens.

Changes come out first as a beta (marked *Pre-release*, for example `0.5.0-beta.1`) and become a normal release (`0.5.0`) once tested. A request like this one is also among [the ideas on PlayGuard's roadmap](https://github.com/boreale-labs/PlayGuard/issues/947).

## License and credits

[GPLv3 or later](LICENSE). By sobraghe.

- [boreale-link](https://github.com/boreale-labs/boreale-link) by JigSawFr (GPLv3 or later): the `bl_*` and `mqtt_*` files, used to talk to PlayGuard's agent and to the broker
- [micro-ecc](https://github.com/kmackay/micro-ecc) by Kenneth MacKay (BSD 2-Clause), in `source/uecc`
- [stb_truetype](https://github.com/nothings/stb) by Sean Barrett (public domain / MIT)
- [libnx](https://github.com/switchbrew/libnx) by switchbrew and contributors (ISC)
