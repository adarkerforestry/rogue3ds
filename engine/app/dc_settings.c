/* What the player has set, and its file on the card. */
#include "dc_settings.h"

#include <stdlib.h>
#include <string.h>

#include "dc_later.h"
#include "dc_run.h"

#define SETTINGS_FILE "settings.txt"

Settings settings;
static volatile bool failed;

/* The numbers in the file, by name. "height" is the depth: two older scales had better names. */
static const struct {
    const char *name;
    int *value;
    int count;
} numbers[] = {
    { "colors", &settings.view.palette, PALETTE_COUNT },
    { "glow_neon", &settings.view.glow_neon, GLOW_MOST + 1 },
    { "glow_other", &settings.view.glow_other, GLOW_MOST + 1 },
    { "symbols", &settings.view.symbols, 2 },
    { "zoom", &settings.view.zoom, ZOOM_COUNT },
    { "height", &settings.view.depth, DEPTH_MOST + 1 },
};
static const struct {
    const char *name;
    bool *value;
} switches[] = {
    { "tied", &settings.view.tied },
    { "careful", &settings.careful_run },
    { "fixed", &settings.fixed },
};
#define COUNT(list) (sizeof(list) / sizeof *(list))

int option_choices(const Option *o)
{
    int n = 0;
    while (n < (int)COUNT(o->choice) && o->choice[n] != NULL) {
        n++;
    }
    return n;
}

static void read_line(const char *name, const char *value)
{
    const int number = atoi(value);
    for (size_t i = 0; i < COUNT(numbers); i++) {
        if (strcmp(name, numbers[i].name) == 0 && number >= 0 && number < numbers[i].count) {
            *numbers[i].value = number;
        }
    }
    for (size_t i = 0; i < COUNT(switches); i++) {
        if (strcmp(name, switches[i].name) == 0) {
            *switches[i].value = number != 0;
        }
    }
    for (int i = 0; i < dc_game.option_count; i++) {
        const Option *o = &dc_game.options[i];
        if (strcmp(name, o->id) != 0) {
            continue;
        }
        if (o->type == OPTION_TEXT) {
            snprintf(settings.text[i], sizeof settings.text[i], "%s", value);
        } else if (number >= 0 && number < option_choices(o)) {
            settings.number[i] = number;
        }
    }
}

void settings_load(void)
{
    char line[80], name[16], value[64];
    size_t size;
    settings = (Settings){ .view = { .zoom = 1,
                                     .depth = DEPTH_DEFAULT,
                                     .tied = true,
                                     .glow_neon = glow_percent[GLOW_NORMAL] },
                           .careful_run = true,
                           .fixed = true };
    for (int i = 0; i < dc_game.option_count; i++) {
        read_line(dc_game.options[i].id, dc_game.options[i].initial);
    }
    void *data = later_read(run_path(SETTINGS_FILE), &size);
    FILE *f = data != NULL ? fmemopen(data, size, "r") : NULL;
    while (f != NULL && fgets(line, sizeof line, f) != NULL) {
        if (sscanf(line, "%15s %63[^\r\n]", name, value) == 2) {
            read_line(name, value);
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    free(data);
    if (!GLOW_SLIDER) { /* a file from when there was one */
        settings.view.glow_neon = glow_percent[glow_choice(settings.view.glow_neon)];
        settings.view.glow_other = glow_percent[glow_choice(settings.view.glow_other)];
    }
    if (settings.view.palette >= palette_count()) {
        settings.view.palette = PALETTE_KIND;
    }
}

static void on_card(bool good) { failed = !good; }

void settings_save(void)
{
    char *data = NULL;
    size_t size;
    FILE *f = open_memstream(&data, &size);
    if (f == NULL) {
        return;
    }
    for (size_t i = 0; i < COUNT(numbers); i++) {
        fprintf(f, "%s %d\n", numbers[i].name, *numbers[i].value);
    }
    for (size_t i = 0; i < COUNT(switches); i++) {
        fprintf(f, "%s %d\n", switches[i].name, *switches[i].value);
    }
    for (int i = 0; i < dc_game.option_count; i++) {
        if (dc_game.options[i].type == OPTION_TEXT) {
            fprintf(f, "%s %s\n", dc_game.options[i].id, settings.text[i]);
        } else {
            fprintf(f, "%s %d\n", dc_game.options[i].id, settings.number[i]);
        }
    }
    if (fclose(f) == 0 && later_replace(run_path(SETTINGS_FILE), data, size, on_card)) {
        return;
    }
    failed = true;
}

bool settings_take_failure(void)
{
    const bool was = failed;
    failed = false;
    return was;
}

static int option_at(const char *id)
{
    int i = 0;
    while (i < dc_game.option_count && strcmp(dc_game.options[i].id, id) != 0) {
        i++;
    }
    return i < dc_game.option_count ? i : -1;
}

char *settings_name(void)
{
    const int i = option_at(OPTION_NAME);
    return i < 0 ? NULL : settings.text[i];
}

int option_number(const char *id)
{
    const int i = option_at(id);
    return i < 0 ? 0 : settings.number[i];
}

const char *option_text(const char *id)
{
    const int i = option_at(id);
    return i < 0 ? "" : settings.text[i];
}
