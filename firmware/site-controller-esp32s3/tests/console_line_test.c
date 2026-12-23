#include "console_line.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static bioems_console_result_t send(bioems_console_line_t *line, const char *text) {
  bioems_console_result_t result = BIOEMS_CONSOLE_MORE;
  for (; *text; ++text) {
    assert(result == BIOEMS_CONSOLE_MORE);
    result = bioems_console_push(line, (unsigned char)*text);
  }
  return result;
}

int main(void) {
  // Reproduce splits at every byte boundary, including before the newline.
  const char request[] = "directscan";
  for (size_t split = 0; split < sizeof(request); ++split) {
    bioems_console_line_t line = {0};
    for (size_t i = 0; i < split; ++i)
      assert(bioems_console_push(&line, request[i]) == BIOEMS_CONSOLE_MORE);
    assert(send(&line, request + split) == BIOEMS_CONSOLE_MORE);
    assert(bioems_console_push(&line, '\n') == BIOEMS_CONSOLE_READY);
    assert(strcmp(line.text, request) == 0);
  }

  bioems_console_line_t line = {0};
  assert(send(&line, "status\r") == BIOEMS_CONSOLE_READY);
  assert(!strcmp(line.text, "status"));
  assert(send(&line, "\n") == BIOEMS_CONSOLE_MORE);
  assert(send(&line, "directscan\n") == BIOEMS_CONSOLE_READY);
  assert(!strcmp(line.text, "directscan"));

  // A full printable line with one terminator fits, but its prefix never executes
  // if there is one extra byte. Start the next command with clean framing.
  for (size_t i = 0; i < BIOEMS_CONSOLE_LINE_CAPACITY - 1; ++i)
    assert(bioems_console_push(&line, 'X') == BIOEMS_CONSOLE_MORE);
  assert(bioems_console_push(&line, '\n') == BIOEMS_CONSOLE_READY);
  assert(strlen(line.text) == BIOEMS_CONSOLE_LINE_CAPACITY - 1);
  assert(send(&line, "clearbinding") == BIOEMS_CONSOLE_MORE);
  for (size_t i = 0; i < BIOEMS_CONSOLE_LINE_CAPACITY; ++i)
    assert(bioems_console_push(&line, 'X') == BIOEMS_CONSOLE_MORE);
  assert(bioems_console_push(&line, '\n') == BIOEMS_CONSOLE_REJECTED);

  assert(send(&line, "clearbinding") == BIOEMS_CONSOLE_MORE);
  assert(bioems_console_push(&line, 0) == BIOEMS_CONSOLE_MORE);
  assert(send(&line, "status\n") == BIOEMS_CONSOLE_REJECTED);
  assert(send(&line, "certchunk ABCD\n") == BIOEMS_CONSOLE_READY);
  assert(!strcmp(line.text, "certchunk ABCD"));
  assert(send(&line, "updatechunk 128 YWJjZGVmZw==\n") == BIOEMS_CONSOLE_READY);
  assert(!strcmp(line.text, "updatechunk 128 YWJjZGVmZw=="));
  assert(send(&line, "status\n") == BIOEMS_CONSOLE_READY);
  assert(!strcmp(line.text, "status"));
  puts("UART console line framing: PASS");
}
