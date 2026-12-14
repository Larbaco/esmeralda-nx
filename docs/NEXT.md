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
- **Speed range:** steps from 1× to 8× (step size is the "speed step"
  option, 1× by default). Speeds below 1× are left out for now.
- **Sound above 2×:** off. Later: a fix that keeps the music at its normal
  speed whatever the game speed is.
- **QoL in waves** (all toggles, off = the original game):
  - **W1:** instant text (a 4th speed kept in the port's settings file, not
    the save), HP/EXP bar speed, hold A/B to advance text, run indoors,
    B toggles running, the repel "use another?" prompt, B drops a held
    Pokémon in the PC, and the modern Exp. Share.
  - **W2:** reusable TMs, trade evolutions without trading, forget HMs
    anywhere.
  - **W3** (approved 2026-12-14): the 16 features below, from the research.
    Not in W3: the items listed as rejected, and item 14's second
    registered item. Ranked, with how many Emerald QoL hacks have each. The pret
    wiki pages named are under https://github.com/pret/pokeemerald/wiki/.
    1. HMs usable from the bag with the badge, no Pokémon needs to know
       them (many; wiki `Use-HMs-Without-Any-Pokemon-in-your-Party-Knowing-Them`).
    2. Fishing always hooks, no timing game (many; `Fish-Will-Now-Always-Get-on-Hook`).
    3. Summary screen: stats colored by nature, IVs/EVs, Hidden Power type
       (many; `Colored-stats-by-nature-in-summary-screen`, `Show-IVs-EVs-in-Summary-Screen`).
    4. Swap Mach/Acro Bike anywhere (many).
    5. Use Potions, candies, PP Up repeatedly from the party menu (a few;
       `Repeated-Field-Medicine-Use`).
    6. Fast Pokémon Center heal (a few; `Speedy-Nurse-Joy`).
    7. B in a wild battle moves the cursor to Run (a few;
       `Push-B-in-wild-battle-moves-to-Run`).
    8. R throws the last-used Poké Ball (a few; pokeemerald-expansion).
    9. Party/PC shortcuts: Select swaps party slots, nickname from the party
       menu, "Move Pokémon" first in the PC (a few).
    10. Skip the copyright/intro, the second save confirmation, warp fades
        (a few; settings in our file, not a save flag).
    11. Overworld poison stops at 1 HP (a few).
    12. Berries and the blender: fewer messages, throw all berries at once (a few).
    13. Match Call only when a trainer wants a rematch (a few;
        `Get-Match-Calls-Only-If-Caller-Wants-a-Rematch`).
    14. A full bag sends items to the PC (a few). A second registered item
        would need a new save field: rejected (rule 5).
    15. Move Relearner from the party menu, still paying a Heart Scale (a few).
    16. Event tickets without Mystery Gift: sets vanilla flags and items, the
        save stays valid but holds event content (a few).
    Rejected: DexNav (new save data), a bigger bag (changes the save layout),
    EV/IV editors and mints, pocket heal/mart, level caps, type hints
    (difficulty or legality).

## Still open

- **QoL:** which features to add.

## Later (only after everything above, or when the owner asks)

- **Map zoom-out in the PokeDaisy style:** a wider view of the overworld.
  The reference still needs to be studied when this starts.
