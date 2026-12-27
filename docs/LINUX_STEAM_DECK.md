# Linux & Steam Deck Guide (Proton)

Windows is the primary supported release platform for **FaberCE** (including **3D Forge Mode**). On Linux desktop and Steam Deck, you have two options:

## Option 1: Full Build with Forge via Proton (Recommended)

1. Extract `FaberCE-windows-release.zip` to a writable folder, e.g. `~/Games/FaberCE/`.
2. Copy your own Halo CE `maps/` (or Xbox `.iso`/`.xiso`) and optional `custom_maps/` / `mcc_maps/` into that folder.
3. In Steam (Desktop Mode on Steam Deck): **Games** → **Add a Non-Steam Game to My Library...** → pick `FaberCE.exe`.
4. Right-click → **Properties** → **Compatibility** → force **Proton Experimental** (or Proton 9/10).
5. Launch from Gaming Mode or Desktop Mode. Gamepad input works natively via SDL3.

## Option 2: Native Linux Build (No Forge)

The shared engine layer under `port/linux/game/`—including **Firefight 2.0**, **Theater**, **AI bots**, and the **dedicated server CLI**—compiles natively on Linux via `ninja linux` (see [AGENTS.md](../AGENTS.md)). Windows-only **3D Forge Mode** (`port/forge/`) is not included in the native Linux target yet.
