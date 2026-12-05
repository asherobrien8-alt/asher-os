#ifndef ASHER_USB_H
#define ASHER_USB_H
#include <stdbool.h>
bool asher_usbs_on(void);                 /* this theme draws its own USB screen */
void asher_usbs_draw(bool full);          /* "connected": full, or just the moving part */
void asher_usbs_eject(bool full, int pct);/* "OK to disconnect", pct 0..1000 */
#endif
