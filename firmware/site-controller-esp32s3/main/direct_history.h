#pragma once

#include <stddef.h>
#include <string.h>

typedef enum {
  DIRECT_ARCHIVE_WRITE,
  DIRECT_ARCHIVE_ALREADY_VERIFIED,
  DIRECT_ARCHIVE_BLOCK,
} direct_archive_action_t;

/* A second cutover must not overwrite evidence from the first one. */
static inline direct_archive_action_t direct_archive_action(
    const char *pending, size_t pending_size, const char *saved, size_t saved_size) {
  if (!pending || !pending_size) return DIRECT_ARCHIVE_BLOCK;
  if (!saved) return DIRECT_ARCHIVE_WRITE;
  if (pending_size == saved_size && !memcmp(pending, saved, pending_size))
    return DIRECT_ARCHIVE_ALREADY_VERIFIED;
  return DIRECT_ARCHIVE_BLOCK;
}

static inline int direct_queue_accepts_owner(const char *record_owner, const char *current_owner) {
  return record_owner && current_owner && current_owner[0] && !strcmp(record_owner, current_owner);
}
