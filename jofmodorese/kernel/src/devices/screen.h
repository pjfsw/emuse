#ifndef _SCREEN_H
#define _SCREEN_H

#include "arch.h"

/*
 * The graphics card as a text screen. While it is on, it shows what is
 * written to the console, and the keys still come from the serial port.
 *
 * The SYS_SET_SCREEN system call: turn the screen of the task's console
 * on or off. Uses no memory while it is off. Returns 0, or -ENOMEM.
 */
int k_set_screen(REG("d1") int is_on);

#endif
