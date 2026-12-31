#ifndef _SCREEN_H
#define _SCREEN_H

#include "arch.h"

/*
 * The graphics card as a text screen. While it is on, it shows what is
 * written to the console, and the keys still come from the serial port.
 *
 * The SYS_SET_SCREEN system call: turn the screen of the task's console
 * on with a font (SCREEN_FONT_4X10...), or off with SCREEN_OFF. Uses no
 * memory while it is off. Returns 0, -ENOMEM, or -EINVAL if there is no
 * such font.
 */
int k_set_screen(REG("d1") int font_number);

#endif
