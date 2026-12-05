#ifndef ASHER_MODEL_H
#define ASHER_MODEL_H
/* which iPod this is (read once, then kept; see asher_model.c) */
const char *asher_model_name(void);     /* "iPod Classic 6th gen" */
const char *asher_model_detail(void);   /* "160 GB  -  Black  -  2007" */
const char *asher_model_number(void);   /* "MB150" ("" if unknown) */
const char *asher_model_serial(void);   /* "" if unknown */
#endif
