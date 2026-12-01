/* Windows: where the game is, and getting it there from the one file the
 * user has (win_import.c). */
#ifndef CHIHIRO_WIN_IMPORT_H
#define CHIHIRO_WIN_IMPORT_H

/* Sets up %LOCALAPPDATA%\<prefix> (log, settings, saves) and returns the
 * game folder: argv[1] or <prefix>_GAME_DIR if it holds the XBE, else the
 * imported copy in %LOCALAPPDATA%\<prefix>\game, importing it first from a
 * file named on the command line (dropped on the exe) or picked in a
 * dialog. NULL when there is no game to run; the user has been told why. */
const char *chihiro_win_setup(int argc, char **argv);

#endif
