#ifndef _VECTORS_H
#define _VECTORS_H

#include "arch.h"

typedef void (*Vector)(void);

typedef struct {
    Vector timer_isr;
    Vector trap0_handler;
    Vector trap1_handler;
    Vector uart_isr;
} Vectors;

/**
 * timer_isr - the timer interrupt handler
 * trap_handler - the trap0 handler
 */
//void isr_configure(REG("a0") void (*timer_isr)(void), REG("a1") void (*trap0_handler)(void));
void vectors_configure(REG("a0") Vectors *vectors);

#endif
