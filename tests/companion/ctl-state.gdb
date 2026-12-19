# Run by tests/companion/ctl-state.sh on the host build (a position independent executable: the addresses are taken after it starts). Logs, at every host frame hook, what the executor's view says
# ("V") and what pret's own globals say ("S"), and, at the target choice, the experiments of ctl_state.py's checks.
set pagination off
set confirm off
set $hits = 0
set $done = 0

define show
  call (void)companion_control_view($v)
  printf "V frame=%u on=%d k=%d b=%d cur=%d mv=%d tg=%d back=%d\n", frame, $v->on, $v->kind, $v->battler, $v->cursor, $v->moves, $v->targets, $v->back
  printf "S frame=%u in=%d sel=%d type=%u count=%d f0=%d f2=%d ca0=%d cm0=%d ca2=%d cm2=%d ct=%d pos0=%d pos2=%d\n", frame, gMain.inBattle, ((void *)gBattleMainFunc == $SEL), gBattleTypeFlags, gBattlersCount, ((void *)gBattlerControllerFuncs[0] == $A) + 2 * ((void *)gBattlerControllerFuncs[0] == $M) + 3 * ((void *)gBattlerControllerFuncs[0] == $T), ((void *)gBattlerControllerFuncs[2] == $A) + 2 * ((void *)gBattlerControllerFuncs[2] == $M) + 3 * ((void *)gBattlerControllerFuncs[2] == $T), gActionSelectionCursor[0], gMoveSelectionCursor[0], gActionSelectionCursor[2], gMoveSelectionCursor[2], gMultiUsePlayerCursor, gBattlerPositions[0], gBattlerPositions[2]
end

# The game's own answer to "which battlers can the target cursor visit for this move": RIGHT pressed in HandleInputChooseTarget
# until the cursor is back where it began. The move is put in the party Pokemon's slot the game reads.
define cycle
  set $mask = 1 << gMultiUsePlayerCursor
  set $start = gMultiUsePlayerCursor
  set $n = 0
  while $n < 8
    set gMain.newKeys = 0x10
    call (void)HandleInputChooseTarget()
    set gMain.newKeys = 0
    set $mask = $mask | (1 << gMultiUsePlayerCursor)
    set $n = $n + 1
    if gMultiUsePlayerCursor == $start
      loop_break
    end
  end
end

break companion_control_frame
commands 1
  silent
  if $hits == 0
    set $v = (struct companion_ctl_view *)malloc(64)
    set $A = (void *)'battle_controller_player.c'::HandleInputChooseAction
    set $M = (void *)'battle_controller_player.c'::HandleInputChooseMove
    set $T = (void *)'battle_controller_player.c'::HandleInputChooseTarget
    set $SEL = (void *)'battle_main.c'::HandleTurnActionSelectionState
  end
  set $hits = $hits + 1
  show
  if $hits > 1 && !$done && (void *)gBattlerControllerFuncs[0] == $T && $v->kind == 3
    # At the target choice, seen by the executor: the experiments. The move at the menu's cursor is what the game reads
    # (the party Pokemon's own); the target flags of that move are what the cycle tests, so the same cursor and the same
    # flags must give the same set in both. Then the flag that lets the user be chosen is set on the move, and again.
    set $done = 1
    disable 1
    set gActiveBattler = 0
    # the battle types whose controllers are not these three functions: LINK, SAFARI, WALLY_TUTORIAL, RECORDED, RECORDED_LINK
    set $saved_type = gBattleTypeFlags
    set $j = 0
    while $j < 5
      if $j == 0
        set $fl = 0x2
      end
      if $j == 1
        set $fl = 0x80
      end
      if $j == 2
        set $fl = 0x200
      end
      if $j == 3
        set $fl = 0x1000000
      end
      if $j == 4
        set $fl = 0x2000000
      end
      set gBattleTypeFlags = $saved_type | $fl
      call (void)companion_control_frame(frame)
      call (void)companion_control_view($v)
      printf "F flag=%d k=%d\n", $fl, $v->kind
      set $j = $j + 1
    end
    set gBattleTypeFlags = $saved_type
    call (void)companion_control_frame(frame)
    set $i = 0
    while $i < 5
      if $i < 4
        set gMoveSelectionCursor[0] = $i
      else
        set gMoveSelectionCursor[0] = 0
        set gBattleMoves[(unsigned short)gBattleMons[0].moves[0]].target = gBattleMoves[(unsigned short)gBattleMons[0].moves[0]].target | 2
      end
      set $mv = (unsigned short)gBattleMons[0].moves[gMoveSelectionCursor[0]]
      call (void)companion_control_frame(frame)
      call (void)companion_control_view($v)
      set $shown = $v->targets
      set gMultiUsePlayerCursor = 1
      cycle
      printf "C slot=%d move=%d flags=%d view_tg=%d game_tg=%d\n", gMoveSelectionCursor[0], $mv, gBattleMoves[$mv].target, $shown, $mask
      set $i = $i + 1
    end
    enable 1
  end
  continue
end
run
quit
