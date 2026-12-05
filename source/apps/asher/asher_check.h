#ifndef ASHER_CHECK_H
#define ASHER_CHECK_H
/* Asher OS: menu choices that show a checkmark next to the one that's set.
 * The name gets a "\x01" on the end, which the list drawing turns into a
 * tick at the right edge of the row (apps/gui/bitmap/list.c). */
#include <stdio.h>
#include <stdint.h>
#include "menu.h"

struct asher_chk { const char *label; int (*get)(void); int val; };

static inline char *asher_chk_text(int sel, void *data, char *buf, size_t n)
{
    (void)sel;
    const struct asher_chk *c = data;
    snprintf(buf, n, "%s%s", c->label, c->get() == c->val ? "\x01" : "");
    return buf;
}

/* a choice: runs func(param) when clicked, ticked while get() == val */
#define ASHER_CHOICE(name, label, func, param, getter, value)                \
    static const struct asher_chk name##_chk = { label, getter, value };     \
    MENUITEM_FUNCTION_DYNTEXT_W_PARAM(name,                                  \
        MENU_EXITAFTERTHISMENU | MENU_FUNC_USEPARAM, func,                   \
        (void *)(intptr_t)(param), asher_chk_text, NULL,             \
        (void *)&name##_chk, NULL, Icon_NOICON)
#endif
