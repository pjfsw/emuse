#ifndef _INPUT_H
#define _INPUT_H

#include "arch.h"
#include "types.h"
#include "wait_queue.h"

#define INPUT_BUFFER_SIZE 256   /* The uint8_t positions wrap around by themselves */

/*
 * Keyboard input for one or more tasks. A zero-filled Input is empty.
 */
typedef struct Input {
    uint8_t   buffer[INPUT_BUFFER_SIZE];
    uint8_t   rd;               /* Next character to read */
    uint8_t   wr;               /* Next free position, rd == wr: empty */
    WaitQueue queue;            /* Tasks waiting for a character */
} Input;

/* Number of unread characters (a macro: vbcc does not inline at -O=1) */
#define input_count(in) ((uint8_t)((in)->wr - (in)->rd))

/* Add a character and wake the task that has waited longest, from interrupts */
void input_add(REG("a0") Input *input, REG("d0") uint8_t c);

/*
 * Wait until there is at least one character, then copy the available
 * ones, up to length. Returns the number copied. Only from task context
 */
int input_read(Input *input, uint8_t *buffer, int length);

#endif
