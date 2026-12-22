#include <string.h>
#include <stdio.h>
#include "m68k.h"
#include "decode.h"
#include "movem.h"
#include "pushpop.h"

static inline void setUser(M68k *m68k) {
    m68k->registers.sr = m68k->registers.sr & (0xffff-SR_FLAGS_S);    
}

static inline void setSupervisor(M68k *m68k) {
    m68k->registers.sr = m68k->registers.sr | SR_FLAGS_S;    
}

static bool isSupervisor(M68k *m68k) {
    return (m68k->registers.sr & SR_FLAGS_S) != 0;
}

static char* writeAddress(char *target, uint32_t address) {
    sprintf(target, "%06X", address & 0xffffff);
    return target;
}

static void addDisassembly(Instruction *instruction, char *string, InstructionSymbol type) {
    strncpy(instruction->parts[instruction->count].part, string, DIS_INSTR_PART_LEN);
    instruction->parts[instruction->count].symbol = type;
    instruction->count++;
}

static void addPadding(Instruction *instruction) {
    int n = 0;
    for (int i = 0; i < instruction->count; i++) {
        n += strlen(instruction->parts[i].part);
    }   
    char s[100];
    sprintf(s, "%-*s", 7-n, "");
    addDisassembly(instruction, s, SYM_SYMBOL);
}

static void disassembleDreg(Instruction *instruction, uint16_t regNo) {
    char s[100];
    s[0] = 0;
    sprintf(s, "D%d", regNo);
    addDisassembly(instruction, s, SYM_REGISTER);
}

static void disassembleAreg(Instruction *instruction, uint16_t regNo) {
    char s[100];
    s[0] = 0;
    sprintf(s, "A%d", regNo);
    addDisassembly(instruction, s, SYM_REGISTER);
}

static void disassembleSize(DecodedInstruction *di, Instruction *instruction) {
    switch (di->size) {
        case IS_BYTE:
            addDisassembly(instruction, ".B", SYM_MNEMONIC);
            break;
        case IS_LONG:
            addDisassembly(instruction, ".L", SYM_MNEMONIC);
            break;
        case IS_WORD:
            addDisassembly(instruction, ".W", SYM_MNEMONIC);
            break;
    }
}

