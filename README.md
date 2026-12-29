<p align="center">
  <img src="docs/assets/ouroboros-logo.png" alt="Ouroboros Loader" width="140" />
</p>

<h1 align="center">OUROBOROS LOADER</h1>

<p align="center">
  <strong>A next-generation 60 FPS OLED launcher for PlayStation 2 — featuring 1:1 3D PS2 Keep-Cases & PS1 Jewel Cases, native PS1 Ember & POPS support, multi-page PDF manuals, interactive CRT screen calibration, built-in MC1 updater, English & Brazilian Portuguese, live UI accent colors, and expanded USB controller support.</strong>
</p>

<p align="center">
  <strong>🇺🇸 English</strong> &nbsp;·&nbsp; <a href="README.pt-BR.md">🇧🇷 Português (Brasil)</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-1.2-E02A36?style=for-the-badge" alt="Version 1.2" />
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

## What's New in v1.2

### Native PS1 Ember Integration (USB / HDD / MX4SIO / SMB)
- **Launch PS1 Ember Games Directly from the PS1 Tab:** Automatic scanning of `EMBER/games/<GameFolder>` (`.cue`/`.bin`) across USB/BDM, HDD, and SMB alongside classic POPS `.VCD` titles, with automatic PS1 Game ID detection & caching (`ember_ids.cfg`) so square 1:1 covers, metadata, manuals, and the **1:1 3D PS1 Jewel Case** work seamlessly. *(Place official unmodified `ember.elf` + `LICENSE.txt` from [Gageformer/Ember](https://github.com/Gageformer/Ember) and your own PS1 `bios.bin` in `EMBER/`.)*
- **Native + USB/BT Controller Support Inside Ember (USB & SMB):** Clean IOP boot pipeline (`LoadELFFromFileWithPartitionNoReset` + `smsutils` + `usbd` + `usb_pademu`/`bt_pademu`) and fixed `rom0:SIO2MAN` entry `#25` return/passthrough handling so **both native PS2 DualShock 2 controllers and USB XInput/PS4/PS5 controllers** work together inside Ember alongside physical PS2/PS1 Memory Cards (`memory card: ps2` / `ps1`).
- **On-Console Ember Settings UI (Global & Per-Game):** Configure all 11 Ember `settings.txt` options (`240p/480i/480p`, `timing`, `memory card`, `controller`, `shading`, `dither`, `deinterlace`, `deflicker`, `menu`, `exit path`, `debug`) directly in **Menu → System → Ember Settings (PS1)** (including a 1-click **CRT 240p + PS2 MC** preset on `△`), or override settings per game via `△` on any Ember PS1 title.
- **Multi-Disc Picker (`Discs.txt`) & Cheats Manager (`Cheats.txt`):** Multi-disc PS1 games automatically present a clean Disc 1 / 2 / 3 selector before launch, and `Cheats.txt` entries can be toggled ON/OFF (`*`) right from the controller.

### Built-In Updater, CRT Calibration & Library Upgrades
- **Built-In `mc0:/BOOT/BOOT.ELF` Updater (SMB & USB):** Update Ouroboros on Memory Card 1 directly from **Menu → System → Update BOOT.ELF (MC1)** — searches your SMB share first (no USB swapping needed!) and USB second, validates the full ELF in EE RAM, writes with a live progress bar, verifies byte-for-byte, and reboots straight into the new version.
- **Interactive CRT Screen Calibration (X / Y / Overscan):** Press `□` (`CRT Adjust`) in **Menu → Interface** to align all 4 screen borders live on your CRT TV (`D-Pad` X/Y, `L1/R1` Overscan, `△` Reset, Confirm to save).
- **Play-Count Stats & Quick Sort (`L2`):** Automatically tracks plays per game (`play_stats.cfg`, shown as a `Played Nx` badge on the Info screen) and lets `L2` cycle **`All Games (A–Z)` → `Most Played (TOP)` → `Favorites Only (FAV)`**.
- **CRT & OLED Anti-Burn-In Dimmer + System Status Strip:** Smooth screen dimming after 3 minutes of inactivity to protect CRT phosphors and OLED panels, plus live **MC1 free space** and **Ember status** badges in **Menu → System**.

### SMB, PDF, APPS & Real-Hardware Speedups
- **SMB `.ZSO` + `.ISO` Support, Persistent Cache & Idle Keepalive:** Direct `fileXioOpen` + LZ4 `.ZSO` & `.ISO` probing on SMB, `fileXio` game list caching (`games.bin`) with automatic read-only fallback to `mc0:/OPL/smb_dvd.bin` (invalidated cleanly on `SELECT`), and a 25-second `SMB_DEVCTL_ECHO` keepalive with silent auto-reconnect to stop idle router/Windows disconnects.
- **SMB PDF Manuals & 3D Case Art Fix:** Replaced `fopen()` in `keepcase_pdf.c` and `keepcase_box3d.c` with direct `fileXio` / 32 KB chunked reads and fixed `smb0:\ART\` path resolution so back covers (`_COV2`), spines (`_LAB`), disc art (`_ICO`), and multi-page PDF manuals load smoothly over SMB as well.
- **Even Faster Artwork & APPS USB Launch Fix:** Added streaming 2× PNG downscaling for oversized `_COV.png` / `_BG.png` and tighter `_COV.jpg` IDCT targets (`<= 256×360`), and fixed APPS/POPS USB launches freezing during device teardown.

---

<details>
<summary><strong>Previous Release Highlights (v1.1)</strong></summary>

- **1:1 3D Original PS1 Jewel Case & Square Home Covers**
- **Native PS1 POPS Support (USB / HDD / SMB)**
- **Built-in Brazilian Portuguese (`Português (Brasil)`)**
- **Favorites System (`L3`), A–Z Jump (`L1/R1`), Search (`R3`) & `LAST PLAYED` Badge**
- **Step-by-Step SMB Diagnostics, 1-Click Auto VMC (8 MB), `.cht` Counter, Auto `bgm.ogg` & Persistent PDF Bookmarks**

</details>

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
├── EMBER/                 # Native PS1 Ember emulator (ember.elf, LICENSE.txt, bios.bin, settings.txt, games/<Game>/)
├── POPS/                  # Classic PS1 POPS games (.VCD) & POPSTARTER.ELF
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
| **Library** | `D-Pad / Left Stick` Browse · `×` Open 3D Case · `□` Game Info · `△` Game Options (incl. Ember per-game & Cheats) · `L1 / R1` A–Z Jump · `L2` Cycle Sort (`A–Z / Most Played / Favorites`) · `L3` Toggle Favorite · `R3` Search · `START` Menu · `SELECT` Refresh / Reconnect SMB |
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
  make ULTIMATE2C=1 PADEMU=1 LOCALVERSION=Ouroboros-1.2 EE_OBJS_DIR=obj.ultimate2c/ EE_ASM_DIR=asm.ultimate2c/ OPNPS2LD.ELF
'
```

The resulting executable `OPNPS2LD.ELF` can be copied directly to your PlayStation 2 Memory Card, USB drive, or tested in PCSX2.

---

## Credits & Acknowledgments

Ouroboros Loader stands on the shoulders of amazing open-source projects and communities:

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** (`ps2homebrew`) — Core PS2 game loader architecture, BDM/USB/SMB/HDD drivers, PADEMU, VMC, GSM, and foundational UI/IOP infrastructure.
- **[Ember](https://github.com/Gageformer/Ember)** (`Gageformer`) — Native PlayStation 1 emulator for PlayStation 2 integrated as a first-class backend (not bundled; download the official unmodified `ember.elf` + `LICENSE.txt` separately).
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
