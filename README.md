<p align="center">
  <img src="docs/assets/ouroboros-logo.png" alt="Ouroboros Loader" width="140" />
</p>

<h1 align="center">OUROBOROS LOADER</h1>

<p align="center">
  <strong>A next-generation 60 FPS OLED launcher for PlayStation 2 — featuring 1:1 3D PS2 Keep-Cases & PS1 Jewel Cases, native multi-page PDF manuals, built-in English & Brazilian Portuguese, live UI accent colors, and expanded USB controller support.</strong>
</p>

<p align="center">
  <strong>🇺🇸 English</strong> &nbsp;·&nbsp; <a href="README.pt-BR.md">🇧🇷 Português (Brasil)</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-1.1-E02A36?style=for-the-badge" alt="Version 1.1" />
  <img src="https://img.shields.io/badge/platform-PlayStation%202-003791?style=for-the-badge" alt="PlayStation 2" />
  <img src="https://img.shields.io/badge/framerate-60%20FPS-107C10?style=for-the-badge" alt="60 FPS" />
  <img src="https://img.shields.io/badge/license-AFL--3.0-555555?style=for-the-badge" alt="License AFL-3.0" />
</p>

<p align="center">
  <img src="docs/preview-en.gif" alt="Ouroboros Loader Showcase (English)" width="820" />
</p>

---

> [!IMPORTANT]
> **For the complete media, artwork, metadata, and PDF manual experience, use [Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)!**
>
> Ouroboros Loader uses high-resolution covers (`_COV`, `_COV2`, `_LAB`), full-bleed Hero backgrounds (`_BG`), Clear Logos (`_LGO`), optical disc art (`_ICO`), gameplay screenshots (`_SCR`, `_SCR2`), game `.cfg` metadata, and PS2-compatible PDF manuals (`_MANUAL.pdf`). **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** automatically downloads, formats, and optimizes all media and manuals directly for your PS2 USB/SMB/HDD drive so everything works out of the box.

---

## What's New in v1.1

### New Features & Visual Upgrades
- **1:1 3D Original PS1 Jewel Case & Square Home Covers:** PS1 (POPS) titles now display true square `1:1` covers & thumbnails in the library and open in an authentic **1:1 3D PS1 Jewel Case** — complete with translucent crystal-acrylic outer walls, dual-sided spine art visible through clear acrylic, embossed matte-charcoal `PLAYSTATION` left hinge bar, crystal divider rib, single-hinge clear front door with 4 retainer tabs, molded black CD tray, and a 12-tooth starburst center spindle.
- **Native PS1 POPS Support (USB / HDD / SMB):** Dedicated `PS1` device tab with automatic `.VCD` Game ID probing & caching (`pops_ids.cfg`) across USB, HDD, and SMB, plus boot safety protection when `POPSTARTER.ELF` is missing locally.
- **Built-in Brazilian Portuguese (`Português (Brasil)`):** Full native PT-BR translation compiled directly inside the ELF (no external `.lng` file required), selectable directly in `Display Settings → Language`.
- **Favorites System, Filter (`L2`) & `LAST PLAYED` Badge:** Mark favorites with `L3` (automatically pinned to the top), filter the library to **Favorites Only** with `L2` (gold `★ FAV` top-bar pill), jump letters with `L1/R1`, search by title with `R3`, and see a live `LAST PLAYED` pill on your most recent game.
- **Step-by-Step SMB Diagnostics & Reconnect:** Live `SMB` / `SMB OFF` and `USB PAD` top-bar status pills, dedicated **Reconnect SMB** action in Network Settings (and `SELECT` on an empty SMB tab), plus a visual 5-step connection pipeline (`Link > IP/DHCP > SMB > Login > Share`) with translated error reasons.
- **1-Click Auto VMC (8 MB) & `.cht` Cheat Counter:** Create and bind an 8 MB per-game VMC to Slot 1 in one click, and view the live count of active cheats and code lines found in `CHT/{GAME_ID}.cht`.
- **Automatic `bgm.ogg` Discovery & Persistent PDF Bookmarks:** Drop `bgm.ogg` on USB/MC/SMB for plug-and-play background music, and resume PDF manuals right where you left off (`pdf_bookmarks.cfg`).