static void disassembleEa(Instruction *instruction, EffectiveAddress *ea, InstructionSize size) {
    char s[100];
    s[0] = 0;
    if (ea->mode == AM_DREG) {
        disassembleDreg(instruction, ea->xn);
    } else if (ea->mode == AM_AREG) {
        disassembleAreg(instruction, ea->xn);
    } else if (ea->mode == AM_ADDRESS) {
        sprintf(s, "(A%d)", ea->xn);
        addDisassembly(instruction, s, SYM_REGISTER);
    } else if (ea->mode == AM_ADDR_DISP) {
        sprintf(s, "%d", ea->displacement);
        addDisassembly(instruction, s, SYM_CONSTANT);        
        sprintf(s, "(A%d)", ea->xn);
        addDisassembly(instruction, s, SYM_REGISTER);
    } else if (ea->mode == AM_ADDR_INDEX) {
        sprintf(s, "%d", ea->displacement);
        addDisassembly(instruction, s, SYM_CONSTANT);
        char sizeChar = ea->longRegDisp ? 'L' : 'W';
        char regChar = ea->addrRegDisp ? 'A' : 'D';
        sprintf(s, "(A%d,%c%d.%c)", ea->xn, regChar, ea->dispReg, sizeChar);
        addDisassembly(instruction, s, SYM_REGISTER);
    } else if (ea->mode == AM_ADDRESS_POST_INC) {
        sprintf(s, "(A%d)+", ea->xn);
        addDisassembly(instruction, s, SYM_REGISTER);
    } else if (ea->mode == AM_ADDRESS_PRE_DEC) {
        sprintf(s, "-(A%d)", ea->xn);
        addDisassembly(instruction, s, SYM_REGISTER);
    } else if (ea->mode == AM_EXT) {
        if (ea->xn == AM_EXT_IMMEDIATE) {
            addDisassembly(instruction, "#", SYM_SYMBOL);            
            if (size == IS_BYTE) {
                sprintf(s, "$%X", (uint8_t)ea->immediate);
            } else if (size == IS_WORD) {
                sprintf(s, "$%X", (uint16_t)ea->immediate);
            } else if (size == IS_LONG) {
                sprintf(s, "$%X", ea->immediate);
            }
            addDisassembly(instruction, s, SYM_CONSTANT);            
        } else if (ea->xn == AM_EXT_ABS_LONG) {
            sprintf(s, "$%X", ea->address);
            addDisassembly(instruction, s, SYM_CONSTANT);      
        } else if (ea->xn == AM_EXT_ABS_SHORT) {
            sprintf(s, "$%X", ea->address);
            addDisassembly(instruction, s, SYM_CONSTANT);      
            addDisassembly(instruction, ".W", SYM_SYMBOL);
        } else if (ea->xn == AM_EXT_PC_DISP) {
            sprintf(s, "$%X", ea->address);
            addDisassembly(instruction, s, SYM_CONSTANT);
            addDisassembly(instruction, "(PC)", SYM_REGISTER);
        } else if (ea->xn == AM_EXT_PC_INDEX) {
            sprintf(s, "$%X", ea->address);
            addDisassembly(instruction, s, SYM_CONSTANT);
            char sizeChar = ea->longRegDisp ? 'L' : 'W';
            char regChar = ea->addrRegDisp ? 'A' : 'D';
            sprintf(s, "(PC,%c%d.%c)", regChar, ea->dispReg, sizeChar);
            addDisassembly(instruction, s, SYM_REGISTER);
        }
    } else {
        sprintf(s, "{MODE=%x Xn=%x}", ea->mode, ea->xn);
        addDisassembly(instruction, s, SYM_UNKNOWN);
    }
}

static void disassembleLea(DecodedInstruction *di, Instruction *instruction) {
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->src, di->size);
    addDisassembly(instruction, ",", SYM_SYMBOL);
    disassembleEa(instruction, &di->dst, di->size);
}

static void disassembleSingle(DecodedInstruction *di, Instruction *instruction, EffectiveAddress *ea) {
    disassembleSize(di, instruction);
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, ea, di->size);
}
            
static void disassembleMoveToSr(DecodedInstruction *di, Instruction *instruction) {
    addDisassembly(instruction, ".W", SYM_MNEMONIC);
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->src, di->size);
    addDisassembly(instruction, ",", SYM_SYMBOL);
    addDisassembly(instruction, "SR", SYM_REGISTER);
}

static void disassembleToCcr(DecodedInstruction *di, Instruction *instruction) {
    addDisassembly(instruction, ".B", SYM_MNEMONIC);
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->src, di->size);
    addDisassembly(instruction, ",", SYM_SYMBOL);
    addDisassembly(instruction, "CCR", SYM_REGISTER);
}

static void disassembleMoveFromSr(DecodedInstruction *di, Instruction *instruction) {
    addDisassembly(instruction, ".W", SYM_MNEMONIC);
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    addDisassembly(instruction, "SR", SYM_REGISTER);
    addDisassembly(instruction, ",", SYM_SYMBOL);
    disassembleEa(instruction, &di->dst, di->size);
}

static void disassembleMoveUsp(DecodedInstruction *di, Instruction *instruction) {
    addDisassembly(instruction, ".L", SYM_MNEMONIC);
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    if (di->opcode & 0x0008) {      // MOVE USP,An
        addDisassembly(instruction, "USP", SYM_REGISTER);
        addDisassembly(instruction, ",", SYM_SYMBOL);
        disassembleEa(instruction, &di->dst, di->size);
    } else {                        // MOVE An,USP
        disassembleEa(instruction, &di->src, di->size);
        addDisassembly(instruction, ",", SYM_SYMBOL);
        addDisassembly(instruction, "USP", SYM_REGISTER);
    }
}

