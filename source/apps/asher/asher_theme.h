#ifndef ASHER_THEME_H
#define ASHER_THEME_H
#include "menu.h"
extern const struct menu_item_ex asher_theme_menu;      /* layouts */
extern const struct menu_item_ex asher_wallpaper_menu;  /* live wallpapers */
extern int asher_layout;   /* 0 = bubbles, 1 = classic (light), 2 = dark list */
void asher_theme_apply_saved(void);   /* call once at boot */
const char *asher_wallpaper_name(void); /* e.g. "Rainy Cabin" or NULL if off */
#endif
