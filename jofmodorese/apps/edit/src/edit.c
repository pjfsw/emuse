#include <errno.h>
#include <keys.h>
#include <stdio.h>
#include <string.h>
#include <terminal.h>
#include "text.h"
#include "text_file.h"

#define KEY_SAVE        15      // Ctrl-O, "write out" as in nano. Not Ctrl-S: terminals may take it as XOFF

#define MIN_WIDTH       20      // Room for the status line
#define MIN_HEIGHT      3
#define POSITION_WIDTH  17      // The line and column at the right of the status line

// All rows and columns are counted from 0
typedef struct {
    Text text;
    char *fileName;             // "" if none was given
    bool isReadOnly;            // Not all of the file fits: saving would damage it
    int top;                    // The line on the first row of the screen
    int row;                    // Of the cursor, on the screen
    int left;                   // The first column on the screen, for the current line only
    int column;                 // Of the cursor, on the screen
    int width;
    int textHeight;             // Rows for text. The status line is the one after them
} Editor;

static Editor theEditor;

static int getCurrentLine(Editor *editor) {
    return editor->top + editor->row;
}

static int getCurrentLength(Editor *editor) {
    return getLineLength(&editor->text, getCurrentLine(editor));
}

static int getCurrentColumn(Editor *editor) {
    return editor->left + editor->column;
}

// Drawing. This only changes the devkit's table of the screen: readKey
// sends what is different

static void drawRow(Editor *editor, int row) {
    int line = editor->top + row;
    const char *content = "";
    if (line < editor->text.count) {
        content = getLine(&editor->text, line);
        if (row == editor->row) {
            content += editor->left;
        }
    }
    int length = strlen(content);
    terminal_print(row, 0, content);
    terminal_fill(row, length, editor->width - length, ' ');
}

static void drawCurrentRow(Editor *editor) {
    drawRow(editor, editor->row);
}

// Draw the current line from a column on the screen: what is before it is
// the same. One space after it, where the last character was before a delete
static void drawCurrentRowFrom(Editor *editor, int column) {
    const char *content = getLine(&editor->text, getCurrentLine(editor)) + editor->left + column;
    terminal_print(editor->row, column, content);
    terminal_put(editor->row, column + strlen(content), ' ');
}

static void useStatusColor(void) {
    terminal_set_color(COLOR_BLACK, COLOR_WHITE);
}

static void useTextColor(void) {
    terminal_set_color(COLOR_WHITE, COLOR_BLACK);
}

// Show the file name or a message at the left of the status line
static void drawStatus(Editor *editor, const char *status) {
    int length = strlen(status);
    useStatusColor();
    terminal_print(editor->textHeight, 0, status);
    terminal_fill(editor->textHeight, length, editor->width - length, ' ');
    useTextColor();
}

static void drawPosition(Editor *editor) {
    char position[POSITION_WIDTH + 1];
    snprintf(position, sizeof(position), "L%-3dC%-12d", getCurrentLine(editor) + 1, getCurrentColumn(editor) + 1);
    useStatusColor();
    terminal_print(editor->textHeight, editor->width - POSITION_WIDTH, position);
    useTextColor();
}

// The next key. The screen is only updated when there is none waiting, so
// keys that come faster than that are not delayed by it
static int readKey(Editor *editor) {
    int key = read_key(0);
    if (key == KEY_NONE) {
        drawPosition(editor);
        terminal_show_cursor(editor->row, editor->column);
        terminal_update();
        key = read_key(WAIT_FOREVER);
    }
    return key;
}

// Moving the cursor

// Before moving to another line: show the current one from its start again
static void restoreCurrentLine(Editor *editor) {
    if (editor->left > 0) {
        editor->left = 0;
        drawCurrentRow(editor);
    }
}

// After moving to another line: keep the column, but not past the end of a
// shorter line. restoreCurrentLine has set left to 0, so the end is on screen
static void keepCursorInLine(Editor *editor) {
    int length = getCurrentLength(editor);
    if (editor->column > length) {
        editor->column = length;
    }
}

static void moveUp(Editor *editor) {
    if (getCurrentLine(editor) == 0) {
        return;
    }
    restoreCurrentLine(editor);
    if (editor->row > 0) {
        editor->row--;
    } else {
        editor->top--;
        terminal_scroll(0, editor->textHeight - 1, -1);
        drawCurrentRow(editor);
    }
    keepCursorInLine(editor);
}

static void moveDown(Editor *editor) {
    if (getCurrentLine(editor) == editor->text.count - 1) {
        return;
    }
    restoreCurrentLine(editor);
    if (editor->row < editor->textHeight - 1) {
        editor->row++;
    } else {
        editor->top++;
        terminal_scroll(0, editor->textHeight - 1, 1);
        drawCurrentRow(editor);
    }
    keepCursorInLine(editor);
}

static void moveLeft(Editor *editor) {
    if (editor->column > 0) {
        editor->column--;
    } else if (editor->left > 0) {
        editor->left--;
        drawCurrentRow(editor);
    }
}

static void moveRight(Editor *editor) {
    if (getCurrentColumn(editor) == getCurrentLength(editor)) {
        return;
    }
    if (editor->column < editor->width - 1) {
        editor->column++;
    } else {
        editor->left++;
        drawCurrentRow(editor);
    }
}

static void moveHome(Editor *editor) {
    editor->column = 0;
    restoreCurrentLine(editor);
}

// Move to a column at or after the left of the screen. If it is not on the
// screen, the line is moved so it is at the right edge
static void moveToColumn(Editor *editor, int column) {
    if (column < editor->left + editor->width) {
        editor->column = column - editor->left;
    } else {
        editor->column = editor->width - 1;
        editor->left = column - editor->column;
        drawCurrentRow(editor);
    }
}

