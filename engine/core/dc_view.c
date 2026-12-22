#include "dc_view.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void view_copy(View *to, const View *from)
{
    memcpy(to, from, offsetof(View, map));
    map_copy(&to->map, &from->map);
}

ListItem *list_add(List *l, int key, const char *format, ...)
{
    static ListItem spare; /* a full list: the caller can still write to what it gets */
    ListItem *i = l->count < LIST_MAX ? &l->item[l->count++] : &spare;
    va_list args;
    memset(i, 0, sizeof *i);
    i->key = key;
    va_start(args, format);
    vsnprintf(i->text, sizeof i->text, format, args);
    va_end(args);
    return i;
}
