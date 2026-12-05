#ifndef ASHER_POWER_H
#define ASHER_POWER_H
#include <stdbool.h>
/* false = the user cancelled; low_batt: the 1% screen (can't be cancelled) */
bool asher_shutdown_countdown(bool low_batt);
void asher_shutdown_aborted(void);     /* undo after a later cancel */
#endif
