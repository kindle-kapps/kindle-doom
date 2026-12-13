# DOOM for Kindle and KOReader

Play DOOM, DOOM II or Freedoom on the 600×800 Kindle Basic (8th generation, KT3). The companion [DOOM app for KOReader](https://github.com/u0f/koreader-apps) opens the game from **Apps** and restarts the existing `koreader_autostart` job on exit. The reference firmware is 5.16.2.1.1. It uses the armel build.

## Install

1. Install **DOOM** from **Apps → Add apps** in KOReader. For a manual install, copy `kappdoom.koplugin` to `koreader/plugins/` and restart KOReader.
2. Open **Apps → DOOM**, then tap **Download game engine**. The app checks the asset's size and SHA-256 from the [release](https://github.com/u0f/kindle-doom/releases/tag/v1.0.0) over HTTPS. For an offline install, copy the verified `kindle-doom-armel` asset to `/mnt/us/koreader/data/kappdoom/` and run `chmod 755 /mnt/us/koreader/data/kappdoom/kindle-doom-armel`.
3. Copy your own `doom.wad` or `doom2.wad` to `/mnt/us/documents/doom/` or `/mnt/us/doom/`. Alternatively, download [Freedoom Phase 1+2](https://freedoom.github.io/download.html) and copy `freedoom1.wad`, `freedoom2.wad` and the archive's `COPYING.txt` into that folder. Commercial WADs are purchased separately and are never included in the repository or release.
4. Tap **Play** for the WAD you want. The app lists commercial IWADs first. When run directly without `-iwad`, the engine tries `doom.wad`, `doom2.wad`, `freedoom1.wad`, then `freedoom2.wad` in the same two folders. It shows a message if none is readable.

Game settings and saves live under `/mnt/us/koreader/data/kappdoom/games/`, in a separate folder for each WAD name. Use lowercase WAD filenames.

## Controls

| Screen area | Controls |
|---|---|
| Top | **MENU** (Esc), **MAP**, **NEXT** weapon, **EXIT** with confirmation |
| Bottom left | **UP** and **DOWN** move, **LEFT** and **RIGHT** turn, **STEP L** and **STEP R** strafe |
| Bottom right | **FIRE**, **USE** for doors and switches, **OK** (Enter), **YES** and **NO** for Doom menu prompts |

To leave from Doom's own menu, tap **MENU**, navigate to **Quit Game** with the pad, then tap **OK** and **YES**. The engine saves and restores the framebuffer with a full GC16 refresh on normal exit. Gameplay uses ordered black-and-white dithering and partial DU updates. The build has no audio.

## Build from Windows

Install Python 3.10+ and [Zig 0.15.2 for Windows](https://ziglang.org/download/0.15.2/). Extract Zig and place its directory on your `PATH`. From PowerShell:

```powershell
git clone https://github.com/u0f/kindle-doom.git
Set-Location kindle-doom
git checkout v1.0.0
zig version
py build.py all
Get-FileHash -Algorithm SHA256 -LiteralPath 'dist/kindle-doom-armel','dist/kindle-doom-armhf'
```

Use `py build.py armel` for the KT3 on 5.16.2.1.1. The script builds a static musl executable and an accompanying `.sha256` file for each requested ABI in `dist/`. The standalone armhf asset is a separate build for testing newer firmware. Device compatibility has to be checked on the target Kindle.

### WSL

Docker was unavailable on the build PC. The Windows commands above work without it. To build under Ubuntu in WSL, install WSL from PowerShell with `wsl --install -d Ubuntu`. Then run in Ubuntu on x86-64:

```sh
sudo apt-get update
sudo apt-get install -y ca-certificates curl file binutils git python3 xz-utils
curl -fLO https://ziglang.org/download/0.15.2/zig-x86_64-linux-0.15.2.tar.xz
tar -xf zig-x86_64-linux-0.15.2.tar.xz
zig_path="$PWD/zig-x86_64-linux-0.15.2/zig"
git clone https://github.com/u0f/kindle-doom.git
cd kindle-doom
git checkout v1.0.0
python3 build.py --zig "$zig_path" all
file dist/kindle-doom-armel dist/kindle-doom-armhf
readelf -h -A dist/kindle-doom-armel dist/kindle-doom-armhf
(cd dist && sha256sum -c kindle-doom-armel.sha256 kindle-doom-armhf.sha256)
```

Both files should be static 32-bit ARM EABI5 ELF executables. Expect flags `0x5000200` for armel and `0x5000400` plus `Tag_ABI_VFP_args: VFP registers` for armhf.

## Device checks

1. In **Apps → DOOM**, verify the English and Spanish screens, with and without SimpleUI. Tap the download button once and verify **Play** activates only after the download.
2. Check the missing-WAD message and then verify that the WADs you copied appear and boot. Check portrait orientation, movement, fire, use, strafe, next weapon, map and menu.
3. Exit once through Doom's menu. Relaunch, cancel one **EXIT** prompt, and then confirm it. Confirm KOReader returns and the screen clears. Check `/mnt/us/koreader/data/kappdoom/launch.log` for each game exit status.
4. To simulate a game crash, from a shell that remains available while KOReader stops, run `kill -KILL "$(cat /mnt/us/koreader/data/kappdoom/doom.pid)"` while the game is running. If the KOReader SSH server stops with it, schedule the kill before tapping **Play** using the following delayed command:

   ```sh
   nohup sh -c 'i=0; p=/mnt/us/koreader/data/kappdoom/doom.pid
   while [ ! -s "$p" ] && [ "$i" -lt 30 ]; do sleep 1; i=$((i + 1)); done
   if [ -s "$p" ]; then sleep 5; kill -KILL "$(cat "$p")"; fi' </dev/null >/dev/null 2>&1 &
   ```

   Confirm that KOReader restarts and the log records a signal exit, normally status 137.

## Credits and license

This fork keeps the history and [GPL-2.0 license](LICENSE) of [HimbeersaftLP's Kindle Touch Doom](https://github.com/HimbeersaftLP/kindle-touch-doom), which documents tests on the KT3. [kbarni's fork](https://github.com/kbarni/kindle-touch-doom) retains the same license and adds a faster display path, support for larger screens and Bluetooth audio. The original port is the base here because the KT3 is its reference device and its silent engine is sufficient for it.

The engine originated at id Software and was adapted for portable backends by [ozkl and the doomgeneric contributors](https://github.com/ozkl/doomgeneric). The ordered dither is based on [geekmaster's gmplay and raw2gmv](https://www.mobileread.com/forums/showthread.php?t=177455), distributed under the MIT license. Thanks to the KOReader contributors for documenting the Kindle display and input interfaces. Freedoom and its data use their own BSD-style license.