### Real-Hardware Performance & Bug Fixes
- **Fixed SMB Connection & Game Listing on Real PS2 Hardware:** Fixed DHCP lease validation, full SMB disconnect/reconnect cycle (`CLOSESHARE` + `LOGOFF`), direct `fileXioDopen`/`fileXioDread` SMB directory scanning with native `\` paths, closing directory handles before ISO mounting, and immediate game-list refresh upon connecting or pressing `SELECT`.
- **Much Faster Media Loading & Locked 60 FPS Navigation:** Background I/O worker now runs below the 60 FPS UI thread (`priority 33 < 31`) to prevent frame drops; `_BG.jpg` and large `_COV.jpg` use hardware-fast libjpeg IDCT downscaling (4× faster decode & 4× less RAM/VRAM); zero-copy PNG decode; strict priority waterfall (`Cover → BG → Logo → delayed Thumbnails`); single-pass opaque backdrop shading and cached `GS_ATEST` state.
- **Fixed PDF Manual Freeze & Decode Errors:** Removed main-thread blocking prefetch, restored a clean single `512 KB` CT16 texture buffer with Bayer 2×2 dithering and fast 64 KB index scanning.
- **Fixed 3D Case Background Switching & Visual Quality:** Backgrounds and covers now stay live when switching games with `↑/↓` inside the 3D Case screen, transient OOM no longer permanently disables artwork, bilinear 2×2 resampling sharpens 3D textures, and diagonal cover glare was removed for clean artwork presentation.
- **Fixed Dialogs & Memory Leaks:** Restored the Interface Color Picker & Network Config dialogs (resolved enum ID collision), and fixed `bgmLoad()` memory/file-handle leaks on missing `.ogg` files.

---

## Highlights

- **60 FPS Deep OLED Interface:** Full-bleed Hero artwork, centered Clear Logos, rounded panels, and smooth navigation across USB (BDM / exFAT & FAT32), SMB, HDD, PS1 (POPS), and APPS.
- **1:1 3D PS2 Keep-Case & 1:1 3D PS1 Jewel Case:**
  - Smooth shelf pull-out animation directly over your library.
  - 360° analog-stick rotation, `L1/R1` 90° snap turns, `L2/R2` zoom, and `↑/↓` game switching right inside 3D mode.
  - Authentic molded interiors (`256×256` PS2 Amaray tray & PS1 12-tooth starburst Jewel Case tray), procedural spine fallback when `_LAB` is absent, and interactive disc ejection + launch card animation.
- **Native PS2 PDF Manual Reader:** Read multi-page game manuals (`ART/{GAME_ID}_MANUAL.pdf`) directly on PlayStation 2 hardware with page turning (`L1/R1`, `↑/↓` ±5 pages), zoom (`L2/R2`), D-Pad/analog panning, and persistent per-game bookmarks.
- **Game Info Screen (`□ Info`):** Technical specs, active `VMC`/`GSM`/`CHT` pills, wrapped game description, and dual gameplay screenshots (`_SCR` / `_SCR2`) with fullscreen zoom (`□`).
- **12 Live OLED Accent Colors:** Customize the entire UI theme color in real time (`Start → Interface → Interface Color`).
- **Expanded USB Controller Compatibility (Menu & In-Game PADEMU):**
  - Plug & Play support for **XInput USB controllers** (Microsoft Xbox 360 / One / Series, 8BitDo Ultimate / 2C / Pro 2 / SN30 Pro / Arcade Leverless, GameSir, Flydigi, Machenike G5 Pro, Logitech F310/F710, PowerA, PDP, Hori, Razer, EasySMX, GuliKit, Redragon).
  - Native USB support for **Sony PlayStation controllers**: **PS5 DualSense**, **PS5 DualSense Edge**, **DualShock 4 (v1/v2 & Official Wireless Adapter)**, and **DualShock 3**.
  - Dedicated **Players** tab to manage P1/P2 assignment across USB and native PS2 ports.
- **Built-in Bilingual UI:** Native **English** and **Brazilian Portuguese (`Português (Brasil)`)** included directly in the ELF.

---

## Gallery

| Hero Library (60 FPS) | Game Info & Screenshots |
| :---: | :---: |
| ![Hero Library](docs/assets/preview-library.png) | ![Game Info](docs/assets/preview-info.png) |

| 1:1 3D PS2 Keep-Case | Molded Amaray Interior & 3D Disc |
| :---: | :---: |
| ![3D PS2 Keep-Case](docs/assets/preview-box3d.png) | ![Amaray Interior & Disc](docs/assets/preview-interior.png) |

| Native PS2 PDF Manual Reader | Disc Insertion Launch Card |
| :---: | :---: |
| ![PDF Manual Reader](docs/assets/preview-pdf.png) | ![Disc Insertion Launch](docs/assets/preview-launch.png) |

| Live Accent Colors | USB Players |
| :---: | :---: |
| ![Live Accent Colors](docs/assets/preview-colors.png) | ![USB Players](docs/assets/preview-players.png) |

---

## Media & Folder Structure

> [!TIP]
> You don't need to prepare these files manually — **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** handles formatting, resizing, and PS2 PDF conversion automatically!

```text
<USB (exFAT/FAT32) / SMB / HDD Root>/
├── DVD/                   # PS2 DVD games (.iso / .zso)
├── CD/                    # PS2 CD games (.iso / .zso)
├── POPS/                  # PS1 games (.VCD) & POPSTARTER.ELF (copy ELF to mc0:/POPS/ or mass0:/POPS/ for SMB)
├── APPS/                  # Homebrew .ELF applications
├── VMC/                   # Virtual Memory Cards (.bin)
├── CHT/                   # PS2RD cheat files ({GAME_ID}.cht)
├── CFG/                   # {GAME_ID}.cfg metadata (Title, Genre, Release, Developer, Description)
└── ART/
    ├── {GAME_ID}_COV.png/.jpg   # Front Cover (tall for PS2, square 1:1 for PS1)
    ├── {GAME_ID}_COV2.png/.jpg  # Back Cover (3D Case)
    ├── {GAME_ID}_LAB.png/.jpg   # Spine Label (3D Case)
    ├── {GAME_ID}_BG.jpg/.png    # Full-bleed Hero Background
    ├── {GAME_ID}_LGO.png        # Clear Logo
    ├── {GAME_ID}_ICO.png        # Optical Disc Art
    ├── {GAME_ID}_SCR.png/.jpg   # Gameplay Screenshot 1
    ├── {GAME_ID}_SCR2.png/.jpg  # Gameplay Screenshot 2
    └── {GAME_ID}_MANUAL.pdf     # PS2-compatible PDF Manual (DCTDecode / FlateDecode)
