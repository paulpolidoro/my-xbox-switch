# Meu Xbox

English | [Português (Brasil)](README.pt-BR.md)

Unofficial Nintendo Switch homebrew client for Xbox Remote Play.

Meu Xbox streams your own Xbox One or Xbox Series console to a modified Switch. The interface is built for a controller, opens in Brazilian Portuguese, and starts at Microsoft sign-in before showing the consoles on the account.

This project is a fork of [LunarNX](https://github.com/thinkzhou/LunarNX), kept as an Xbox-only client. Source: [paulpolidoro/my-xbox-switch](https://github.com/paulpolidoro/my-xbox-switch).

> [!WARNING]
> Meu Xbox is early-stage homebrew. It needs a modified Nintendo Switch that can run NRO applications. It does not run on an unmodified retail console.

## What it does

- Microsoft sign-in with a QR code or a device code, entered on a phone or computer
- Saved sign-in, so the next launch can open the console list directly
- List of Xbox consoles registered to the account
- Connect to a console that is on, or wake one that is in connected standby
- Optional Xbox IPv4 address when the automatic route is not enough
- 720p, 1080p, and 1440p, with bitrate from 5 to 30 Mbps
- H.264 video, audio, and controller input over the Xbox remote session
- Face-button swap, custom button mapping, and vibration
- Xbox Guide button from the Switch Home button, from **L + R + Plus**, or from the stream menu
- In-stream menu with performance stats, settings, mapping, resume, and disconnect
- Interface in Brazilian Portuguese, English, Simplified Chinese, and Traditional Chinese

Remote Play still depends on the console settings, the Microsoft account, NAT, and the network. A connection that works on one network can fail on another.

## Requirements

- A Nintendo Switch that can run homebrew, usually with Atmosphere
- Homebrew Menu opened with title override, so the app gets full memory
- A stable 5 GHz Wi-Fi connection, or a wired connection
- An Xbox One or Xbox Series console with remote features enabled
- The Microsoft account that owns that console

Opening the app from the Album uses applet mode. That mode does not have enough memory for discovery and streaming. The app stops on a page that explains how to launch it from the Homebrew Menu instead.

## Installation

The build writes the package as `my-xbox.nro`. The home menu title is **Meu Xbox**. A new install creates the `my-xbox` folder and stores sign-in, `config.json`, and `lunarnx.log` there.

1. Build the NRO, or copy a build you already have. The Docker build writes it to `build/switch/my-xbox.nro`.
2. Put it on the SD card at:

   ```text
   sdmc:/switch/my-xbox/my-xbox.nro
   ```

3. From the Switch HOME menu, hold **R** and launch any installed game. Keep holding **R** until the Homebrew Menu appears.
4. Open **Meu Xbox**.

Do not share `sdmc:/switch/my-xbox/`. That folder can hold the Microsoft token, `config.json`, console identifiers, and `lunarnx.log`.

## Getting started

1. On the sign-in screen, choose **Entrar**.
2. Scan the QR code with a phone on the same network, or open the shown address and type the code.
3. After Microsoft accepts the login, the console list opens. A saved session skips this step next time.
4. Choose **Encontrar meu Xbox** if the list is empty.
5. Select a console marked ready, or one in standby that can be woken.
6. Open **Configurações** before connecting if you want another resolution, bitrate, button layout, or Xbox IP.

Sign-out returns to the Microsoft login screen. Video and language changes apply as labeled in settings: stream options on the next connection, language after the app is opened again.

## Settings

| Setting | Options |
| --- | --- |
| Language | System, Brazilian Portuguese, English, Simplified Chinese, Traditional Chinese |
| Resolution | 720p, 1080p, 1440p |
| Bitrate | 5, 10, 15, 20, or 30 Mbps |
| Swap A/B and X/Y | Off by default. Swaps the two pairs while playing |
| Xbox IP | Empty uses the normal route. A valid IPv4 is sent as the preferred console address |

Start at 720p when the network is uncertain. 1080p and 1440p need a cleaner link.

## Controls

Face buttons follow the physical position on the controller, so the bottom, right, left, and top buttons match the Xbox layout.

| Nintendo Switch | Xbox |
| --- | --- |
| B (bottom) | A |
| A (right) | B |
| Y (left) | X |
| X (top) | Y |
| L / R | LB / RB |
| ZL / ZR | LT / RT |
| Minus | View |
| Plus | Menu |
| Home, or L + R + Plus | Xbox Guide |
| Stick clicks | L3 / R3 |
| D-pad and sticks | D-pad and sticks |

ZL and ZR are digital on the Switch, so each trigger is sent as either fully released or fully pressed.

The mapping screen can assign a single button or a combination to each Xbox function. **Minus + Plus** stays reserved for disconnect. The Capture button can be mapped; the app takes it over only while a mapping uses it, then gives screenshot behavior back when the stream ends.

During a stream:

- Swipe left from the right edge of the touch screen to open the stream menu. Press **B** or swipe back to close it.
- The menu can show performance, change stream settings, edit the mapping, send the Xbox button, try to resume, or disconnect.
- Press **Minus + Plus together twice within three seconds** to stop. The menu also asks for a second confirmation before disconnecting.

## Troubleshooting

- **The app does not start, or it shows the launch-mode page:** leave the app, hold **R** while starting a game, and open Meu Xbox from the Homebrew Menu. Do not launch it from the Album.
- **The picture stutters or breaks up:** use 5 GHz Wi-Fi, move closer to the access point, reduce other traffic, or drop to 720p and a lower bitrate.
- **No Xbox appears:** turn the console on, enable remote features, and confirm it is on the same Microsoft account. Then choose **Encontrar meu Xbox**.
- **The console is listed as offline:** remote features are off, or the console cannot be woken from the current power state.
- **The connection fails:** confirm the Xbox is on and reachable. If the automatic route fails, set the console IPv4 in settings and try again.
- **Login code fails or expires:** check Wi-Fi and start sign-in again to get a new code.

## Build

Switch builds use Docker and devkitA64. See [docs/development.md](docs/development.md) for the rest of the contributor workflow.

```sh
docker run --rm --platform linux/amd64 -v "$PWD:/work" -w /work \
  devkitpro/devkita64:20251117 bash -lc '
    set -e
    export DEVKITPRO=/opt/devkitpro
    export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
    make -f Makefile.switch -j$(nproc) \
      NETWORK_DIAG=0 CURL_PROVIDER=moonlight CURL_VERIFY=0 \
      CURL_VERBOSE=0 CURL_TIMEOUT_MS=30000
  '
```

The NRO is written to `build/switch/my-xbox.nro`. Real Switch hardware is the compatibility target.

## Credits and license

Meu Xbox is maintained by [paulpolidoro](https://github.com/paulpolidoro) and is based on [LunarNX](https://github.com/thinkzhou/LunarNX) by thinkzhou. The streaming stack also uses [libpeer](https://github.com/sepfy/libpeer), [Borealis](https://github.com/XITRIX/borealis), [FFmpeg](https://github.com/FFmpeg/FFmpeg), [libnx](https://github.com/switchbrew/libnx), [deko3d](https://github.com/devkitPro/deko3d), and [Moonlight-Switch](https://github.com/XITRIX/Moonlight-Switch). Protocol behavior was studied with [XStreaming](https://github.com/Geocld/XStreaming). The full list is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The Xbox client code is available under the MIT License. PlayStation sources remain in the tree under `src/ps/` and are covered by the AGPL-3.0 terms of chiaki-ng when that path is built and linked. The current Switch build does not link that path. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Meu Xbox is not affiliated with, authorized by, or endorsed by Microsoft, Xbox, Nintendo, or the maintainers of the projects above. Product names and trademarks belong to their owners.
