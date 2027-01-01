#include "console.h"
#include "memory.h"
#include "strutils.h"
#include "string.h"
#include <stdint.h>
#include "dos.h"

#define KEY_UP          0x101
#define KEY_DOWN        0x102
#define KEY_RIGHT       0x103
#define KEY_LEFT        0x104
#define KEY_HOME        0x105
#define KEY_END         0x106
#define KEY_DELETE      0x107
#define KEY_BACKSPACE   0x108

#define MAX_LINE_LENGTH 256
#define MAX_LINES 999

#define KEY_SAVE        15      // Ctrl-O, "write out" as in nano. Not Ctrl-S: terminals may take it as XOFF
#define STATUS_WIDTH    16      // The line and column at the right of the status line

typedef struct {
    char text[MAX_LINES][MAX_LINE_LENGTH];    
    int16_t freeSlots[MAX_LINES];
    int16_t index[MAX_LINES];
    int freeCount;
    char dummy[MAX_LINE_LENGTH];
    int count; 
    // Actual row in buffer at top of screen (0-based)
    int top;
    // Cursor row relative to screen top (0-based)
    int row;
    // Actual position at the left of screen for current line (0-based) 
    int left;
    // Cursor column relative to screen left (0-based)
    int col;
    int width;
    int height;
    int linesHeight;
    // The file being edited, "" if none was given
    char *fileName;
} Data;

static Data global_data;
static char tmps[MAX_LINE_LENGTH];

static char *getLineAt(Data *data, int i) {
    int16_t idx = data->index[i];
    if ((idx >= 0) && (idx < MAX_LINES)) {
        return data->text[idx];
    } else {
        return data->dummy;
    }
}

static char *getCurrentLine(Data *data) {
    return getLineAt(data, data->top + data->row);
}

static int getLineLength(Data *data, int i) {
    return stringLen(getLineAt(data, i));
}

static int getCurrentLength(Data *data) {
    return getLineLength(data, data->top + data->row);
}

static void freeSlot(Data *data, int16_t slot) {
    data->text[slot][0] = 0;
    data->freeSlots[data->freeCount++] = slot;    
}

static int16_t allocSlot(Data *data) {
    if (data->freeCount == 0) {
        return -1;
    }
    data->freeCount--;
    return data->freeSlots[data->freeCount];
}

// Return slot index or -1 if full
static int16_t addToSlot(Data *data, char *text) {
    int16_t idx = allocSlot(data);
    if (idx < 0) {
        return -1;
    }
    char *targetLine = data->text[idx];
    stringCopy(targetLine, text);
    return idx;
}

static void insertLineAtPos(Data *data, int pos, char *text) {    
    if (data->count >= MAX_LINES) {
        return;
    }
    int16_t idx = addToSlot(data, text);    
    if (idx < 0) {
        return;
    }
    for (int i = data->count; i > pos; i--) {
        data->index[i] = data->index[i - 1];          
    }
    data->index[pos] = idx;
    data->count++;
}

static void appendLine(Data *data,  char *text) {    
    insertLineAtPos(data, data->count, text);
}

static void insertLine(Data *data, char *text) {
    insertLineAtPos(data, data->row+data->top, text);
}

char fileBuf[512];
static int readContext(Data *data, DosCtx *ctx) {
    uint32_t linePos = 0;

    for (;;) {
        int32_t read = dosReadFile(ctx, fileBuf, sizeof(fileBuf));

        if (read < 0) {
            return read;
        }
        if (read == 0) {
            break;
        }

        for (int32_t i = 0; i < read; i++) {
            char c = fileBuf[i];

            if (c == '\n') {
                tmps[linePos] = '\0';
                appendLine(data, tmps);
                linePos = 0;
                continue;
            }

            if (c == '\r') {
                continue;
            }
            if (c == '\t') {
               c = ' ';
            }
            if ((unsigned char)c >= 0x80) {
                c = '?';
            }

            tmps[linePos++] = c;

            if (linePos == MAX_LINE_LENGTH - 1) {
                tmps[linePos] = '\0';
                appendLine(data, tmps);
                linePos = 0;
            }
        }
    }

    // Append final unterminated line.
    if (linePos > 0) {
        tmps[linePos] = '\0';
        appendLine(data, tmps);
    }
    return 1;
}

