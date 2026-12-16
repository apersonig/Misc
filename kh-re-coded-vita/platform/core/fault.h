#ifndef KH_FAULT_H
#define KH_FAULT_H

/* Install the kubridge fault handlers (no-op without the plugin). */
void fault_init(void);

/* Nonzero while a crash report is waiting on screen; the display loop pauses so the
 * direct framebuffer report stays visible. */
int kh_fault_active(void);

#endif
