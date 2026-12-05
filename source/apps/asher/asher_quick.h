#ifndef ASHER_QUICK_H
#define ASHER_QUICK_H
void asher_music_mode(void);     /* music controls panel (hold Menu) */
int asher_shuffle_menu(void);    /* Shuffle / Repeat / Queue menu (hold Menu on music screens); 1 = open the queue */
/* a small pop-up menu over the screen: returns the row picked, or -1 */
int asher_popup(const char *title, const char *line, const char *const *items, int n);
#endif
