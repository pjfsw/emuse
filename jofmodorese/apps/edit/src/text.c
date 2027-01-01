#include "text.h"

#include <string.h>

void initText(Text *text) {
    for (int i = 0; i < MAX_LINES; i++) {
        text->freeSlots[i] = i;
    }
    text->freeCount = MAX_LINES;
    text->count = 0;
}

char *getLine(Text *text, int line) {
    return text->slots[text->index[line]];
}

int getLineLength(Text *text, int line) {
    return strlen(getLine(text, line));
}

bool insertLine(Text *text, int line, const char *content) {
    if (text->count >= MAX_LINES) {
        return false;
    }
    int16_t slot = text->freeSlots[--text->freeCount];
    memcpy(text->slots[slot], content, strlen(content) + 1);
    memmove(&text->index[line + 1], &text->index[line], (text->count - line) * sizeof(text->index[0]));
    text->index[line] = slot;
    text->count++;
    return true;
}

bool appendLine(Text *text, const char *content) {
    return insertLine(text, text->count, content);
}

static void removeLine(Text *text, int line) {
    text->freeSlots[text->freeCount++] = text->index[line];
    text->count--;
    memmove(&text->index[line], &text->index[line + 1], (text->count - line) * sizeof(text->index[0]));
}

bool insertCharacter(Text *text, int line, int column, char character) {
    char *content = getLine(text, line);
    int length = strlen(content);
    if (length >= MAX_LINE_LENGTH - 1) {
        return false;
    }
    memmove(&content[column + 1], &content[column], (length - column) + 1);     // With the '\0'
    content[column] = character;
    return true;
}

void removeCharacter(Text *text, int line, int column) {
    char *content = getLine(text, line);
    memmove(&content[column], &content[column + 1], strlen(&content[column]));  // With the '\0'
}

bool splitLine(Text *text, int line, int column) {
    char *content = getLine(text, line);
    if (!insertLine(text, line + 1, &content[column])) {
        return false;
    }
    content[column] = '\0';
    return true;
}

bool joinWithNextLine(Text *text, int line) {
    if (line >= text->count - 1) {
        return false;
    }
    if (getLineLength(text, line) + getLineLength(text, line + 1) >= MAX_LINE_LENGTH) {
        return false;
    }
    strcat(getLine(text, line), getLine(text, line + 1));
    removeLine(text, line + 1);
    return true;
}
