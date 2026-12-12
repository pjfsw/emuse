#ifndef _INIT_H
#define _INIT_H

/*
 * The first task, pid 1, started by scheduler_start: brings up the
 * rest of the system. Runs in supervisor mode, as part of the kernel.
 */
int init_main(void);

#endif
