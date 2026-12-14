/* Whose save: the Switch user playing, and their save folder
 * (platform/switch/nx_profile.c, docs/NX_GAME.md "Profiles"). */
#ifndef NX_PROFILE_H
#define NX_PROFILE_H

/* The save for the ROM at `rom`, in the player's folder. The user is the
 * preselected one (a HOME forwarder or a title-override launch), else the
 * only one, else the one picked in the system's profile selector; without
 * the account service, the shared folder. The folder is NX_GAME_DIR/saves/<uid>;
 * the first time, the saves NX_GAME_DIR holds are copied into it. In it the
 * save takes the ROM's name, as in mGBA ("<name>.gba" saves to "<name>.sav"),
 * or is an emerald.sav from before that rule while no "<name>.sav" exists.
 * NX_GAME_DIR stands in when the folder cannot be made. NULL when the player
 * cancelled the selector or it failed: the game must not start, and nothing
 * was written. */
const char *nx_profile_save_path(const char *rom);

/* Closes the account service when it is open. */
void nx_profile_exit(void);

#endif /* NX_PROFILE_H */
