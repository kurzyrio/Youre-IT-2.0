# You're IT! 2.0 — Datacenter & Life Tycoon

<p align="center">
  <img src="assets/poster/Youre_IT_2_Poster_3x4.png" alt="You're IT! 2.0 Poster" width="320" />
</p>

## About & Purpose

**You're IT! 2.0** is a 2D top-down pixel-art **AI Datacenter & Life Tycoon** built from scratch in **C++17** and **SFML 3**.

You play as an IT technician balancing a live AI server pipeline against everyday life across a 5-chapter career campaign:
- **Datacenter Simulation:** Manage ingress rate limits, tokenizers, HBM memory, compute racks, power breakers, cooling radiators, dust buildup, and firewall defense against Zero-Day Vex.
- **Dual-Currency Life Sim:** Juggle Company Funds (hardware upgrades & datacenter expansion) alongside Personal Funds (home cooking, clinic visits, spouse perks, bills, and saving for your dream home).
- **Explorable World & Minigames:** Walk or commute across a cozy pixel-art neighborhood with 6 enterable buildings, smart city traffic, 4 selectable spouse types, and 7 interactive arcade minigames.

This repository serves both as a **ready-to-play Windows game** and as a **complete C++ game development & design reference** (source code, CMake setup, pixel assets, and full visual design blueprints).

---

## How to Download

Download the latest pre-built release directly from the **[GitHub Releases](https://github.com/kurzyrio/Youre-IT-2.0/releases/latest)** page.

Every release automatically builds and publishes **two Windows x64 zip packages** so you can choose the one that fits your needs:

| Package | File Name Pattern | Purpose | What's Inside |
| :--- | :--- | :--- | :--- |
| **1. Game Only** | `Youre-IT-2.0-vX.Y.Z-windows-x64-game-only.zip` | **Play immediately** with the smallest download size. | `youre_it_2.exe`, `assets/` |
| **2. Game + Source & Blueprints** | `Youre-IT-2.0-vX.Y.Z-windows-x64-with-source.zip` | **Play, study, review, or rebuild** — includes the full C++ source code and all visual design blueprints. | `youre_it_2.exe`, `assets/`, `src/`, `include/`, `blueprints/` (6 PNG sheets + PDF), `CMakeLists.txt`, `VERSION`, `README.md` |

### Quick Start (Windows x64)
1. Go to **[Latest Release](https://github.com/kurzyrio/Youre-IT-2.0/releases/latest)** and open the **Assets** section.
2. Download either the **Game Only** zip or the **Game + Source & Blueprints** zip.
3. Right-click the downloaded `.zip` file and choose **Extract All...** to any folder.
4. Open the extracted folder and double-click **`youre_it_2.exe`** to play *(keep the `assets/` folder next to `youre_it_2.exe`)*.

> The executable is statically linked with SFML and all dependencies — no extra runtime DLLs or installers are required.

---

## Included Design Blueprints (`blueprints/`)

The **Game + Source & Blueprints** zip (and `Task/blueprints/` in this repo) includes the complete 6-sheet visual design package as individual PNGs plus a compiled printable PDF:

| File | Description |
| :--- | :--- |
| `01_game_storyboard.png` | 4-scene narrative storyboard (hire, datacenter loop, Zero-Day Vex crisis, win/lose endings) |
| `02_level_design_and_maps.png` | All 6 playable maps and enterable interiors rendered from live map JSON & tilesets |
| `03_character_and_objects.png` | Hero archetypes, allies, pedestrians, wildlife, hazards, vehicles, and game objects |
| `04_user_interface_design.png` | 5 core UI screen mockups (Start, Career & Life Roadmap, Pause, Victory, Failure) |
| `05_game_flowchart.png` | Complete ISO 5807 core-loop flowchart covering all win, failure, and recovery paths |
| `06_game_screen_layout.png` | Annotated AI Datacenter gameplay screen with numbered HUD & world callouts |
| `Youre_IT_2_Visual_Blueprints.pdf` | All 6 blueprint sheets compiled into a single printable landscape PDF |

---

## Building from Source

Requires **CMake 3.28+** and a **C++17** compiler on Windows (MSVC / Visual Studio or MinGW). All third-party libraries (SFML 3.0.2, GLM, nlohmann/json, magic_enum, fmt) are fetched and built automatically via CMake `FetchContent`.

```powershell
cmake -B build -A x64
cmake --build build --config Release --parallel
```

The compiled executable and copied `assets/` folder are output to `build/Release/`.

---

## Project Structure

```text
.
├── assets/                 # Pixel-art sprites, tilesets, fonts, maps, shaders, and poster
├── include/                # C++17 headers (simulation, rendering, UI, audio, save system)
├── src/                    # C++17 implementation organized by core, world, sim, render, and ui
├── Task/blueprints/        # Visual blueprint PNG sheets and compiled PDF
├── .github/workflows/      # Automated Windows x64 CI and versioned dual-zip GitHub Releases
├── CMakeLists.txt          # CMake build and static dependency configuration
└── VERSION                 # Canonical SemVer version for automated GitHub Releases
```
