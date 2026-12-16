/* Boot setup check: ROM file, shader compiler, config and optional HD movie folder.
 * Critical problems are shown on a plain text screen before vitaGL starts. */
#ifndef KH_SETUP_H
#define KH_SETUP_H

#define KH_SETUP_LINE 64

/* Call after config_load() and before video_init(). Records and logs file checks. */
void kh_setup_boot(int config_existed);
int kh_setup_has_errors(void);
/* Draw the critical problems on the display and wait for a button. */
void kh_setup_show_errors(void);
/* Malformed config is a warning: tell the user how to fix it, then continue. */
int kh_setup_has_warnings(void);
void kh_setup_show_warnings(void);
/* Called after rom_open() accepted the dump (including SHA-1). */
void kh_setup_set_rom_ok(void);
/* Status lines for the Port Menu setup screen. Returns the number written. */
int kh_setup_lines(char lines[][KH_SETUP_LINE], int max_lines);

#endif
