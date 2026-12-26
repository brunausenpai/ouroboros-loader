<p align="center">
  <img src="docs/assets/ouroboros-logo.png" alt="Ouroboros Loader" width="140" />
</p>

<h1 align="center">OUROBOROS LOADER</h1>

<p align="center">
  <strong>A next-generation 60 FPS OLED launcher for PlayStation 2 — featuring 1:1 3D PS2 Keep-Cases, native multi-page PDF manuals, live UI accent colors, and expanded USB controller support.</strong>
</p>

<p align="center">
  <strong>🇺🇸 English</strong> &nbsp;·&nbsp; <a href="README.pt-BR.md">🇧🇷 Português (Brasil)</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-1.0-E02A36?style=for-the-badge" alt="Version 1.0" />
  <img src="https://img.shields.io/badge/platform-PlayStation%202-003791?style=for-the-badge" alt="PlayStation 2" />
  <img src="https://img.shields.io/badge/framerate-60%20FPS-107C10?style=for-the-badge" alt="60 FPS" />
  <img src="https://img.shields.io/badge/license-AFL--3.0-555555?style=for-the-badge" alt="License AFL-3.0" />
</p>

<p align="center">
  <a href="https://github.com/brunausenpai/ouroboros-loader/releases/download/v1.0.0/Ouroboros_1.0_Showcase_EN.mp4">
    <img src="docs/preview-en.gif" alt="Ouroboros Loader 1.0 Showcase Video (English)" width="820" />
  </a><br />
  <a href="https://github.com/brunausenpai/ouroboros-loader/releases/download/v1.0.0/Ouroboros_1.0_Showcase_EN.mp4"><strong>▶ Watch Full 1080p Showcase Video with Audio (English · MP4)</strong></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/brunausenpai/ouroboros-loader/releases/download/v1.0.0/Ouroboros_1.0_Showcase_PT.mp4">🇧🇷 Português (MP4)</a>
</p>

---

> [!IMPORTANT]
> **For the complete media, artwork, metadata, and PDF manual experience, use [Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)!**
>
> Ouroboros Loader uses high-resolution covers (`_COV`, `_COV2`, `_LAB`), full-bleed Hero backgrounds (`_BG`), Clear Logos (`_LGO`), optical disc art (`_ICO`), gameplay screenshots (`_SCR`, `_SCR2`), game `.cfg` metadata, and PS2-compatible PDF manuals (`_MANUAL.pdf`). **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** automatically downloads, formats, and optimizes all media and manuals directly for your PS2 USB/SMB/HDD drive so everything works out of the box.

---

## Highlights

- **60 FPS Deep OLED Interface:** Full-bleed Hero artwork, centered Clear Logos, rounded panels, and smooth navigation across USB (BDM), SMB, HDD, and APPS.
- **1:1 3D Black PS2 Amaray Keep-Case:**
  - Smooth shelf pull-out animation directly over your library.
  - 360° analog-stick rotation & `L2/R2` zoom to inspect front cover, spine, and back cover.
  - Authentic `256×256` molded black PS2 Amaray interior (Memory Card holder, manual clips, and disc hub).
  - Interactive disc ejection and seamless disc insertion animation into the Ouroboros launch card.
- **Native PS2 PDF Manual Reader:** Read multi-page game manuals (`ART/{GAME_ID}_MANUAL.pdf`) directly on PlayStation 2 hardware with page turning (`L1/R1`), zoom (`L2/R2`), and D-Pad panning.
- **Game Info Screen (`□ Info`):** Technical specs, game description, and dual gameplay screenshots (`_SCR` / `_SCR2`).
- **12 Live OLED Accent Colors:** Customize the entire UI theme color in real time (`Start → Interface → Interface Color`).
- **Expanded USB Controller Compatibility (Menu & In-Game PADEMU):**
  - Plug & Play support for **XInput USB controllers** (Microsoft Xbox 360 & clones, 8BitDo Ultimate 2C / Arcade Leverless / Pro, GameSir, Flydigi, Machenike G5 Pro, Logitech F310/F710, PowerA, PDP, Hori, Razer, EasySMX, Gulikit).
  - Native USB support for **Sony PlayStation controllers**: **PS5 DualSense**, **PS5 DualSense Edge**, **DualShock 4 (v1/v2 & Official Wireless Adapter)**, and **DualShock 3**.
  - Dedicated **Players** tab to manage P1/P2 assignment across USB and native PS2 ports.
