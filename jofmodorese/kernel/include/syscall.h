#ifndef SYSCALL_H
#define SYSCALL_H

#include <arch.h>

/*
 * System call numbers, the index in syscall_table (src/syscall.c).
 * Function number in d0, arguments in d1, a1 and d2, result in d0.
 */
#define SYS_EXIT    0
#define SYS_SLEEP   1
#define SYS_READ    2
#define SYS_TASKLIST 3
#define SYS_WRITE   4
#define SYS_MALLOC  5
#define SYS_FREE    6
#define SYS_MEMORY_INFO 7
#define SYS_SPAWN   8
#define SYS_READ_SECTOR 9       // Debugging only, until there are files

/* File descriptors. For now only these, without open/close */
#define STDIN   0
#define STDOUT  1
#define STDERR  2

REG("d0") int syscall0(REG("d0") int nr)
INLINE_ASM("\ttrap\t#0");

REG("d0") int syscall1(REG("d0") int nr, REG("d1") int arg)
INLINE_ASM("\ttrap\t#0");

REG("d0") int syscall2(REG("d0") int nr, REG("d1") int arg1, REG("a1") void *arg2)
INLINE_ASM("\ttrap\t#0");

REG("d0") int syscall3(REG("d0") int nr, REG("d1") int arg1, REG("a1") void *arg2, REG("d2") int arg3)
INLINE_ASM("\ttrap\t#0");

// Exit task
#define sysexit(exit_code) syscall1(SYS_EXIT,(exit_code))

// Sleep for at least ms milliseconds (rounded up to whole timer ticks)
#define syssleep(ms) syscall1(SYS_SLEEP,(ms))

// Read up to length bytes from fd (STDIN for now) into buffer. Waits
// until there is at least one, then returns what is available. Enter
// is read as '\n'. Returns the number read, or -1 on error.
#define sysread(fd, buffer, length) syscall3(SYS_READ,(fd),(void *)(buffer),(length))

// Copy information about up to capacity tasks into buf (TaskInfo, see
// taskinfo.h). Returns the total number of tasks, which can be more
// than capacity: then only the first capacity were copied.
#define systasklist(buf, capacity) syscall2(SYS_TASKLIST,(capacity),(buf))

// Write length bytes to fd (STDOUT or STDERR for now),
// '\n' becomes "\r\n". Not mixed with other tasks' output. Returns
// length, or -1 on error.
#define syswrite(fd, buffer, length) syscall3(SYS_WRITE,(fd),(void *)(buffer),(length))

// Allocate the specified number of bytes. Return 0 upon failure, or a pointer to memory
#define sysmalloc(size) ((void *)syscall1(SYS_MALLOC,(size)))

// Free the allocated area starting at address
#define sysfree(address) syscall1(SYS_FREE,(int)(address))

// Fill in info (MemoryInfo, see memory_info.h) with the state of the
// heap. Returns 0, or -1 on error.
#define sysmemoryinfo(info) syscall1(SYS_MEMORY_INFO,(int)(info))

// Start entry (a function int entry(void)) as a new user task called
// name, at normal priority. Its return value becomes its exit code.
// Returns its pid, or -1 if there is no free slot.
#define sysspawn(name, entry) syscall2(SYS_SPAWN,(int)(entry),(void *)(name))

// Debugging only: read one 512-byte sector of block device number
// device into buffer. Returns 0, or a negative error code. Goes away
// when programs can read files instead.
#define sysreadsector(device, sector, buffer) syscall3(SYS_READ_SECTOR,(device),(void *)(buffer),(sector))

#endif