static void disassembleTrap(DecodedInstruction *di, Instruction *instruction) {
    char s[100];
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    addDisassembly(instruction, "#", SYM_SYMBOL);
    sprintf(s, "%d", di->src.immediate);
    addDisassembly(instruction, s, SYM_CONSTANT);
}

static void disassembleMove(DecodedInstruction *di, Instruction *instruction) {
    disassembleSize(di, instruction);
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->src, di->size);
    addDisassembly(instruction, ",", SYM_SYMBOL);
    disassembleEa(instruction, &di->dst, di->size);
}

static void disassembleBit(DecodedInstruction *di, Instruction *instruction) {
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->src, di->size);
    addDisassembly(instruction, ",", SYM_SYMBOL);
    disassembleEa(instruction, &di->dst, di->size);
}
typedef void (*RegisterDisassemblyFunc)(Instruction *instruction, uint16_t regNo);

typedef struct {
    int16_t first;
    int16_t last;
    uint16_t count;
    RegisterDisassemblyFunc disFunc;
    Instruction *instruction;
} RegisterListState;

static void updateRegisterList(RegisterListState *state, int regNo, uint16_t value) {
    if (value) {
        if (state->first < 0) {
            state->first = regNo;
        }
        state->last = regNo;
    } else {
        if (state->first >= 0) {
            if (state->count > 0) {
                addDisassembly(state->instruction, "/", SYM_SYMBOL);
            }
            state->count++;
            if (state->last > state->first) {
                state->disFunc(state->instruction, state->first);
                addDisassembly(state->instruction, "-", SYM_SYMBOL);
                state->disFunc(state->instruction, state->last);
            } else {
                state->disFunc(state->instruction, state->first);
            }
        }
        state->last = -1;
        state->first = -1;
    }
}

static void disassembleRegisterList(Instruction *instruction, EffectiveAddress *ea, bool isReversed) {
    RegisterListState state;
    state.count = 0;
    state.first = -1;
    state.last = -1;
    state.disFunc = disassembleDreg;
    state.instruction = instruction;

    for (int i = 0; i < 8; i++) {
        int n = i;
        if (isReversed) {        
            n = 15-i;
        }
        updateRegisterList(&state, i, ea->xn & (1 << n));
    }
    updateRegisterList(&state, 8, 0);
    state.disFunc = disassembleAreg;
    for (int i = 0; i < 8; i++) {
        int n = i+8;
        if (isReversed) {
            n = 7-i;
        }
        updateRegisterList(&state, i, ea->xn & (1 << n));
    }
    updateRegisterList(&state, 8, 0);
}

static void disassembleMovem(DecodedInstruction *di, Instruction *instruction) {
    switch (di->size) {
        case IS_LONG:
            addDisassembly(instruction, ".L", SYM_MNEMONIC);
            break;
        case IS_WORD:
            addDisassembly(instruction, ".W", SYM_MNEMONIC);
            break;
        default:
            break;
    }
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    if (isMovemToRegister(di->opcode)) {
        disassembleEa(instruction, &di->src, di->size);
        addDisassembly(instruction, ",", SYM_SYMBOL);
        disassembleRegisterList(instruction, &di->dst, false);
    } else {
        disassembleRegisterList(instruction, &di->src, di->dst.mode == AM_ADDRESS_PRE_DEC);
        addDisassembly(instruction, ",", SYM_SYMBOL);
        disassembleEa(instruction, &di->dst, di->size);
    }
}

static void disassembleBranch(DecodedInstruction *di, uint32_t pc, Instruction *instruction) {
    if (di->size == IS_BYTE) {
        addDisassembly(instruction, ".S", SYM_MNEMONIC);
    }
    addPadding(instruction);
    char s[100];
    sprintf(s, " $%06X", pc + (int32_t)di->displacement);
    addDisassembly(instruction, s, SYM_CONSTANT);
}

