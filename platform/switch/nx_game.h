/* The game's Switch entry points that main.c calls (platform/switch/nx_game.c).
 * The rest of the game's host (video.h, audio.h) is implemented on nx_host.h
 * by nx_game.c and nx_sound.c. */
#ifndef NX_GAME_H
#define NX_GAME_H

/* Where the owner puts the ROM, and where the save and options live. */
#define NX_GAME_DIR "sdmc:/switch/esmeralda-nx"
#define NX_GAME_ROM NX_GAME_DIR "/rom.gba"
#define NX_GAME_SAVE NX_GAME_DIR "/emerald.sav"

/* Opens the host (run log folder, window, audio, pad), then appends the
 * whitespace-separated options in NX_GAME_DIR/args.txt to argv, after taking
 * out the host's own: --ff-mult N, --filter nearest|sharp, --uncapped (the
 * last is also left for main). The Switch has no command line, so scripted
 * runs (--press, --frames, --shot) come from that file. 0, or -1 when the
 * host could not start (the reason is in boot.log). */
int nx_game_start(int *argc, char ***argv);

/* A replay's output folder by default: replay/ in the run's log folder. */
const char *nx_game_replay_dir(void);

/* Shows why the game cannot run on screen (the system error applet) and
 * in boot.log, then closes the host. */
void nx_game_fail(const char *reason);

#endif /* NX_GAME_H */
