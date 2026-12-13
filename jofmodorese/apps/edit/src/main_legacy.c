// Startup for the legacy shell (legacy/EDIT.EXE): it calls the program with
// a process startup block in a1, which holds the arguments.

#include "arch.h"

typedef struct {
    char arg[128];
    void *env;
} Psb;

int editMain(char *inputFile);

int main(REG("a1") Psb *psb) {
    return editMain(psb->arg);
}
