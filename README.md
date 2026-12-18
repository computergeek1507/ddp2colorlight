# ddp2colorlight

Receives **DDP** (UDP 4048) from xLights/FPP/etc. and drives a **Colorlight receiver card**
(5A-75, 5A-75B, 5A-75E, i5A, ...) directly over raw Ethernet. A C++ successor to
[E131Colorlight](https://github.com/computergeek1507/E131Colorlight), for Linux and Windows.

Two programs share the same engine:

- **`ddp2colorlight-gui`**: Dear ImGui window
- **`ddp2colorlight`**: headless command line (services, scripts, a Pi without a desktop)

![GUI](docs/gui.png)

## Download

Prebuilt Linux and Windows binaries are on the
[Releases](https://github.com/computergeek1507/ddp2colorlight/releases) page:

- **[latest](https://github.com/computergeek1507/ddp2colorlight/releases/tag/latest)**: rolling
  prerelease, rebuilt on every commit to `main`
- **v\*** tags: tested releases

Builds of every branch and PR are also available as artifacts on the
[Actions](https://github.com/computergeek1507/ddp2colorlight/actions) tab.

To publish a release, push a tag: `git tag v1.0.0 && git push origin v1.0.0`.

## Windows

1. Install [Npcap](https://npcap.com) with the normal installer (no SDK needed).
2. Run `ddp2colorlight-gui.exe`. Both exes are statically linked and need no other DLLs.

If Npcap was installed with "Restrict Npcap driver's access to Administrators only",
run the program as Administrator.

## Linux

```sh
sudo apt install build-essential cmake libx11-dev libxrandr-dev libxinerama-dev \
                 libxcursor-dev libxi-dev libgl-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
# raw sockets need CAP_NET_RAW (or run with sudo)
sudo setcap cap_net_raw+ep build/ddp2colorlight build/ddp2colorlight-gui
./build/ddp2colorlight-gui
```
Dear ImGui and GLFW are downloaded by CMake. For a CLI-only build (no X11/GL packages needed)
add `-DDDP2CL_GUI=OFF`. GLFW is built for X11, which also runs under XWayland.

### Cross-compiling the Windows exes on Linux
```sh
sudo apt install mingw-w64
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j
```
On distros without the `-posix` compiler names, remove `-posix` from the toolchain file.

## GUI

- **Interface:** the network port wired to the card (Windows shows the adapter name,
  hover for the device path). Use **Refresh** after plugging in a USB adapter.
- **Width x Height:** total display size in pixels, same as the old app.
- **DDP port / Start channel / Input order:** must match the xLights controller/model.
- **Brightness / Card brightness / Gamma:** change live while running.
- **Test pattern:** switch on/off and change pattern live.

Output settings are locked while running; press Stop to change them. Settings are saved on
Start and on exit to `%APPDATA%\ddp2colorlight\settings.ini` or
`~/.config/ddp2colorlight/settings.ini`. `ddp2colorlight --saved` runs headless with them.

## Command line

```
ddp2colorlight -i <iface> -w <width> -H <height> [options]
```

| Option | Meaning |
|---|---|
| `-i, --iface` | NIC wired to the card: number from `--list`, name, or part of the description |
| `-l, --list` | List interfaces |
| `--saved` | Use the settings saved by the GUI |
| `-w, -H` | Display width/height in pixels |
| `-p, --port` | DDP port (4048) |
| `-b, --bind` | Listen only on this local IP |
| `-s, --start-channel` | 1-based DDP start channel (1) |
| `-o, --order` | Channel order of incoming data (RGB) |
| `-B, --brightness` | Brightness %, scales the pixel data (100) |
| `--card-brightness` | Brightness value sent to the card, 0-255 (255) |
| `-g, --gamma` | Gamma correction (1.0 = off) |
| `-t, --test [MODE]` | Test pattern instead of DDP |
| `--test-fps` | Test pattern rate (20) |
| `--idle-flush-ms` | Output without a PUSH flag after N ms idle (25, 0 = off) |
| `--refresh-ms` | Resend the last frame every N ms if idle (off) |
| `--sync-delay-us` | Pause before the latch frame (0) |
| `--no-blank` | Don't blank the display on exit |
| `-v` | Print stats every 5 s |

```sh
ddp2colorlight --list
ddp2colorlight -i 2 -w 256 -H 64 -v
ddp2colorlight -i "Ethernet 2" -w 256 -H 64 -t outline
```

### Test patterns
- `outline`: white border and diagonal, coloured corners (top-left red, top-right green,
  bottom-left blue, bottom-right yellow), ticks every 16 px; pixel (0,0) blinks.
  Use this to check orientation and the card's mapping.
- `bars`: 8 colour bars
- `grid`: 8 px grid, every 32 px in white
- `gradient`: R/G/B/W ramps
- `scroll`: moving red row and green column (refresh/tearing)
- `cycle`: solid R → G → B → W → off, 1 s each
- `red`, `green`, `blue`, `white`: solid colour

## xLights setup
Add an Ethernet controller with protocol **DDP**, the IP of the machine running this program,
and channels = width × height × 3. Set the matrix model to the same width/height and start
channel. Panel mapping, scan rate and chaining are configured on the card with LEDVision.

`tools/ddp_send_test.py HOST W H` sends a moving test frame over DDP without xLights.

## Protocol notes

Matches what E131Colorlight and FPP send. Dest MAC `11:22:33:44:55:66`, src MAC
`22:22:33:44:55:66`. Each frame is:

1. `0x0AFF` (0x0A00 | card brightness), 63-byte payload, `[0..2]` brightness, `[3]` 0xFF
2. one `0x5500 | (row >> 8)` frame per row (split every 497 pixels):
   `row&0xFF, offset hi/lo, count hi/lo, 0x08, 0x88`, then B,G,R pixels
3. `0x0101` display/latch, 98-byte payload

DDP: honours the PUSH flag, the timecode header, and destination IDs 1/255. Query and
status packets are ignored.

## Source layout
```
src/core/   engine, DDP receiver, Colorlight output, raw Ethernet, test patterns, settings
src/cli/    ddp2colorlight (command line)
src/gui/    ddp2colorlight-gui (Dear ImGui + GLFW + OpenGL2)
```

## License

MIT, see [LICENSE](LICENSE). Dear ImGui (MIT) and GLFW (zlib) are downloaded at build time
and statically linked into `ddp2colorlight-gui`.
