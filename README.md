<p align="center">
  <img src="docs/bugtoo-logo.svg" alt="Bug Too! — Native Windows x64 Port" width="600" />
</p>

<h1 align="center">Bug Too! — Sega Saturn (Native Windows x64 Port)</h1>

<p align="center">
  Native C11 Windows x64 port of <em>Bug Too!</em> (Sega Saturn, USA, MK-81040 V1.000) — replicating the evidence-driven reverse-engineering methodology of <a href="https://github.com/neomaster/MrBones-Sega-Saturn">MrBones-Sega-Saturn</a> with zero Saturn CPU emulator required at runtime.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%20x64-0ea5e9?style=for-the-badge&logo=windows" alt="Platform Windows x64" />
  <img src="https://img.shields.io/badge/Build-MSVC%20%2FMT%20%2FW4%20%2FWX-22c55e?style=for-the-badge" alt="Zero Warnings" />
  <img src="https://img.shields.io/badge/CTest-15%2F15%20Passing-16a34a?style=for-the-badge" alt="15/15 CTest" />
  <img src="https://img.shields.io/badge/BFF%20Parser-70%2F70%20Clean-38bdf8?style=for-the-badge" alt="70/70 BFF" />
  <img src="https://img.shields.io/badge/Input-Keyboard%20%2B%20XInput%20%2F%20HID-a855f7?style=for-the-badge" alt="Gamepad" />
  <img src="https://img.shields.io/badge/Video-xBR%203x%20960x720-f59e0b?style=for-the-badge" alt="xBR 3x" />
</p>

---

> [!IMPORTANT]
> **No retail game data is included in this repository:** supply your own `Bug Too! (USA).cue` and `Track 01..12.bin` (`MK-81040 V1.000`) disc image.

## Overview

Built directly from static REA CLI + Ghidra 12.1.4 SH-2 (`SuperH:BE:32:SH-2`) analysis of `/0.BIN` (`base 0x06004000`), this native Windows x64 port reads your retail Sega Saturn disc image directly at runtime and natively decodes:

- **70/70 `.BFF` containers** (`0xD0` chunk headers, 15 chunk tags, `EBFFEBFF` sentinel) and the exact `FUN_060085d0` LZ/RLE compressor.
- **`BMAP` `.BUM` 3D world meshes & `.3DD` actors** (14-byte vertices, 20-byte normal-lit quads, `+0x2C` 2D spatial grid culling, full 2048-color RGB555 CRAM palette with per-quad `q->flags & 0x7F` bank selection, VDP1 `SPD=0` color-key `0` transparency, near-plane clipping `z >= 16`, perspective-correct `1/z` interpolation, anti-occlusion 3D camera, and all 66/66 `.3DD` models across 6 worlds) rendered via a native C 3D Z-buffer software rasterizer.
- **`BACK` VDP2 multi-layer tilemaps** (`.CHA`/`.MAP`/`.SPL` with Saturn `2×2` `8×8` character-cell decoding up to `ENDB` sentinel).
- **`PRGB` 320×240 RGB555 images** (stage loading screens, all 14 `SLIDESHW.BFF` slides, all 48 `CREDITS.BFF` slides).
- **`BUGG`, `MAGG`, `SUPR`, and `ACTR` `.GRA`/`.SEQ`/`.COL` sprites & complete `AIAI` `-AICODE-` VM** (all 3 playable heroes with distinct movement/melee/hover-glide profiles plus **185/185 opcodes `0x00..0xB8`** aligned with `0.BIN @ 0x0601A334` / `0x060467B4`).
- **All 10 Duck TrueMotion 1 (`DUCK`) + IMA ADPCM DK3 (`0x0062`) `.AVI` FMVs** in pure C with line-wise `y_pred` propagation and A/V sync sanitization (zero external FFmpeg/DLL dependency).
- **11 CD-DA audio tracks (`Track 02..12`)** + **8-voice polyphonic `SNDD` SCSP PCM8 mixer** (`44.1 kHz` stereo, MIDI base-note pitch `[8000, 44100]` Hz, `16.16` linear resampling, 32-frame attack/release envelope, oldest-slot voice stealing, `65536`-sample clips) via Win32 `waveOut`.
- **Complete 73-entry level catalog (`0..72` from `0.BIN @ 0x06046340`, 70/70 present `.BFF` stages verified)**, **6-world campaign + 6 bosses**, interactive **Pause Menu**, **`CONTINUE`/`GAMEOVER`**, faithful **`CHEAT SCREEN` (`0.BIN @ 0x060146C8`)**, and **`BUG_TOO_SAV` + `bugtoo.ini`** persistence.