// Returns 0 or more, also for a file that does not exist: a new one. Or a
// negative error code: then what was read must not be saved over the file
static int readFile(Data *data, char *input_file) {
    DosCtx ctx;

    int32_t opened = dosCreateCtx(&ctx, input_file);
    if (opened == DOS_ERROR_NOT_FOUND) {
        return 0;
    }
    if (opened < 0) {
        return opened;
    }
    int result = readContext(data, &ctx);
    dosCloseFile(&ctx);
    return result;
}

// Returns 0, or the negative error code from readFile
static int dataInit(Data *data, char *input_file) {
    memclr(data, sizeof(Data));
    for (int i = 0; i < MAX_LINES; i++) {
        data->index[i] = -1;
        data->freeSlots[i] = i;
    }
    data->freeCount = MAX_LINES;
    if (strlen(input_file) > 0) {
        int result = readFile(data, input_file);
        if (result < 0) {
            return result;
        }
    } else {
        appendLine(data, "Type some text!");
    }
    if (data->count == 0) {
        appendLine(data, "");   // A new or empty file: one empty line to type in
    }
    return 0;
}

static int getChar() {
    int key;
    do {
        key = congetc();        
    } while (key == CONEOF);
    return key;
}

static int readKey() {
    int c = getChar();
    
    if (c == 27) {
        c = getChar();
        if (c == '[') {
            c = getChar();

            switch (c) {
                case 'A': return KEY_UP;
                case 'B': return KEY_DOWN;
                case 'C': return KEY_RIGHT;
                case 'D': return KEY_LEFT;
                case 'F': return KEY_END;
                case 'H': return KEY_HOME;
                case '1':
                    if (getChar() == '~')
                        return KEY_HOME;
                case '3':
                    if (getChar() == '~')
                        return KEY_DELETE;
                    break;
            }
        }
        if (c == 'O') {
            c = getChar();
            switch (c) {
                case 'F':
                    return KEY_END;
            }
        }
    }
    if ((c == 8) || (c == 127)) {
        return KEY_BACKSPACE;
    }
    return c;
}

static void putUInt(unsigned int n)
{
    char buf[6];   
    int i = 0;

    do {
        buf[i++] = '0' + (n % 10);
        n /= 10;
    } while (n);

    while (i) {
        conputc(buf[--i]);
    }
}

static void putNumberPad(int n, int pad)
{
    int digits = 1;

    if (n >= 10) {
        digits++;
    }
    if (n >= 100) {
        digits++;
    }

    putUInt(n);

    while (digits++ < 3) {
        conputc(' ');
    }
}

static void updateStatusLineAndSetCursor(Data *data) {
    concrsoff();
    conreverse();
    consetcrs(data->height,data->width-16);
    conputc('L');
    putNumberPad(data->row+data->top+1, 3);
    conputc('C');    
    putNumberPad(data->col+data->left+1, 3);
    connormal();
    consetcrs(data->row+1, data->col+1);
    concrson();
}

// Show text at the left of the status line, after the file name was there.
// The cursor goes back to where it was with updateStatusLineAndSetCursor
static void showStatus(Data *data, const char *text) {
    concrsoff();
    conreverse();
    consetcrs(data->height, 1);
    int length = 0;
    for (; (text[length] != '\0') && (length < data->width - STATUS_WIDTH - 1); length++) {
        conputc(text[length]);
    }
    for (; length < data->width - STATUS_WIDTH - 1; length++) {
        conputc(' ');
    }
    connormal();
}

/*
 * Write all lines to the file, a newline after each, through fileBuf so
 * the card gets whole sectors. Returns the number of bytes written, or
 * a negative error code (DOS_ERROR_NO_SPACE: the disk is full)
 */
