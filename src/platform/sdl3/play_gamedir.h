#ifndef PLAY_GAMEDIR_H
#define PLAY_GAMEDIR_H

#include <stddef.h>

/* sfplay without arguments: moves to the user's settings folder, then finds the game (next to the program, the one chosen
 * before, or asks). 0 = `out` is a game folder with a Save/ that can be written, -1 = the player gave up. */
int gamedir_app_start(char *out, size_t n);

#endif
