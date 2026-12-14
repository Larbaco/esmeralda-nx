# Next iteration: controls and port settings (not started)

The owner set these goals on 2026-12-13. Nothing is implemented yet.

## Goals

1. **Button mapping**

   | Button | Action |
   |---|---|
   | ZL | speed down |
   | ZR | speed up (replaces today's hold-ZR fast-forward at 3×) |
   | X | map |
   | Y | bag |

2. **Port settings inside the game's own OPTION menu**, not in a separate
   overlay. The first new options:
   - **Speed step:** how much each ZL/ZR press changes the speed.
   - **Button remapping.**
   - **QoL features:** the owner will choose which ones later.

## Constraints already settled

- Saves stay in the GBA layout (CLAUDE.md rule 5). The port's settings go in
  their own file on the SD, never in `emerald.sav`, so a save still moves to
  mGBA and back (G4).
- pret stays pinned. The OPTION menu changes are patches (`docs/PATCHES.md`).
- The gates still hold: same pixels and logs on the route, the menus replay
  and the saves checks while the new options are at their defaults.

## Open questions for the owner

- **Speed range:**
  - What are the lowest and highest speeds?
  - Is there a speed below 1× (for example 0.5×), or is uncapped the top?
- **Speed while playing:**
  - Is the chosen speed shown on screen?
  - Is it kept between sessions?
- **Map (X):**
  - Which map: the region map screen (in Emerald it comes from the PokéNav,
    which the player gets in Rustboro), or a map that works from the start?
  - What does X do before the player has the map?
- **Bag (Y):** does it open only in the overworld, where START works, or
  also elsewhere?
- **Remapping:** which buttons can be remapped (GBA buttons only, or the
  port's ZL/ZR/X/Y too)? Should there be a reset to defaults?
