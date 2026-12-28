/* savedir.h: the saves of a game on a computer, in the game's own folder (savedir.c) */
#ifndef RR_SAVEDIR_H
#define RR_SAVEDIR_H
/* game: the game's own folder, made if need be; own: the player's own folder of the system. RR_SAVEDIR names another */
const char *desktop_save_dir(const char *game, const char *own);
#endif
