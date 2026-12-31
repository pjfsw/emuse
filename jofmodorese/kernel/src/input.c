#include "types.h"
#include "input.h"
#include "scheduler.h"
#include "irq.h"

#define READ_PART   16          // Characters input_read copies with interrupts off at a time

static bool is_empty(const Input *input) {
    return input->rd == input->wr;
}

void input_add(REG("a0") Input *input, REG("d0") uint8_t c) {
    uint8_t next = input->wr + 1;
    if (next == input->rd) {
        return;                 /* Full, the character is lost */
    }
    input->buffer[input->wr] = c;
    input->wr = next;
    /* Character stored first: a task checking the buffer after this sees it */
    if (input->queue.head != NULL) {
        wake_up_next(&input->queue);
    }
}

int input_read(Input *input, uint8_t *buffer, int length) {
    int count = 0;
    uint16_t sr = irq_save();   /* No character may arrive between the check and wait_on */
    while (is_empty(input)) {
        if (!wait_on_interruptible(&input->queue)) {
            irq_restore(sr);
            return 0;           // Killed: the task exits on its way back to user mode
        }
    }
    while ((count < length) && !is_empty(input)) {
        int part = input_count(input);
        if (part > (length - count)) {
            part = length - count;
        }
        if (part > READ_PART) {
            part = READ_PART;
        }
        uint8_t rd = input->rd;
        for (int i = 0; i < part; i++) {
            *buffer++ = input->buffer[rd++];
        }
        input->rd = rd;
        count += part;
        irq_restore(sr);        // Let waiting interrupts in: at full speed the UART holds only 1.4 ms of input
        sr = irq_save();
    }
    irq_restore(sr);
    return count;
}

