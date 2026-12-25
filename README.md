# DOOMTERM

A Doom-style 2.5D first-person shooter written in zero-dependency C++17 (standard library + `zlib`) that runs directly in the terminal. It supports both **Ghostty / Kitty Graphics Protocol** and **ANSI Unicode block character** rendering, with live hot-switching between modes.

> **Note:** This project was created with AI coding agents (Antigravity).

## Features

- **Three Rendering Backends** (auto-detected on startup, switchable live with `V`):
  - **`kitty`**: Kitty Graphics Protocol (`a=T,f=24,o=z`), aspect-preserving centered placement, pixel-art Doom HUD bar with reactive marine face, synchronized output (`DECSET 2026`).
  - **`ansi`**: 24-bit TrueColor Unicode half-blocks (`▀`) rendered natively at `cols × ((rows - 2) * 2)` with a crisp native-text status bar.
  - **`quad`**: 24-bit TrueColor 2×2 Unicode quadrant blocks (`▘▝▀▖▌▞▛▗▚▐▜▄▙▟█`) with an exact per-cell 2-color RGB solver for double horizontal resolution in pure text.
- **Ghostty Input Support**: Auto-detects the Kitty Keyboard Protocol (`CSI > 11 u`) for true key-down/key-up simultaneous movement, strafing, turning, and shooting, with automatic hold-decay fallback for standard terminals plus optional SGR mouse click/drag support.
- **Doom-Style Engine & Campaign**:
  - 2.5D DDA raycaster with procedural 64×64 wall, floor, ceiling, and outdoor skybox textures, recessed sliding doors, keycard-locked doors, hidden secret walls, dynamic muzzle-flash lighting, and flickering lights.
  - 4 weapons: Chainsaw, Pistol, Pump Shotgun, and Plasma Rifle.
  - 4 enemy types: Zombieman, Imp (fireballs), Pinky Demon (melee charger), and Cacodemon (floating plasma orb).
  - Explosive nukage barrels with chain reactions, medkits, armor, ammo, keycards, automap (`Tab`), and 3 levels (`E1M1: Phobos Hangar`, `E1M2: Nukage Refinery`, `E1M3: Hell's Gate Citadel`).

## Build & Run

```bash
make
./doomterm                   # Auto-detects Kitty Graphics on Ghostty, falls back to ANSI
./doomterm --renderer=kitty  # Force Kitty Graphics Protocol
./doomterm --renderer=ansi   # Force ANSI Half-Block TrueColor
./doomterm --renderer=quad   # Force ANSI 2x2 Quadrant-Block TrueColor
```

Run tests or headless frame-rate benchmark:

```bash
make test
make bench
```

## Controls

| Key | Action |
|---|---|
| `W` / `A` / `S` / `D` | Move forward/back & strafe |
| `Left` / `Right` (or `J` / `L`) | Turn camera |
| `Up` / `Down` | Move forward/back |
| `Shift` | Sprint |
| `Space` / `Ctrl` / Mouse Left | Fire weapon (drag mouse to turn) |
| `E` / `F` | Open doors, secret walls, or Exit switch |
| `1`–`4` or `[` / `]` | Switch weapons |
| `Tab` / `M` | Toggle automap |
| `V` | Cycle renderer (`KITTY` → `ANSI-HALF` → `ANSI-QUAD`) |
| `P` | Pause |
| `Esc` / `Q` / `Ctrl+C` | Pause / Quit |

## CLI Options

- `-r, --renderer <auto|kitty|ansi|quad>`
- `--width <px>` / `--height <px>` (Kitty framebuffer resolution, default `384×240`)
- `--fps <n>` (target frame rate, default `60`)
- `--level <1-3>` (start on E1M1, E1M2, or E1M3)
- `--no-zlib` (send uncompressed RGB payloads in Kitty mode)
- `--no-mouse` (disable SGR mouse tracking)
- `--benchmark` (headless performance benchmark across all 3 renderers)
