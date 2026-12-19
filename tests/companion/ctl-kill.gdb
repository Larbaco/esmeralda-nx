# Run by tests/companion/ctl-state.sh: the server thread's half of "thirty wrong PINs" is companion_control_kill(); the game
# thread's half is what happens at its next frame. The kill is called from here, at frame 200 of a field run with control on;
# at frame 230 the state is read back through the functions the PORT page uses.
set pagination off
set confirm off
break companion_control_frame if frame == 200
commands 1
  silent
  printf "BEFORE control=%d enabled=%d\n", (int)PlatformSettingGet(PORT_SETTING_COMPANION_CONTROL), (int)companion_control_enabled()
  call (void)companion_control_kill()
  printf "AFTER-KILL-CALL enabled=%d\n", (int)companion_control_enabled()
  continue
end
break companion_control_frame if frame == 230
commands 2
  silent
  set $d = (char *)malloc(16)
  printf "AFTER pin=%d control=%d enabled=%d\n", (int)PlatformCompanionPin($d, 8), (int)PlatformSettingGet(PORT_SETTING_COMPANION_CONTROL), (int)companion_control_enabled()
  continue
end
run
quit