static void disassembleDbcc(DecodedInstruction *di, uint32_t pc, Instruction *instruction) {
    addPadding(instruction);
    char s[100];    
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->src, di->size);

    addDisassembly(instruction, ",", SYM_SYMBOL);
    sprintf(s, "$%06X", pc + (int32_t)di->displacement);
    addDisassembly(instruction, s, SYM_CONSTANT);
}

static void disassembleJump(DecodedInstruction *di, uint32_t pc, Instruction *instruction) {
    addPadding(instruction);
    addDisassembly(instruction, " ", SYM_SYMBOL);
    disassembleEa(instruction, &di->dst, di->size);
}

static void disassemble(M68k *cpu, M68kRegisters *regs, char *address, Instruction *instruction) {
    DecodedInstruction di;
    memset(&di, 0, sizeof(DecodedInstruction));
    writeAddress(address, regs->pc);
    ExecFunc dummyExec;
    uint16_t opcode = cpu->rwFunc.rw(cpu->readWriteUserdata, regs->pc);
    decode(&di, regs, &cpu->rwFunc, cpu->readWriteUserdata);
    instruction->count = 0;
    char s[100];
    if (di.family == IF_UNKNOWN) {
        addDisassembly(instruction, di.mnemonic, SYM_UNKNOWN);
    } else {
        addDisassembly(instruction, di.mnemonic, SYM_MNEMONIC);
    }
    switch (di.family) {
        case IF_MOVE:
            disassembleMove(&di, instruction);
            break;
        case IF_MOVEM:
            disassembleMovem(&di, instruction);
            break;
        case IF_MOVE_TO_SR:
            disassembleMoveToSr(&di, instruction);
            break;
        case IF_TO_CCR:
            disassembleToCcr(&di, instruction);
            break;
        case IF_MOVE_USP:
            disassembleMoveUsp(&di, instruction);
            break;
        case IF_TRAP:
            disassembleTrap(&di, instruction);
            break;
        case IF_MOVE_FROM_SR:
            disassembleMoveFromSr(&di, instruction);
            break;
        case IF_LEA:
            disassembleLea(&di,instruction);
            break;
        case IF_SINGLE_SRC:
            disassembleSingle(&di, instruction, &di.src);
            break;
        case IF_SINGLE_DEST:
            disassembleSingle(&di, instruction, &di.dst);
            break;
        case IF_BRANCH:
            disassembleBranch(&di, regs->pc, instruction);
            break;
        case IF_DBCC:
            disassembleDbcc(&di, regs->pc, instruction);
            break;
        case IF_JUMP:
            disassembleJump(&di, regs->pc, instruction);
            break;
        case IF_BIT:
            disassembleBit(&di, instruction);
            break;
        case IF_UNKNOWN: {
            char s[100];
            sprintf(s, " $%04x", opcode);
            addDisassembly(instruction, s, SYM_UNKNOWN);
            break;
        }
        default:
            break;
    }
}

static int getDisassembly(void *userdata, Disassembly *disassembly, int maxLines, int *currentLine) {
    M68k *cpu = (M68k *)userdata;

    M68kRegisters regs = cpu->registers;
    DisassemblyCache *cache = cpu->disassemblyCache;
    int firstLine = -1;
    *currentLine = -1;
    uint32_t lastDisassemblyAddress = 0;
    for (int i = 0; i < DISASSEMBLY_CACHE_SIZE; i++) {
        lastDisassemblyAddress = cache[i].address;
        if (cache[i].address == cpu->firstDisassemblyAddress) {
            firstLine = i;
        }
        if (cache[i].address == regs.pc) {
            *currentLine = i;
        }
    }    
    if ((firstLine >= 0) && (*currentLine >= 0)) {
        const int pad = 2;
        if ((*currentLine-firstLine) >= (maxLines-pad)) {
            int n = maxLines-pad-(*currentLine-firstLine);
            if (n < 1) {
                n = 1;
            }
            firstLine += n;
            //printf("Change first line %02d=$%04x\n", firstLine, cache[firstLine].address);
            cpu->firstDisassemblyAddress = cache[firstLine].address;
            *currentLine -= n;
        }
        regs.pc = cpu->firstDisassemblyAddress;
    } else {
        // Default, just reset everything
        firstLine = 0;  
        *currentLine = 0;              
        cpu->firstDisassemblyAddress = regs.pc;
    }
    // Just disassemble everything again because of self modifying code
    for (int i = 0; i < DISASSEMBLY_CACHE_SIZE; i++) {
        cache[i].address = regs.pc;
        disassemble(cpu, &regs, cache[i].disassembly.address, &cache[i].disassembly.instruction);
    }

    //printf("First line %d, Current Line %d, First Address %06x\n", firstLine, *currentLine, cache[0].address);
    for (int i = 0; i < maxLines; i++) {
        memcpy(&disassembly[i], &cache[i + firstLine].disassembly, sizeof(Disassembly));
    }
    return maxLines;
}

