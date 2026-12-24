# MendicantCE Tactical AI (`port/linux/game/mendicant/`)

This directory vendors all 23 native C/H runtime files from **MendicantCE**
(`https://github.com/Adam-AtlasSoftware/MendicantCE`), commit
`40c3dbda868e69a0a2a8547ccb1b26cf245e3b38`, licensed under **AGPL-3.0-or-later**.

Trained neural weights for `mendicant_infer.c` are staged alongside the build
from `port/assets/mendicant/models.aibw` as `mendicant_models.aibw`.

## FaberCE Adaptations
- **Host-Authoritative Forge / Firefight / AI-MP Gate (`mendicant_main.c`):**
  Allows initialization on hosts in Campaign, Co-op, Firefight, Forge, and
  AI-enabled multiplayer maps (waking automatically once `actor_data->actual_count > 0`
  so pure PvP matches incur zero overhead), while staying strictly disabled on
  distributed network clients, film playback, and main menu scenarios.
- **Encounterless Human Enrollment (`mendicant_command.c`, `mendicant_internal.h`):**
  Routes Marines spawned without a scenario encounter (`encounter_index == NONE`,
  e.g. Forge AI or Firefight reinforcements) into `MENDICANT_SYNTHETIC_HUMAN_KEY`
  so they receive scripted drills, vehicle convoy/following, grenade safety,
  and firing personalities.
