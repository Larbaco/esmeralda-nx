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

## Decisions (owner, 2026-12-13)

- **Speed:**
  - Every launch starts at 1×; the speed is not kept between sessions.
  - The current speed shows in a small overlay in the top-left corner.
  - Speeds below 1× exist only when an option in the menu turns them on.
- **Map (X):** opens only once the player has the map; before that X does
  nothing.
- **Bag (Y):** opens from anywhere. What "anywhere" means in battles,
  cutscenes and other menus is still to be worked out with the owner.
- **Remapping:** every button can be remapped, including the port's
  ZL/ZR/X/Y, and an option resets all of them to the defaults.

## Still open

- **Speed:** what is the top speed (a fixed multiple, or uncapped)? What
  are the steps below 1×?
- **QoL:** which features to add.