```

---

## Controls

| Screen | Controls |
| :--- | :--- |
| **Library** | `D-Pad / Left Stick` Browse · `×` Open 3D Case · `□` Game Info · `△` Game Options · `L1 / R1` A–Z Jump · `L2` Favorites Only · `L3` Toggle Favorite · `R3` Search · `START` Menu · `SELECT` Refresh / Reconnect SMB |
| **3D Case** | `Left / Right Analog` 360° Rotate · `L1 / R1` Snap 90° · `L2 / R2` Zoom · `D-Pad Left/Right` Select Action · `D-Pad Up/Down` Switch Game · `×` Confirm · `□` Auto-Spin · `△` Reset Angle · `○` Back |
| **PDF Manual** | `L1 / R1` Previous / Next Page · `D-Pad Up/Down` ±5 Pages · `L2 / R2` Zoom In / Out · `D-Pad / Analog` Pan when zoomed · `△` Cover · `□` Reset 100% · `○` Close |
| **Game Info** | `□` Fullscreen Screenshot Zoom · `△` Toggle Favorite · `↑ / ↓` Switch Game · `×` Launch · `○` Back |
| **Players Tab** | `×` Toggle P1/P2 · `□` Swap P1 ↔ P2 · `△` Automatic · `○` Save & Back |

---

## Building from Source

Ouroboros Loader builds cleanly inside the official `ps2dev/ps2dev` Docker container:

```bash
docker run --rm -v "$(pwd):/work" -w /work ps2dev/ps2dev:latest sh -c '
  set -e
  export PATH=$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PATH
  apk add --no-cache make bash
  make ULTIMATE2C=1 LOCALVERSION=Ouroboros-1.1 EE_OBJS_DIR=obj.ultimate2c/ EE_ASM_DIR=asm.ultimate2c/ OPNPS2LD.ELF
'
```

The resulting executable `OPNPS2LD.ELF` can be copied directly to your PlayStation 2 Memory Card, USB drive, or tested in PCSX2.

---

## Credits & Acknowledgments

Ouroboros Loader stands on the shoulders of amazing open-source projects and communities:

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** (`ps2homebrew`) — Core PS2 game loader architecture, BDM/USB/SMB/HDD drivers, PADEMU, VMC, GSM, and foundational UI/IOP infrastructure.
- **[PS2SDK](https://github.com/ps2dev/ps2sdk) & [gsKit](https://github.com/ps2dev/gsKit)** (`ps2dev`) — PlayStation 2 Emotion Engine & IOP toolchain, USB stack, and Graphics Synthesizer rendering library.
- **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** (`brunausenpai`) — Official companion desktop tool for managing PS2 drives, scraping artwork, metadata, and converting PDF manuals for Ouroboros Loader.
- **Third-Party Libraries:** `libpng`, `libjpeg`, `zlib`, `libvorbis`, and `FreeType` for native on-console artwork, audio, and PDF rendering.
- **Community Media References:** LaunchBox Games Database & VideoGameManual for artwork and manual standards.

---

## Transparency Notice

> [!NOTE]
> **AI-Assisted Development:** Artificial Intelligence (AI) was used as a development tool during the creation, optimization, and documentation of Ouroboros Loader.

---

## License

Licensed under the **Academic Free License version 3.0 (AFL-3.0)**, following Open PS2 Loader. See [LICENSE](LICENSE) for details.
