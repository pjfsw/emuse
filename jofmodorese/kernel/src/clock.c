#include "clock.h"
#include "scheduler.h"
#include "irq.h"
#include "errors.h"

// A counter of its own for whole seconds: jiffies, at TICK_HZ, overflows
// after 331 days, this one after 136 years
static volatile uint32_t uptime_seconds;
static volatile uint16_t ticks_this_second;

// The time of day is uptime_seconds + offset, from when it was set
static uint32_t offset;
static bool is_set;

void clock_tick(void) {
    if (++ticks_this_second == TICK_HZ) {
        ticks_this_second = 0;
        uptime_seconds++;
    }
}

uint32_t k_uptime(void) {
    return uptime_seconds;      // One 32-bit read: the timer can not change it half way
}

uint32_t k_uptime_milliseconds(void) {
    uint16_t sr = irq_save();   // No tick between reading the two
    uint32_t seconds = uptime_seconds;
    uint16_t ticks = ticks_this_second;
    irq_restore(sr);
    return (seconds * 1000) + ((ticks * 1000UL) / TICK_HZ);
}

uint32_t k_time(void) {
    uint16_t sr = irq_save();   // offset and is_set together, as set by k_set_time
    uint32_t time = is_set ? (uptime_seconds + offset) : 0;
    irq_restore(sr);
    return time;
}

int k_set_time(REG("d1") uint32_t seconds) {
    if (seconds == 0) {
        return -EINVAL;         // 0 means "not set" to k_time
    }
    uint16_t sr = irq_save();   // No tick between reading uptime_seconds and setting offset
    offset = seconds - uptime_seconds;
    is_set = true;
    irq_restore(sr);
    return 0;
}