## Quick Start

Double-click `Jogar_BugToo.bat` or run from CLI:

```bat
build-static\bugtoo.exe --version
build-static\bugtoo.exe "Bug Too! (USA).cue" "manifest\versions.txt"
build-static\bugtoo.exe "Bug Too! (USA).cue" "manifest\versions.txt" --check --autoplay --mute
build-static\btverify.exe --disc "Bug Too! (USA).cue" --manifest "manifest\versions.txt" --quick --scan-assets
```

### Controls & Hotkeys

- **Movement:** Arrow keys / `WASD` (or Xbox XInput, Sony DualShock 4 / DualSense, Nintendo Switch Pro, and USB/Bluetooth HID gamepads via Raw Input + `hid.dll`)
- **Jump / Stomp:** `X` / `Space` (Gamepad `A` / Saturn `B`)
- **Attack:** `Z` (Gamepad `X` / Saturn `A`)
- **Camera Rotate:** `Q` / `E` (Gamepad `LB` / `RB`)
- **Pause / Confirm:** `Enter` (`Start`)
- **Hotkeys:** `F2` Cheat Screen (72 levels + Sound/Music Test + Fly Cheat), `F5` cycle upscale filter (`nearest`/`scale2x`/`scale3x`/`xbr2x`/`xbr3x`), `F6` toggle 3D wireframe overlay, `F11` fullscreen, `Esc` back/quit.

## Build (Windows x64, MSVC + Ninja)

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S . -B build-static -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-static --config Release
ctest --test-dir build-static --output-on-failure
```

## Worlds & Campaign (6 Worlds, 73 Level Entries, 10 FMVs)

| World | Hub (`*SEL.BFF`) | Intro FMV | Main Stages & Boss |
|---|---|---|---|
| 1. Ancient Ruins | `ANCNTSEL.BFF` | `RUINS.AVI` | `DESERT1`, `DESERT2`, `GARDEN1`, `DSUBOSS` (+ `GARDEN2/3`, `CENTIP1`, `QBERT1`) |
| 2. Haunted House | `HAUNTSEL.BFF` | `HAUNT.AVI` | `HAUNTED1`, `HAUNTED2`, `HAUNTED3`, `HAUNTBOS` (+ `FALLING1`, `KNIBOSS1..3`, `BANDIT1`) |
| 3. Karnival | `KARNSEL.BFF` | `KARNIVAL.AVI` | `KARNIV1`, `KARNIV2`, `KARNIV3`, `KARNBOSS` (+ `SHOOT2`, `BANDIT2`, `QBERT2`, `CENTIP3`) |
| 4. Water Spa | `WATERSEL.BFF` | `SPA.AVI` | `WATER1`, `WATER2`, `TROUT`, `WATERBOS` (+ `BUBBLE1`, `BANDIT3`) |
| 5. Outer Space | `SPACESEL.BFF` | `SPACE2.AVI` | `SPACE1`, `SPACE2`, `SPACE3`, `SPACEBOS` (+ `SPACE4/5`, `SHOOT1`, `RACING`, `BUBBLE2`) |
| 6. Psych World | `PSYCHSEL.BFF` | `PSYCH.AVI` | `PSYCH1`, `PSYCH2`, `FALLING3`, `PSYCBOSS` (+ `QBERT3`, `WIN2.AVI`, `CREDITS.BFF`) |

## Config

Settings precedence: defaults `<` `%LOCALAPPDATA%\BugTooPort\bugtoo.ini` `<` environment (`BT_DISC`, `BT_SAVE_DIR`, `BT_MANIFEST`) `<` CLI arguments.

## Docs

- `LOG-DESENVOLVIMENTO.md` — evidence-driven development log (§1–§16)
- `docs/ROTEIRO-PORT-REA.md` — evidence-driven port procedure & current sprint summary
- `docs/rea-bugtoo-session.md` — REA CLI Evidence ledger (`v1..v12`) & Ghidra SH-2 findings
- `docs/bugtoo-architecture.md` — Mr. Bones vs Bug Too! architecture comparison & binary specs
- `docs/coverage.md` — subsystem validation matrix & known SH-2 gaps
- `manifest/versions.txt` — SHA-256 manifest of local disc tracks & ISO files
