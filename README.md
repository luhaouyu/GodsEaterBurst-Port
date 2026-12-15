# Gods Eater Burst — Native Android ARM64 Port (PSP Static Recompilation)

A standalone native **Android ARM64-v8a** port of **Gods Eater Burst (PSP, USA `ULUS10563`)** built via **Allegrex MIPS -> C++20 static recompilation** (99.1% static coverage across 10,473 functions / 559,227 instructions), powered by the **MHForever / PSPRecomp** OpenGL ES 3.0 + SDL3 + FFmpeg PSP HLE runtime and the **Minimalist Black & Red + Iwak** reusable Android frontend.

> **No game data or ISO is included.** Supply your own legally dumped `Gods Eater Burst.iso` in `/storage/emulated/0/GEB/`. The runtime automatically reads and decrypts `EBOOT.BIN` in RAM — no manual extraction needed.

## Features
- **True Static Recompilation (AOT C++20 -> ARM64):** No JIT emulator overhead; built-in Allegrex/VFPU fallback for dynamic code.
- **OpenGL ES 3.0 Hardware PSP GE Renderer:** 1x–4x resolution scaling, Widescreen Fill, SMAA 1x anti-aliasing, Texture Filtering (`Auto`/`Linear`/`Nearest`), and **30 / 60 / 90 / 120 FPS** frame interpolation with Android high-refresh-rate display support.
- **Minimalist Black & Red Overlay + Layout Editor:** True pause/audio freeze, drag & resize touch controls, **Minimalist** & **Iwak** button styles, custom Gods Eater action icons (`△ Devour`, `○ Jump`, `□ Slash`, `✕ Dash`), and **Right Stick -> D-Pad Camera**.
- **Custom Music Soundtrack:** Drop `.mp3` / `.m4a` / `.ogg` / `.wav` / `.flac` files into `/storage/emulated/0/GEB/music/` and control volume, shuffle, and track skipping from `Settings -> AUDIO`.

## Setup on Android
1. Install the built ARM64 APK and grant **All Files Access**.
2. Place `Gods Eater Burst.iso` inside `/storage/emulated/0/GEB/`.
3. Optional: place custom tracks inside `/storage/emulated/0/GEB/music/`.
4. Launch the app and enjoy!

## Credits & Contributors
- **Port & Maintainer:** `carmenestar` (`luhaouyu`) & `Antigravity`
- **PSP Static Recompiler & Runtime:** [MHForever](https://github.com/Mango77x/MHForever) (`psprecomp`, PSP HLE, OpenGL ES 3.0 GE backend) & [PPSSPP](https://github.com/hrydgard/ppsspp) (`PrxDecrypter` / `libkirk`)
- **Libraries:** SDL3, FFmpeg, SMAA, stb, Basis Universal, Liberation Sans, Noto Sans JP
- **Original Game:** *Gods Eater Burst* © BANDAI NAMCO Entertainment / Shift
