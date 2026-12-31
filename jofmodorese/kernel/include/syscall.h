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
#define SYS_OPEN    10
#define SYS_CLOSE   11
#define SYS_READ_DIRECTORY 12
#define SYS_SEEK    13
#define SYS_CHANGE_DIRECTORY 14
#define SYS_GET_CURRENT_DIRECTORY 15
#define SYS_WAIT    16
#define SYS_KILL    17
#define SYS_RUN     18
#define SYS_UPTIME  19
#define SYS_TIME    20
#define SYS_SET_TIME 21
#define SYS_UNLINK  22
#define SYS_MAKE_DIRECTORY 23
#define SYS_REMOVE_DIRECTORY 24
#define SYS_INPUT_WAITING 25
#define SYS_UPTIME_MILLISECONDS 26
#define SYS_RENAME  27
#define SYS_READ_RAW 28
#define SYS_SET_ATTRIBUTES 29
#define SYS_STAT    30
#define SYS_SET_MODIFIED 31
#define SYS_LOAD_DEVICE 32
#define SYS_UNLOAD_DEVICE 33
#define SYS_CONTROL_DEVICE 34

// The exit code of a task ended by syskill
#define EXIT_KILLED (-9)

// The exit code of a task ended by a CPU exception (address error, ...)
#define EXIT_FAULT  (-11)

// File descriptors every task starts with, all on its console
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

// Read up to length bytes from fd into buffer. Returns the number read,
// 0 at the end of a file, or a negative error code (errors.h). On the
// console it waits until there is at least one, then returns what is
// available, and Enter is read as '\n'.
#define sysread(fd, buffer, length) syscall3(SYS_READ,(fd),(void *)(buffer),(length))

// As sysread, but on the console the bytes come exactly as they were
// sent: Enter is '\r'. For binary data, such as a file sent over the
// serial port.
#define sysreadraw(fd, buffer, length) syscall3(SYS_READ_RAW,(fd),(void *)(buffer),(length))

// Copy information about up to capacity tasks into buf (TaskInfo, see
// taskinfo.h). Returns the total number of tasks, which can be more
// than capacity: then only the first capacity were copied.
#define systasklist(buf, capacity) syscall2(SYS_TASKLIST,(capacity),(buf))

// Write length bytes to fd. Returns the number written, or a negative
// error code: -EBADF if fd is not open for writing, -ENOSPC when the
// volume is full (after writing what fits). A file grows as needed. On
// the console '\n' becomes "\r\n", not mixed with other tasks' output.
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
// Returns its pid, or a negative error code. Wait for it with syswait:
// until then it keeps its task slot after it has exited.
#define sysspawn(name, entry) syscall2(SYS_SPAWN,(int)(entry),(void *)(name))

// Wait until the task pid, started by this task, has exited, or any of
// them for WAIT_ANY. Its exit code goes into *exit_code (an int, NULL if
// not wanted). Returns the pid, or -ECHILD if there is no such child.
#define WAIT_ANY    (-1)
#define syswait(pid, exit_code) syscall2(SYS_WAIT,(pid),(void *)(exit_code))

// End task pid, as kill -9: it exits with code EXIT_KILLED, its files,
// memory and children cleaned up as usual. Returns 0, or -ESRCH if there
// is no such task, -EPERM for a supervisor task (init, idle).
#define syskill(pid) syscall1(SYS_KILL,(pid))

// Load the program in the hunk file at path and start it as a new task,
// a child of this one, with a copy of argv: a list of strings ending with
// NULL, argv[0] the name as typed. The program gets d0 = argc, a0 = argv.
// Returns its pid, to syswait for, or a negative error code: -ENOENT,
// -ENOEXEC if the file is not a program, -E2BIG, -ENOMEM...
#define sysrun(path, argv) syscall2(SYS_RUN,(int)(path),(void *)(argv))

// Seconds since boot
#define sysuptime() ((unsigned int)syscall0(SYS_UPTIME))

// The time of day: seconds since 1970-01-01 00:00:00, local time, or 0 if
// it has not been set yet. time.h turns it into a date
#define systime() ((unsigned int)syscall0(SYS_TIME))

// Set the time of day to seconds since 1970. Returns 0, or -EINVAL for 0
#define syssettime(seconds) syscall1(SYS_SET_TIME,(int)(seconds))

// Debugging only: read one 512-byte sector of block device number
// device into buffer. Returns 0, or a negative error code. Goes away
// when programs can read files instead.
#define sysreadsector(device, sector, buffer) syscall3(SYS_READ_SECTOR,(device),(void *)(buffer),(sector))

// Open path: "VOLUME:DIRECTORY/FILE", "/DIRECTORY/FILE" on the current
// volume, or relative to the current directory (path.h). Names ignore
// case. flags from fcntl.h: O_RDONLY, O_WRONLY or O_RDWR, and O_TRUNC
// and O_CREAT. Without O_CREAT the file must exist. Returns the fd, or
// a negative error code: -ENOENT, -ENOTDIR, -EISDIR, -EROFS, -EMFILE,
// -EINVAL for a name the file system can not hold, -ENOSPC... A file can
// be open many times for reading, or once for writing: otherwise -EBUSY.
// A read-only file can not be opened for writing: -EACCES.
#define sysopen(path, flags) syscall3(SYS_OPEN,(int)(path),(void *)0,(flags))

// Close fd. Returns 0, or -EBADF. Files still open are closed when the task exits
#define sysclose(fd) syscall1(SYS_CLOSE,(fd))