static int32_t saveFile(Data *data) {
    DosCtx ctx;
    int32_t result = dosOpenWrite(&ctx, data->fileName);
    if (result < 0) {
        return result;
    }
    int32_t total = 0;
    uint32_t used = 0;
    for (int i = 0; (i < data->count) && (result >= 0); i++) {
        const char *line = getLineAt(data, i);
        int j = 0;
        while (result >= 0) {
            fileBuf[used++] = (line[j] != '\0') ? line[j] : '\n';
            if (used == sizeof(fileBuf)) {
                result = dosWriteFile(&ctx, fileBuf, used);
                if ((result >= 0) && ((uint32_t)result < used)) {
                    result = DOS_ERROR_NO_SPACE;    // Not all of it: the file could not grow
                }
                total += (result > 0) ? result : 0;
                used = 0;
            }
            if (line[j] == '\0') {
                break;
            }
            j++;
        }
    }
    if ((result >= 0) && (used > 0)) {
        result = dosWriteFile(&ctx, fileBuf, used);
        if ((result >= 0) && ((uint32_t)result < used)) {
            result = DOS_ERROR_NO_SPACE;
        }
        total += (result > 0) ? result : 0;
    }
    int32_t closed = dosCloseFile(&ctx);
    if (result < 0) {
        return result;
    }
    return (closed < 0) ? closed : total;
}

// Save, and tell how it went on the status line
static void save(Data *data) {
    if (data->fileName[0] == '\0') {
        showStatus(data, "No file name: start edit with one");
        return;
    }
    int32_t result = saveFile(data);
    if (result >= 0) {
        char text[40];
        int length = 0;
        const char *saved = "Saved ";
        while (*saved != '\0') {
            text[length++] = *saved++;
        }
        char digits[11];
        int count = 0;
        unsigned int n = result;
        do {
            digits[count++] = '0' + (n % 10);
            n /= 10;
        } while (n != 0);
        while (count > 0) {
            text[length++] = digits[--count];
        }
        const char *bytes = " bytes";
        while (*bytes != '\0') {
            text[length++] = *bytes++;
        }
        text[length] = '\0';
        showStatus(data, text);
    } else if (result == DOS_ERROR_NOT_SUPPORTED) {
        showStatus(data, "Saving is not possible here");     // The legacy build
    } else if (result == DOS_ERROR_NOT_FOUND) {
        showStatus(data, "Save failed: no such directory");
    } else if (result == DOS_ERROR_NO_SPACE) {
        showStatus(data, "Save failed: disk full");
    } else if (result == DOS_ERROR_BUSY) {
        showStatus(data, "Save failed: file in use");
    } else {
        showStatus(data, "Save failed");
    }
}

static void refresh(Data *data) {
    data->width = conwidth();
    data->height = conheight();
    data->linesHeight = data->height - 1;
    concrsoff();
    conclr();
    consetcrs(data->height,1);
    conreverse();
    for (int i = 0; i < data->width; i++) {
        conputc(' ');
    }
    concrsleft(data->width);
    conputs(data->fileName);
    connormal();
    consetcrs(1,1);
    consetarea(1,data->linesHeight);
}

static void redrawLines(Data *data, int first, int last) {
    int row = data->top + first -1;
    int cur = data->top + data->row;
    concrsoff();
    connormal();
    for (int i = first; i <= last ; i++) {
        consetcrs(i,1);
        conclrline();
        if (row < data->count) {
            if (row == cur) {
                char *c = getLineAt(data, row);
                int len = strlen(c);
                if (data->left < len) {
                    int n = len - data->left;
                    if (n > data->width) {
                        n = data->width;
                    }
                    strncpy(tmps, &c[data->left], n);
                    tmps[n] = 0;
                    conputs(tmps);
                }
            } else {
                conputs(getLineAt(data, row));
            }
        }
        row++;
    }
}

static void restoreCurrentLine(Data *data) {
    if (data->left == 0) {
        return;
    }
    data->left = 0;
    redrawLines(data, data->row+1, data->row+1);
}


// Returns 1 if refresh is needed
// After moving to another line: keep the column, but not past the end of a
// shorter line. restoreCurrentLine has set left to 0, so the end is on screen
static void keepCursorInLine(Data *data) {
    int len = getCurrentLength(data);
    if ((data->left + data->col) > len) {
        data->col = len - data->left;
    }
}

static int moveUp(Data *data) {
    if ((data->row == 0) && (data->top == 0)) {
        return 0;
    }

    restoreCurrentLine(data);

    if (data->row == 0) {
        data->top--;
        conscrolldown();
        keepCursorInLine(data);
        return 1;
    } else {
        data->row--;
        //concrsup(1);
        keepCursorInLine(data);
        return 0;
    }
}