static void writeU32(char *dest, uint32_t value) {
    sprintf(dest, "$%08X", value);
}

static char srFlags[] = "TTSM0III000XNZVC";

static void writeSR(char *dest, M68k *cpu) {
    uint16_t sr = cpu->registers.sr;
    int n = 0;
    for (int i = 0; i < 16; i++) {
        if (sr & 0x8000) {
            dest[n] = srFlags[i];
        } else {
            dest[n] = '.';
        }
        if (i == 7) {
            n++;
            dest[n] = ' ';
        }
        n++;
        sr = sr << 1;
    }
    dest[17] = 0;
}

static inline uint32_t *getSP(M68k *cpu) {
    return isSupervisor(cpu) ? &cpu->registers.ssp : &cpu->registers.usp;
}

static int getCpuState(void *userdata, CpuState *gpRegisters, int maxLines, CpuState *statusRegister) {
    M68k *cpu = (M68k *)userdata;

    int actualLines = 0;
    for (int i = 0; i < 8; i++) {
        if (actualLines < maxLines) {
            gpRegisters[i].label[0] = 'D';
            gpRegisters[i].label[1] = 48+i;
            gpRegisters[i].label[2] = 0;
            writeU32(gpRegisters[i].value, cpu->registers.d[i]);
            actualLines++;
        }
    }
    for (int i = 0; i < 7; i++) {
        if (actualLines < maxLines) {
            gpRegisters[i+8].label[0] = 'A';
            gpRegisters[i+8].label[1] = 48+i;
            gpRegisters[i+8].label[2] = 0;
            writeU32(gpRegisters[i+8].value, cpu->registers.a[i]);
            actualLines++;
        }
    }
    if (actualLines < maxLines) {
        gpRegisters[15].label[0] = 'S';
        gpRegisters[15].label[1] = 'P';
        gpRegisters[15].label[2] = 0;
        writeU32(gpRegisters[15].value, cpu->registers.a[7]);
        actualLines++;
    }
    if (actualLines < maxLines) {
        statusRegister->label[0] = 'S';
        statusRegister->label[1] = 'R';
        statusRegister->label[2] = 0;
        writeSR(statusRegister->value, cpu);
    }
    return actualLines;
}

/*
 * Memory access wrappers. Instructions access memory through these,
 * so that a word/long access to an odd address is detected in one
 * place. The address error is only recorded here: the instruction
 * runs to completion, then m68kClock raises the exception. As on a
 * real 68000 the misaligned access is not performed, and neither is
 * any later access of the same instruction (reads return 0).
 *
 * Accesses made while not executing (e.g. the disassembler) are passed
 * through unchecked.
 */
static void recordAddressError(M68k *cpu, uint32_t address, bool read) {
    if (!cpu->fault.pending) {
        cpu->fault.pending = true;
        cpu->fault.address = address;
        cpu->fault.read = read;
    }
}

static uint8_t checkedReadByte(void *userdata, uint32_t address) {
    M68k *cpu = (M68k *)userdata;
    if (cpu->executing && cpu->fault.pending) {
        return 0;
    }
    return cpu->busRwFunc.rb(cpu->busUserdata, address);
}

