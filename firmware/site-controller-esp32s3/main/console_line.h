#pragma once
#include <stdbool.h>
#include <stddef.h>

#define BIOEMS_CONSOLE_LINE_CAPACITY 256

typedef enum {
  BIOEMS_CONSOLE_MORE,
  BIOEMS_CONSOLE_READY,
  BIOEMS_CONSOLE_REJECTED,
} bioems_console_result_t;

typedef struct {
  char text[BIOEMS_CONSOLE_LINE_CAPACITY];
  size_t used;
  bool discard;
} bioems_console_line_t;

// Keep partial input across UART reads. Never execute an overlong/invalid prefix.
static inline bioems_console_result_t bioems_console_push(bioems_console_line_t *line,
                                                           unsigned char byte) {
  if (byte == '\n' || byte == '\r') {
    bioems_console_result_t result = line->discard ? BIOEMS_CONSOLE_REJECTED :
                                    line->used ? BIOEMS_CONSOLE_READY : BIOEMS_CONSOLE_MORE;
    line->text[line->used] = '\0';
    line->used = 0;
    line->discard = false;
    return result;
  }
  if (byte == 0x7f || (byte < 0x20 && byte != '\t') || line->used == sizeof(line->text) - 1)
    line->discard = true;
  if (!line->discard) line->text[line->used++] = (char)byte;
  return BIOEMS_CONSOLE_MORE;
}
