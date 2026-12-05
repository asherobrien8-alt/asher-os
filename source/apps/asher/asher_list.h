#ifndef ASHER_LIST_H
#define ASHER_LIST_H
#include <stdbool.h>
#include <stddef.h>

#define AUI_BACK (-1)

struct aui_list;
/* fill buf with the item's main text, sub (may be NULL) with its second line */
typedef void (*aui_list_get_fn)(struct aui_list *l, int i, char *buf, size_t n,
                                char *sub, size_t subn);
/* return 0 to stay, AUI_BACK to leave the list, or a GO_TO_* code (> 0) */
typedef int (*aui_list_sel_fn)(struct aui_list *l, int i);

struct aui_list {
    const char *title;
    int count;
    int sel, top;
    bool two_line;
    bool chevrons;        /* show ">" on every row (submenus) */
    bool letter_jump;     /* big first-letter bubble while fast scrolling */
    aui_list_get_fn get;
    aui_list_sel_fn select;
    void *data;
    /* optional: how row i looks (AUI_ROW_* flags) */
    int (*style)(struct aui_list *l, int i);
    bool music;           /* the music keys (play, skip, seek) work here */
    /* optional: hold Play on row i (the song menu); returns like select */
    int (*hold)(struct aui_list *l, int i);
};
#define AUI_ROW_ACTION 1   /* a button row (e.g. SHUFFLE SONGS): centred, no letter bubble */
#define AUI_ROW_DOT    2   /* what's playing right now: a red dot */
#define AUI_ROW_CHECK  4   /* the option that's set: a checkmark */

int aui_list_run(struct aui_list *l);
void aui_list_draw(struct aui_list *l, int letter);
#endif