static uint16_t checkedReadWord(void *userdata, uint32_t address) {
    M68k *cpu = (M68k *)userdata;
    if (cpu->executing) {
        if (address & 1) {
            recordAddressError(cpu, address, true);
        }
        if (cpu->fault.pending) {
            return 0;
        }
    }
    return cpu->busRwFunc.rw(cpu->busUserdata, address);
}

static void checkedWriteByte(void *userdata, uint32_t address, uint8_t byte) {
    M68k *cpu = (M68k *)userdata;
    if (cpu->executing && cpu->fault.pending) {
        return;
    }
    cpu->busRwFunc.wb(cpu->busUserdata, address, byte);
}

static void checkedWriteWord(void *userdata, uint32_t address, uint16_t word) {
    M68k *cpu = (M68k *)userdata;
    if (cpu->executing) {
        if (address & 1) {
            recordAddressError(cpu, address, false);
        }
        if (cpu->fault.pending) {
            return;
        }
    }
    cpu->busRwFunc.ww(cpu->busUserdata, address, word);
}

static uint16_t readWord(M68k *m68k, uint32_t address) {
    return m68k->rwFunc.rw(m68k->readWriteUserdata, address);
}

static uint32_t readLong(M68k *m68k, uint32_t address) {
    return (((uint32_t)readWord(m68k, address)) << 16) | (uint32_t)readWord(m68k, address + 2);
}

static void postReset(M68k *m68k) {
    m68k->registers.ssp = readLong(m68k, 0);
    m68k->registers.a[7] = m68k->registers.ssp;
    m68k->registers.pc = readLong(m68k, 4);
    setSupervisor(m68k);
}

// Exception vector numbers
#define VECTOR_AUTOVECTOR_BASE 24   // Level 1-7 interrupt autovectors are 25-31

// Special status word in the group 0 exception frame
#define SSW_READ               0x0010   // R/W: 1 = read, 0 = write
#define SSW_NOT_INSTRUCTION    0x0008   // I/N: 0 = instruction fetch, 1 = other access
#define SSW_FC_SUPERVISOR      0x0004   // Function code FC2: supervisor access
#define SSW_FC_PROGRAM         0x0002   // Function code FC1-FC0: 2 = program, 1 = data
#define SSW_FC_DATA            0x0001

// Enter supervisor mode for exception processing (switching a7 to the
// supervisor stack). Returns the SR from before the exception.
static uint16_t enterException(M68k *cpu) {
    M68kRegisters *regs = &cpu->registers;

    uint16_t oldSr = regs->sr;
    if (!isSupervisor(cpu)) {
        regs->usp = regs->a[7];
        setSupervisor(cpu);
        regs->a[7] = regs->ssp;
    }
    return oldSr;
}

// Continue at the address in the exception vector
static void jumpToVector(M68k *cpu, uint8_t vector) {
    // 68000: vectors at address 0. A 68010+ would add the VBR here.
    cpu->registers.pc = align24(readLong(cpu, vector * 4));
}

/*
 * Start processing of a group 1/2 exception or an interrupt, with the
 * 6-byte frame:
 *
 *   SP+0  SR
 *   SP+2  PC (long)
 *
 * pcToPush is the return address in the frame. It depends on the
 * exception: the next instruction for interrupts and traps, the
 * faulting instruction for e.g. illegal instruction.
 */
static void raiseException(M68k *cpu, uint8_t vector, uint32_t pcToPush) {
    uint16_t oldSr = enterException(cpu);

    push(cpu, pcToPush & 0xffff);
    push(cpu, (pcToPush >> 16) & 0xffff);
    push(cpu, oldSr);

    jumpToVector(cpu, vector);
}