// Read the next entry of the directory open as fd into entry
// (DirectoryEntry, see directory_entry.h). Returns 1, 0 when there are
// no more, or a negative error code: -ENOTDIR if fd is not a directory.
#define sysreaddirectory(fd, entry) syscall2(SYS_READ_DIRECTORY,(fd),(void *)(entry))

// Set the position of fd to offset bytes from the start (whence
// SEEK_SET), the position now (SEEK_CUR) or the end (SEEK_END), see
// unistd.h. A directory: only to 0, to read it again. Returns the
// position, or a negative error code: sysseek(fd, 0, SEEK_END) is the
// size of a file.
#define sysseek(fd, offset, whence) syscall3(SYS_SEEK,(fd),(void *)(whence),(offset))

// Make path the current directory. Tasks started afterwards begin
// there too. Returns 0, or a negative error code: -ENOENT, -ENOTDIR...
#define syschangedirectory(path) syscall1(SYS_CHANGE_DIRECTORY,(int)(path))

// Copy the current directory, "VOLUME:DIRECTORY", into buffer (size
// bytes, PATH_SIZE from path.h is enough). Returns its length, or
// -ERANGE if buffer is too small.
#define sysgetcurrentdirectory(buffer, size) syscall3(SYS_GET_CURRENT_DIRECTORY,(int)(buffer),(void *)0,(size))

// Remove the file at path. Returns 0, or a negative error code:
// -ENOENT, -EISDIR for a directory, -EBUSY if it is open, -EACCES if it
// is read-only, -EROFS...
#define sysunlink(path) syscall1(SYS_UNLINK,(int)(path))

// Create the directory path, empty. Returns 0, or a negative error code:
// -EEXIST if something is there already, -ENOENT, -EINVAL for a name
// the file system can not hold, -ENOSPC...
#define sysmakedirectory(path) syscall1(SYS_MAKE_DIRECTORY,(int)(path))

// Remove the directory path, which must be empty. Returns 0, or a
// negative error code: -ENOTEMPTY, -ENOENT, -ENOTDIR for a file, -EBUSY
// if it is open or the root of a volume...
#define sysremovedirectory(path) syscall1(SYS_REMOVE_DIRECTORY,(int)(path))

// Rename or move the file or directory path to new_path, the whole new
// path with the name in it, on the same volume. Returns 0, or a negative
// error code: -ENOENT, -EEXIST if new_path is there already (also if it
// is a directory), -EXDEV if it is on another volume: copy it instead,
// -EBUSY if path is open, -EACCES if it is a read-only file, -EINVAL for
// a directory moved into itself...
#define sysrename(path, new_path) syscall2(SYS_RENAME,(int)(path),(void *)(new_path))

// Change the attributes in mask (FILE_READ_ONLY and FILE_HIDDEN, see
// directory_entry.h) of the file or directory at path to what they are in
// attributes, and leave the others. Returns 0, or a negative error code:
// -ENOENT, -EISDIR to make a directory read-only, -EROFS...
#define syssetattributes(path, attributes, mask) syscall3(SYS_SET_ATTRIBUTES,(int)(path),(void *)(attributes),(mask))

// Fill in entry (DirectoryEntry, see directory_entry.h) for the file or
// directory at path, without opening it: its size, date, attributes...
// name is as in path, and "" for the root of a volume. Returns 0, or a
// negative error code: -ENOENT, -ENOTDIR...
#define sysstat(path, entry) syscall2(SYS_STAT,(int)(path),(void *)(entry))

// Set when the file or directory at path was last changed, in seconds
// since 1970 as systime. Writing sets it to the time now, so do this
// after closing the file. FAT keeps even seconds. Returns 0, or a
// negative error code: -ENOENT, -EACCES if it is a read-only file,
// -EINVAL for a date the file system can not hold (FAT: before 1980)...
#define syssetmodified(path, modified) syscall2(SYS_SET_MODIFIED,(int)(path),(void *)(modified))

// The number of characters sysread can return from fd now, without
// waiting: 0 if no key has been pressed. For programs that do something
// while they look for keys. Returns -EBADF, or -EINVAL if fd is not the
// console.
#define sysinputwaiting(fd) syscall1(SYS_INPUT_WAITING,(fd))

// Milliseconds since boot, to measure how long something takes. In steps
// of a timer tick (6.7 ms), and starts again from 0 after 49 days
#define sysuptimemilliseconds() ((unsigned int)syscall0(SYS_UPTIME_MILLISECONDS))

// Load the device called name ("vga.device"), a driver, and start it. It is a
// file in DEVS:, so name is not a path. It stays until it is unloaded, also
// after this program has ended. Returns 0, or a negative error code:
// -ENOENT, -EINVAL if name is a path, -ENOEXEC if it is not a driver, or
// for another version of the kernel, -EEXIST if it is loaded already,
// -ENXIO if the hardware is not there, -ENOMEM, -EAGAIN if there are too
// many drivers...
#define sysloaddevice(name) syscall1(SYS_LOAD_DEVICE,(int)(name))

// Stop the device called name ("vga.device") and free all its memory.
// Returns 0, -ENXIO if it is not loaded, or -EBUSY if another driver
// depends on it: one that has overridden the console after it.
#define sysunloaddevice(name) syscall1(SYS_UNLOAD_DEVICE,(int)(name))

// Send a message to the device called name: what command and data (a
// pointer) are is up to its driver. Returns its answer, or -ENXIO if it is
// not loaded.
#define syscontroldevice(name, command, data) syscall3(SYS_CONTROL_DEVICE,(int)(name),(void *)(data),(command))

#endif
