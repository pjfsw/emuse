#ifndef _ARGUMENTS_H
#define _ARGUMENTS_H

// The arguments the program was started with: the rest of the command
// line after its name, such as "notes.txt". "" if there are none. Set by
// crt0 before main is called.
extern const char *program_arguments;
extern int program_arguments_length;

#endif
