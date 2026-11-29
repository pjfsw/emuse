#ifndef IRQ_H
#define IRQ_H

#include "arch.h"

void isr_configure(REG("a0") void (*timer_isr)(void));

#endif
