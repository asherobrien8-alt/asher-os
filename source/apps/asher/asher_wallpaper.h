#ifndef ASHER_WALLPAPER_H
#define ASHER_WALLPAPER_H
#include <stdbool.h>
#include "config.h"
#include "lcd.h"
/* Wallpaper pack (.awp): "AWP1", u16 width, u16 height, u16 frames,
 * u16 frame_ms, then raw RGB565 frames. Packs are loaded into RAM once so
 * the hard drive can sleep. Each wallpaper has a full-screen pack and a
 * small 160x120 pack ("<name>_s") for the Stats screen box. */
#define ASHER_BOX_W 160
#define ASHER_BOX_H 120

void asher_wallpaper_set(const char *scene, bool follow_time); /* NULL = off */
const fb_data *asher_wp_full(void);   /* current 320x240 frame or NULL */
const fb_data *asher_wp_small(void);  /* current 160x120 frame or NULL */
const fb_data *asher_wp_small_still(void); /* its first frame, no animation */
bool asher_wp_animated(void);         /* more than one frame? */
int  asher_wp_frame_ticks(void);      /* ticks between frames */
int  asher_wp_frame_no(void);         /* changes whenever the frame changes */
const char *asher_scene_for_time(void);
void asher_wp_prepare(void);           /* load the wallpaper now if needed */
void asher_wp_set_loading_cb(void (*cb)(int pct));

/* Settings > Wallpaper preview */
#define ASHER_PV_W 224
#define ASHER_PV_H 168
bool asher_wp_preview_open(const char *scene, bool timed);
void asher_wp_preview_close(void);
int  asher_wp_preview_load(int count);     /* returns percent loaded */
bool asher_wp_preview_ready(void);
bool asher_wp_preview_loading(void);
int  asher_wp_preview_ticks(void);
int  asher_wp_preview_frame_no(void);
const fb_data *asher_wp_preview_frame(void);
#endif
