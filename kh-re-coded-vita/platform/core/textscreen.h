/* Full-screen text on the Vita display without OpenGL. Used for setup errors before
 * vitaGL starts and for the crash report when the game can no longer draw. */
#ifndef KH_TEXTSCREEN_H
#define KH_TEXTSCREEN_H

#include <stdint.h>

/* 960x544 display, 16x16 pixel cells: 60 columns by 34 rows. */
#define KH_TEXT_SCREEN_COLS 60
#define KH_TEXT_SCREEN_ROWS 34

int kh_textscreen_init(void);
int kh_textscreen_ready(void);
void kh_textscreen_clear(uint32_t color);
void kh_textscreen_text(int col, int row, const char *text, uint32_t color);
void kh_textscreen_present(void);
/* Wait for Cross, Circle or Start (0: no timeout). */
void kh_textscreen_wait(int timeout_ms);

#endif