static int moveLeft(Data *data) {
    if ((data->col == 0) && (data->left == 0)) {
        return 0;
    }
    
    if (data->col == 0) {
        data->left--;
        return 1;
    } else {
        data->col--;
        //concrsleft(1);
        return 0;
    }
}

// Returns 1 if refresh is needed
static int moveDown(Data *data) {
    if ((data->row + data->top) == (data->count-1)) {
        return 0;
    }
    restoreCurrentLine(data);

    if (data->row == data->linesHeight-1) {
        data->top++;
        conscrollup();
        keepCursorInLine(data);
        return 1;
    } else {
        data->row++;
        //concrsdown(1);
        keepCursorInLine(data);
        return 0;
    }
}

static int moveRight(Data *data) {
    if ((data->col + data->left) == getCurrentLength(data)) {
        return 0;
    }
    if (data->col == data->width-1) {
        data->left++;
        return 1;
    } else {
        data->col++;
        //concrsright(1);
        return 0;
    }
}

static int moveEnd(Data *data) {
    int len = getCurrentLength(data);

    if ((data->col + data->left) == len) {
        return 0;
    }

    if (len < data->left + data->width) {
        /* End is already visible */
        data->col = len - data->left;
        return 0;
    }

    /* Scroll so end of line is at right edge */
    data->left = len - data->width + 1;
    data->col = data->width - 1;

    return 1;    
}

static int addChar(Data *data, int c) {
    int len = getCurrentLength(data);
    if (len >= MAX_LINE_LENGTH-1) {
        return 0;
    }
    int cur = data->left + data->col;
    char *line = getCurrentLine(data);  
    for (int i = len; i >= cur; i--) {
        line[i+1] = line[i];
    }
    line[cur] = c;
    return 1;
}

static int joinWithPreviousLine(Data *data) {
    int cur = data->top + data->row; 
    if (cur < 1) {
        return 0;
    }
    
    char *line1 = getLineAt(data, cur-1);
    char *line2 = getLineAt(data, cur);

    int len1 = strlen(line1);
    int len2 = strlen(line2);

    if (len1 + len2 >= MAX_LINE_LENGTH) {
        return 0;
    }

    int16_t freedSlot = data->index[cur];

    moveUp(data);
    moveEnd(data);

    strcat(line1, line2);

    for (int i = cur; i < data->count-1; i++) {
        data->index[i] = data->index[i+1];
    }
    data->index[data->count - 1] = -1;
    data->count--;

    freeSlot(data, freedSlot);

    return 1;
}

static int joinWithNextLine(Data *data) {
    int cur = data->top + data->row;

    if (cur >= data->count - 1) {
        return 0;
    }
    char *line1 = getLineAt(data, cur);
    char *line2 = getLineAt(data, cur+1);

    int len1 = strlen(line1);
    int len2 = strlen(line2);

    if ((len1 + len2) >= MAX_LINE_LENGTH) {
        return 0;
    }

    int16_t freedSlot = data->index[cur+1];

    strcat(line1, line2);

    for (int i = cur + 1; i < data->count - 1; i++) {
        data->index[i] = data->index[i + 1];
    }
    data->index[data->count - 1] = -1;
    data->count--;

    freeSlot(data, freedSlot);

    return 1;
}


static int splitLine(Data *data) {
    if (data->count >= MAX_LINES) {
        return 0;
    }
    int curLine = data->top + data->row;
    int curCol = data->left + data->col;
    char *line = getCurrentLine(data);
    insertLineAtPos(data, curLine+1, &line[curCol]);
    line[curCol] = 0;
    return 1;
}

static int deleteLeftChar(Data *data) {
    int cur = data->left + data->col;
    char *line = getCurrentLine(data);  
    int len = getCurrentLength(data);
    for (int i = cur-1; i < len; i++) {
        line[i] = line[i+1];
    }
    return 1;
}

static int deleteChar(Data *data) {
    int cur = data->left + data->col;
    int len = getCurrentLength(data);
    if (cur == len) {
        return 0;
    }
    char *line = getCurrentLine(data);  
    for (int i = cur; i < len; i++) {
        line[i] = line[i+1];
    }
    return 1;
}

