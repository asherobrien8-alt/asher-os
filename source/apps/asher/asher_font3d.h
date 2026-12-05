#ifndef ASHER_FONT3D_H
#define ASHER_FONT3D_H
#include <stdbool.h>
/* the 3D retro lettering (see asher_font3d.c) */
enum { F3D_BIG, F3D_SMALL, F3D_TINY };
#define F3D_PLAIN 0x01000000   /* or into the colour: no outline or side */
void f3d_init(void);
bool f3d_ok(int which);
int  f3d_h(int which);
int  f3d_text_w(int which, const char *s);
void f3d_draw(int which, int x, int y, unsigned rgb, const char *s);

/* pop-up messages: true if shown (false: use the old splash) */
bool asher_toast(const char *text, int ticks, bool rockbox_screen);
void asher_toast_overlay(void);
bool asher_toast_expired(void);
int  asher_toast_tmo(int tmo);
bool asher_toast_hold(const char *text, int ticks, bool may_wait); /* full time */
void asher_toast_resume(void);
extern int aui_depth;
#endif
