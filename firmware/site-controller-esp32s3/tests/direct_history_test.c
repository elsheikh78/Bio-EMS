#include "direct_history.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
  static const char event[] = "[{\"binding\":\"old\",\"payload\":{\"mains\":false}}]";
  static const char other[] = "[{\"binding\":\"new\",\"payload\":{\"mains\":true}}]";
  assert(direct_archive_action(event, sizeof(event), NULL, 0) == DIRECT_ARCHIVE_WRITE);
  assert(direct_archive_action(event, sizeof(event), event, sizeof(event)) == DIRECT_ARCHIVE_ALREADY_VERIFIED);
  assert(direct_archive_action(event, sizeof(event), other, sizeof(other)) == DIRECT_ARCHIVE_BLOCK);
  assert(direct_archive_action(event, sizeof(event), event, sizeof(event) - 1) == DIRECT_ARCHIVE_BLOCK);
  assert(direct_archive_action(NULL, 0, event, sizeof(event)) == DIRECT_ARCHIVE_BLOCK);
  assert(direct_queue_accepts_owner("binding-a", "binding-a"));
  assert(!direct_queue_accepts_owner("binding-a", "binding-b"));
  assert(!direct_queue_accepts_owner(NULL, "binding-b"));
  assert(!direct_queue_accepts_owner("", ""));
  puts("Direct binding history isolation: PASS");
}