static void run(Data *data) {   
    refresh(data);
    redrawLines(data, 1, data->linesHeight);
    updateStatusLineAndSetCursor(data);

    int running = 1;
    int old;
    while (running) {        
        int row = data->row+1;
        int curCol = data->col+data->left;
        int curRow = data->row+data->top;
        int key = readKey();
        int len;
        if (key == KEY_SAVE) {
            // Not a case in the switch below: see its TODO
            save(data);
            updateStatusLineAndSetCursor(data);
            continue;
        }
        if ((key >= 32) && (key < 255)) {
            if (addChar(data, key)) {
                moveRight(data);
                redrawLines(data, row, row);
                updateStatusLineAndSetCursor(data);
            }
            continue;
        }
        // TODO (d8,PC,Xn) relative addressing support required if more cases in switch (vbcc switched to jumptable)
        switch (key) {
            case 3: // CTRL+C
                running = 0;
                break;
            case 13:
                if (splitLine(data)) {
                    data->left = 0;
                    data->col = 0;
                    if (moveDown(data)) {
                        redrawLines(data, data->linesHeight - 1, data->linesHeight);
                    } else {
                        redrawLines(data, data->row, data->linesHeight);
                    }
                    updateStatusLineAndSetCursor(data);
                }
                break;
            case KEY_DELETE:
                len = getCurrentLength(data);
                if (len == curCol) {
                    if (joinWithNextLine(data)) {
                        redrawLines(data, row, data->linesHeight);
                        updateStatusLineAndSetCursor(data);
                    }
                } else if (deleteChar(data)) {
                    redrawLines(data, row, row);
                    updateStatusLineAndSetCursor(data);
                }
                break;
            case KEY_BACKSPACE:
                if (curCol == 0) {
                    if (joinWithPreviousLine(data)) {
                        redrawLines(data, data->row+1, data->linesHeight);
                        updateStatusLineAndSetCursor(data);
                    }
                } else if (deleteLeftChar(data)) {
                    moveLeft(data);
                    redrawLines(data, row, row);
                    updateStatusLineAndSetCursor(data);
                }
                break;
            case KEY_UP:
                if (moveUp(data)) {
                    redrawLines(data, 1, 1);
                }
                updateStatusLineAndSetCursor(data);
                break;
            case KEY_DOWN:
                if (moveDown(data)) {
                    redrawLines(data, data->linesHeight, data->linesHeight);
                }
                updateStatusLineAndSetCursor(data);
                break;
            case KEY_LEFT:
                if (moveLeft(data)) {
                    redrawLines(data, row, row);
                }
                updateStatusLineAndSetCursor(data);               
                break;
            case KEY_RIGHT:
                if (moveRight(data)) {
                    redrawLines(data, row, row);
                }
                updateStatusLineAndSetCursor(data);
                break;
            case KEY_HOME:
                old = data->left + data->col;
                data->left = 0;
                data->col = 0;
                if (old > 0) {
                    redrawLines(data, row, row);
                }
                updateStatusLineAndSetCursor(data);
                break;
            case KEY_END:
                if (moveEnd(data)) {
                    redrawLines(data, row, row);
                }
                updateStatusLineAndSetCursor(data);
                break;
            default:            
        } 
    }

    conclrline();
    concrsleft(80);
}

// Called by main in main_legacy.c or main_kernel.c, one for each build
int editMain(char *inputFile) {
/*    if (strlen(inputFile) > 0) {
        conputc('"');
        conputs(inputFile);
        conputc('"');        
        DosCtx ctx;
        if (0 == dosCreateCtx(&ctx, inputFile)) {
            conputs("File open ok!");
        }
    }*/
    Data *data = &global_data;
    int result = dataInit(data, inputFile);
    if (result < 0) {
        // The file is there but can not be read: saving would replace what is in it
        conputs(inputFile);
        if (result == DOS_ERROR_BUSY) {
            conputs(": in use\r\n");
        } else if (result == DOS_ERROR_IS_DIRECTORY) {
            conputs(": is a directory\r\n");
        } else {
            conputs(": can not be read\r\n");
        }
        return 1;
    }
    conputs("\x1b[?1049h");
    data->fileName = inputFile;     // After dataInit, which clears data
    run(data);
    conresetarea();
    connormal();
    concrson();
    conputs("\x1b[?1049l");
    return 0;
}
