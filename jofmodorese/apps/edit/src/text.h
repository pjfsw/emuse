#ifndef TEXT_H
#define TEXT_H

#include <stdbool.h>
#include <stdint.h>

#define MAX_LINE_LENGTH 256     // With the '\0'
#define MAX_LINES 999

/*
 * The lines being edited. Each is in a slot of its own, and index says
 * which one: inserting or removing a line only moves the numbers.
 * Lines and columns are counted from 0.
 */
typedef struct {
    char slots[MAX_LINES][MAX_LINE_LENGTH];
    int16_t freeSlots[MAX_LINES];
    int freeCount;
    int16_t index[MAX_LINES];
    int count;
} Text;

// No lines at all
void initText(Text *text);

char *getLine(Text *text, int line);
int getLineLength(Text *text, int line);

// These return false, and change nothing, if there is no room

// Put in a new line before line, or last if line is the number of lines
bool insertLine(Text *text, int line, const char *content);
bool appendLine(Text *text, const char *content);

bool insertCharacter(Text *text, int line, int column, char character);

// Move what is from column on to a new line after it
bool splitLine(Text *text, int line, int column);

// Move the next line to the end of line. Also false if there is no next line
bool joinWithNextLine(Text *text, int line);

// There must be a character at column
void removeCharacter(Text *text, int line, int column);

#endif