- **Automatic Bilingual UI:** Switches cleanly between **English** and **Brazilian Portuguese** according to OPL's language setting.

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
<USB / SMB / HDD Root>/
├── DVD/                   # PS2 DVD games (.iso / .zso)
├── CD/                    # PS2 CD games (.iso / .zso)
├── APPS/                  # Homebrew .ELF applications
├── CFG/                   # {GAME_ID}.cfg metadata (Title, Genre, Release, Developer, Description)
└── ART/
    ├── {GAME_ID}_COV.png      # Front Cover
    ├── {GAME_ID}_COV2.png     # Back Cover (3D Case)
    ├── {GAME_ID}_LAB.png      # Spine Label (3D Case)
    ├── {GAME_ID}_BG.png       # Full-bleed Hero Background
    ├── {GAME_ID}_LGO.png      # Clear Logo
    ├── {GAME_ID}_ICO.png      # Optical Disc Art
    ├── {GAME_ID}_SCR.png      # Gameplay Screenshot 1
    ├── {GAME_ID}_SCR2.png     # Gameplay Screenshot 2
    └── {GAME_ID}_MANUAL.pdf   # PS2-compatible PDF Manual (DCTDecode / FlateDecode)
```

---

## Controls

| Screen | Controls |
| :--- | :--- |
| **Library** | `D-Pad / Left Stick` Browse · `×` Open 3D Case · `□` Game Info · `△` Game Options · `START` Main Menu · `SELECT` Refresh |
| **3D Case** | `Left / Right Analog` 360° Rotate · `L2 / R2` Zoom · `D-Pad Left/Right` Select Action · `×` Confirm · `□` Auto-Spin · `△` Reset Angle · `○` Back |
| **PDF Manual** | `L1 / R1` Previous / Next Page · `L2 / R2` Zoom In / Out · `D-Pad` Pan when zoomed · `□` Reset 100% · `○` Close |
| **Players Tab** | `×` Toggle P1/P2 · `□` Swap P1 ↔ P2 · `△` Automatic · `○` Save & Back |

---

## Building from Source

Ouroboros Loader builds cleanly inside the official `ps2dev/ps2dev` Docker container:

```bash
docker run --rm -v "$(pwd):/work" -w /work ps2dev/ps2dev:latest sh -c '
  set -e
  export PATH=$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PATH
  apk add --no-cache make bash
  make ULTIMATE2C=1 LOCALVERSION=Ouroboros-1.0 EE_OBJS_DIR=obj.ultimate2c/ EE_ASM_DIR=asm.ultimate2c/ OPNPS2LD.ELF
'
```

The resulting executable `OPNPS2LD.ELF` can be copied directly to your PlayStation 2 Memory Card, USB drive, or tested in PCSX2.

---

## Credits & Acknowledgments

Ouroboros Loader stands on the shoulders of amazing open-source projects and communities:

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** (`ps2homebrew`) — Core PS2 game loader architecture, BDM/USB/SMB/HDD drivers, PADEMU, VMC, GSM, and foundational UI/IOP infrastructure.
- **[PS2SDK](https://github.com/ps2dev/ps2sdk) & [gsKit](https://github.com/ps2dev/gsKit)** (`ps2dev`) — PlayStation 2 Emotion Engine & IOP toolchain, USB stack, and Graphics Synthesizer rendering library.
- **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** (`brunausenpai`) — Official companion desktop tool for managing PS2 drives, scraping artwork, metadata, and converting PDF manuals for Ouroboros Loader.
- **Third-Party Libraries:** `libpng`, `libjpeg`, `zlib`, and `FreeType` for native on-console artwork and PDF rendering.
- **Community Media References:** LaunchBox Games Database & VideoGameManual for artwork and manual standards.

> [!NOTE]
> **AI-Assisted Development:** Artificial Intelligence (AI) tools were used to assist in the design, development, documentation, and testing of this project.

---

## Transparency Notice

> [!NOTE]
> **AI-Assisted Development:** Artificial Intelligence (AI) was used as a development tool during the creation, optimization, and documentation of Ouroboros Loader.

---

## License

Licensed under the **Academic Free License version 3.0 (AFL-3.0)**, following Open PS2 Loader. See [LICENSE](LICENSE) for details.