/*
 * Start processing of a group 0 exception (address error, bus error),
 * with the 14-byte frame:
 *
 *   SP+0  Special status word: R/W, I/N and function code
 *   SP+2  Access address (long)
 *   SP+6  Instruction register (opcode of the faulting instruction)
 *   SP+8  SR
 *   SP+10 PC (long)
 *
 * The function code is derived from the mode at the time of the access
 * and whether it was an instruction fetch (program) or data access.
 * On a real 68000 the pushed PC is only approximate (2-10 bytes past
 * the start of the faulting instruction), so handlers can not rely on
 * it for restarting the instruction.
 */
static void raiseGroup0Exception(M68k *cpu, uint8_t vector, uint32_t accessAddress, bool read,
    bool instructionFetch, uint16_t instructionRegister, uint32_t pcToPush) {
    uint16_t ssw = 0;
    if (isSupervisor(cpu)) {
        ssw |= SSW_FC_SUPERVISOR;
    }
    ssw |= instructionFetch ? SSW_FC_PROGRAM : (SSW_FC_DATA | SSW_NOT_INSTRUCTION);
    if (read) {
        ssw |= SSW_READ;
    }

    uint16_t oldSr = enterException(cpu);

    push(cpu, pcToPush & 0xffff);
    push(cpu, (pcToPush >> 16) & 0xffff);
    push(cpu, oldSr);
    push(cpu, instructionRegister);
    push(cpu, accessAddress & 0xffff);
    push(cpu, (accessAddress >> 16) & 0xffff);
    push(cpu, ssw);

    jumpToVector(cpu, vector);
}

static void showRegisters(M68kRegisters *registers) {
    printf("SR = %04x\n", registers->sr);
    for (int i = 0; i < 8; i++) {
        printf("D%d = %08x    A%d = %08x\n", i, registers->d[i], i, registers->a[i]);
    }
}

/*
 * Raise an address error. An address error while pushing its own frame
 * (odd supervisor stack pointer) is a double fault: a real 68000 halts.
 * Returns the cycles, or -1 if the CPU halted.
 */
static int raiseAddressError(M68k *cpu, uint32_t address, bool read, bool instructionFetch,
    uint16_t instructionRegister, uint32_t pcToPush) {
    cpu->fault.pending = false;
    raiseGroup0Exception(cpu, VECTOR_ADDRESS_ERROR, address, read, instructionFetch, instructionRegister, pcToPush);
    if (cpu->fault.pending) {
        cpu->cpu.crashed = true;
        printf("### CPU halted: double bus fault (address error at $%08x during exception processing)\n",
            cpu->fault.address);
        showRegisters(&cpu->registers);
        return -1;
    }
    return 50;
}

// An address error while pushing the frame of a group 1/2 exception or an
// interrupt (odd supervisor stack pointer) starts address error processing
static int checkExceptionFault(M68k *cpu, int cycles, uint16_t instructionRegister) {
    if (cpu->fault.pending) {
        return raiseAddressError(cpu, cpu->fault.address, cpu->fault.read, false, instructionRegister,
            cpu->registers.pc);
    }
    return cycles;
}

static int handleInterrupt(M68k *cpu, uint8_t level) {
    M68kRegisters *regs = &cpu->registers;

    raiseException(cpu, VECTOR_AUTOVECTOR_BASE + level, regs->pc);
    regs->sr &= ~0x0700;        // Clear interrupt level
    regs->sr |= level << 8;     // Set current level
    return checkExceptionFault(cpu, 44, cpu->lastOpcode);
}

/*
 * Raise the group 1/2 exception requested by an instruction. Returns the
 * cycles of the exception processing (the 4 cycles of the opcode fetch
 * are already counted), or -1 if the CPU halted.
 */
static int handleException(M68k *cpu, DecodedInstruction *di, uint32_t instructionPc) {
    int cycles;
    switch (di->exception) {
        case VECTOR_ILLEGAL_INSTRUCTION:
        case VECTOR_PRIVILEGE_VIOLATION:
        case VECTOR_LINE_A_EMULATOR:
        case VECTOR_LINE_F_EMULATOR:
            raiseException(cpu, di->exception, instructionPc);      // The faulting instruction
            cycles = 30;
            break;
        case VECTOR_ZERO_DIVIDE:
            raiseException(cpu, di->exception, cpu->registers.pc);  // The next instruction
            cycles = 34;
            break;
        default:
            // TRAP #n: 34 cycles including the instruction fetch
            raiseException(cpu, di->exception, cpu->registers.pc);  // The next instruction
            cycles = 30;
            break;
    }
    return checkExceptionFault(cpu, cycles, di->opcode);
}

