#ifndef DC_SETTINGS_H
#define DC_SETTINGS_H

#include "dc_game.h"
#include "dc_scene.h"

/* Players get the fixed version of a game, whatever an older settings file says. A save keeps the
 * version it was begun with. */
#define VERSION_CHOICE false

typedef struct {
    ViewOptions view;
    bool careful_run;
    bool fixed; /* with VERSION_CHOICE: which version new games are */
    int number[OPTION_MAX];
    char text[OPTION_MAX][OPTION_TEXT_MAX];
} Settings;
extern Settings settings;

int option_choices(const Option *o); /* how many */
void settings_load(void);            /* not for the thread that draws */
void settings_save(void);
char *settings_name(void); /* the hero's, OPTION_TEXT_MAX long; NULL when the game has no names */
bool settings_take_failure(void); /* the card refused them; true once */

#endif