// Changing the text

static void typeCharacter(Editor *editor, char character) {
    if (insertCharacter(&editor->text, getCurrentLine(editor), getCurrentColumn(editor), character)) {
        int column = editor->column;
        moveRight(editor);          // Draws all of the line if it moves sideways
        drawCurrentRowFrom(editor, column);
    }
}

static void typeEnter(Editor *editor) {
    if (!splitLine(&editor->text, getCurrentLine(editor), getCurrentColumn(editor))) {
        return;
    }
    editor->left = 0;
    editor->column = 0;
    moveDown(editor);
    // Make room for the new line. The one above it is now shorter
    terminal_scroll(editor->row, editor->textHeight - 1, -1);
    drawRow(editor, editor->row - 1);
    drawCurrentRow(editor);
}

// After the next line was joined with the current one
static void drawJoinedLine(Editor *editor) {
    int lastRow = editor->textHeight - 1;
    terminal_scroll(editor->row + 1, lastRow, 1);
    drawCurrentRow(editor);
    drawRow(editor, lastRow);
}

static void typeDelete(Editor *editor) {
    int line = getCurrentLine(editor);
    int column = getCurrentColumn(editor);
    if (column < getCurrentLength(editor)) {
        removeCharacter(&editor->text, line, column);
        drawCurrentRowFrom(editor, editor->column);
    } else if (joinWithNextLine(&editor->text, line)) {
        drawJoinedLine(editor);
    }
}

static void typeBackspace(Editor *editor) {
    int line = getCurrentLine(editor);
    int column = getCurrentColumn(editor);
    if (column > 0) {
        removeCharacter(&editor->text, line, column - 1);
        moveLeft(editor);           // Draws all of the line if it moves sideways
        drawCurrentRowFrom(editor, editor->column);
    } else if (line > 0) {
        int length = getLineLength(&editor->text, line - 1);
        if (joinWithNextLine(&editor->text, line - 1)) {
            moveUp(editor);
            moveToColumn(editor, length);   // Where the lines meet
            drawJoinedLine(editor);
        }
    }
}

// Save, and tell how it went on the status line
static void save(Editor *editor) {
    char status[40];
    if (editor->fileName[0] == '\0') {
        drawStatus(editor, "No file name: start edit with one");
        return;
    }
    if (editor->isReadOnly) {
        drawStatus(editor, "Not saved: the file does not fit");
        return;
    }
    int result = saveText(&editor->text, editor->fileName);
    if (result >= 0) {
        snprintf(status, sizeof(status), "Saved %d bytes", result);
        drawStatus(editor, status);
    } else if (result == -ENOENT) {
        drawStatus(editor, "Save failed: no such directory");
    } else if (result == -ENOSPC) {
        drawStatus(editor, "Save failed: disk full");
    } else if (result == -EBUSY) {
        drawStatus(editor, "Save failed: file in use");
    } else {
        drawStatus(editor, "Save failed");
    }
}

static void run(Editor *editor) {
    for (int row = 0; row < editor->textHeight; row++) {
        drawRow(editor, row);
    }
    if (editor->isReadOnly) {
        char status[80];
        snprintf(status, sizeof(status), "Read only, does not fit: %s", editor->fileName);
        drawStatus(editor, status);
    } else {
        drawStatus(editor, editor->fileName);
    }

    int key;
    while ((key = readKey(editor)) != KEY_CONTROL_C) {
        switch (key) {
            case KEY_SAVE:
                save(editor);
                break;
            case KEY_ENTER:
                typeEnter(editor);
                break;
            case KEY_DELETE:
                typeDelete(editor);
                break;
            case KEY_BACKSPACE:
            case KEY_RUBOUT:
                typeBackspace(editor);
                break;
            case KEY_UP:
                moveUp(editor);
                break;
            case KEY_DOWN:
                moveDown(editor);
                break;
            case KEY_LEFT:
                moveLeft(editor);
                break;
            case KEY_RIGHT:
                moveRight(editor);
                break;
            case KEY_HOME:
                moveHome(editor);
                break;
            case KEY_END:
                moveToColumn(editor, getCurrentLength(editor));
                break;
            default:
                if ((key >= ' ') && (key < 255)) {
                    typeCharacter(editor, key);
                }
        }
    }
}

int main(int argc, char *argv[]) {
    Editor *editor = &theEditor;
    editor->fileName = (argc > 1) ? argv[1] : "";

    initText(&editor->text);
    if (editor->fileName[0] == '\0') {
        appendLine(&editor->text, "Type some text!");
    } else {
        int result = loadText(&editor->text, editor->fileName);
        if (result < 0) {
            // The file is there but can not be read: saving would replace what is in it
            const char *reason = "can not be read";
            if (result == -EBUSY) {
                reason = "in use";
            } else if (result == -EISDIR) {
                reason = "is a directory";
            }
            printf("%s: %s\n", editor->fileName, reason);
            return 1;
        }
        editor->isReadOnly = (result == LOAD_DOES_NOT_FIT);
    }
    if (editor->text.count == 0) {
        appendLine(&editor->text, "");      // A new or empty file: one empty line to type in
    }

    if (!terminal_open()) {
        printf("edit: not enough memory\n");
        return 1;
    }
    editor->width = terminal_columns();
    editor->textHeight = terminal_rows() - 1;
    if ((terminal_columns() < MIN_WIDTH) || (terminal_rows() < MIN_HEIGHT)) {
        terminal_close();
        printf("edit: the screen is too small\n");
        return 1;
    }
    run(editor);
    terminal_close();
    return 0;
}