// Execute one instruction, or start processing of an interrupt or exception
static int step(M68k *cpu) {
    DecodedInstruction di;
    di.exception = NO_EXCEPTION;

    uint8_t level = cpu->ilf(cpu->ilfUserdata);
    uint8_t threshold = (cpu->registers.sr >> 8) & 7;
    if ((level > cpu->interruptLevel) & (level > threshold)) {
        return handleInterrupt(cpu, level);
    }

    uint32_t savedPc = cpu->registers.pc;
    if (savedPc & 1) {
        // Instruction fetch from an odd address, e.g. after a jump
        return raiseAddressError(cpu, savedPc, true, true, cpu->lastOpcode, savedPc);
    }

    int cycles = decode(&di, &cpu->registers, &cpu->rwFunc, cpu->readWriteUserdata);
    if (cycles <= 0) {
        cpu->cpu.crashed = true;
        printf("### CPU crash at decode step (opcode $%04x, PC=$%08x)\n", di.opcode, savedPc);
        showRegisters(&cpu->registers);
        return - 1;
    }
    int execCycles = -1;
    if (di.execFunc != NULL) {
        execCycles = di.execFunc(&di, &cpu->registers, &cpu->rwFunc, cpu->readWriteUserdata);
    }
    if (execCycles < 0) {
        cpu->cpu.crashed = true;
        printf("### CPU crash at execution step (opcode $%04x, PC=$%08x)\n", di.opcode, savedPc);
        showRegisters(&cpu->registers);
        return -1;
    }
    cpu->lastOpcode = di.opcode;
    cycles += execCycles;

    int exceptionCycles = 0;
    if (cpu->fault.pending) {
        // The instruction made a word/long access to an odd address
        exceptionCycles = raiseAddressError(cpu, cpu->fault.address, cpu->fault.read, false, di.opcode,
            cpu->registers.pc);
    } else if (di.exception != NO_EXCEPTION) {
        exceptionCycles = handleException(cpu, &di, savedPc);
    }
    if (exceptionCycles < 0) {
        return -1;
    }
    return cycles + exceptionCycles;
}

int m68kClock(void *userdata) {
    M68k *cpu = (M68k *)userdata;
    if (cpu->cpu.crashed) {
        return -1;
    }
    if (cpu->resetState) {
        postReset(cpu);
        cpu->resetState = false;
        return 0;
    }
    cpu->executing = true;
    int cycles = step(cpu);
    cpu->executing = false;
    return cycles;
}

void m68kInit(M68k *m68k, RwFunc rwFunc, void *readWriteUserdata, InterruptLevelFunc ilf, void *ilfUserdata) {
    memset(m68k, 0, sizeof(M68k));
    m68k->cpu.cpuStateFunc = getCpuState;
    m68k->cpu.disassemblyFunc = getDisassembly;
    m68k->cpu.probeUserdata = m68k;
    m68k->busRwFunc = rwFunc;
    m68k->busUserdata = readWriteUserdata;
    m68k->rwFunc.rb = checkedReadByte;
    m68k->rwFunc.rw = checkedReadWord;
    m68k->rwFunc.wb = checkedWriteByte;
    m68k->rwFunc.ww = checkedWriteWord;
    m68k->readWriteUserdata = m68k;
    m68k->ilf = ilf;
    m68k->ilfUserdata = ilfUserdata;
}

void m68kReset(void *userdata) {
    M68k *m68k = (M68k*)userdata;
    m68k->cpu.crashed = false;
    m68k->resetState = true;
    m68k->registers.pc = 0;
    m68k->interruptLevel = 0;
}