#ifndef IRQ_H
#define IRQ_H

#include "arch.h"

/**
 * timer_isr - the timer interrupt handler
 * trap_handler - the trap0 handler
 */
void isr_configure(REG("a0") void (*timer_isr)(void), REG("a1") void (*trap0_handler)(void));

#endif
