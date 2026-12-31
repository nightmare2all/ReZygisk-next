#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <sys/stat.h>

#include "crash_guard.h"

void crash_guard_init(struct crash_guard *guard, bool enabled, bool preserve_state) {
  if (guard == NULL) {
    return;
  }

  memset(guard, 0, sizeof(*guard));
  guard->enabled = enabled;

#if ENABLE_CUSTOM_HIDING
  if (!enabled && !preserve_state) {
    remove(CRASH_GUARD_STATE_PATH);
    remove(CRASH_GUARD_STATUS_PATH);
  }
#else
  (void)enabled;
  (void)preserve_state;
#endif
}

#if ENABLE_CUSTOM_HIDING

static bool crash_guard_valid_module(const char *module) {
  if (module == NULL) {
    return false;
  }

  size_t len = strlen(module);
  if (len == 0 || len >= CRASH_GUARD_MODULE_NAME_MAX) {
    return false;
  }

  if (strcmp(module, ".") == 0 || strcmp(module, "..") == 0) {
    return false;
  }

  for (size_t i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)module[i];
    if (!isalnum(ch) && ch != '_' && ch != '-' && ch != '.') {
      return false;
    }
  }

  return true;
}

static bool crash_guard_valid_reason(const char *reason) {
  if (reason == NULL) {
    return false;
  }

  size_t len = strlen(reason);
  if (len == 0 || len >= CRASH_GUARD_REASON_MAX) {
    return false;
  }

  for (size_t i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)reason[i];
    if (!isalnum(ch) && ch != '_') {
      return false;
    }
  }

  return true;
}

static void crash_guard_copy(char *dst, size_t dst_size, const char *src) {
  if (dst == NULL || dst_size == 0 || src == NULL) {
    return;
  }

  size_t i = 0;
  while (src[i] != '\0' && i + 1 < dst_size) {
    dst[i] = src[i];
    i++;
  }

  dst[i] = '\0';
}

static struct crash_guard_record *crash_guard_find(struct crash_guard *guard, const char *module) {
  if (guard == NULL || module == NULL) {
    return NULL;
  }

  for (size_t i = 0; i < guard->count; i++) {
    if (strcmp(guard->records[i].module, module) == 0) {
      return &guard->records[i];
    }
  }

  return NULL;
}

static struct crash_guard_record *crash_guard_get_or_add(struct crash_guard *guard, const char *module) {
  if (guard == NULL || module == NULL) {
    return NULL;
  }

  struct crash_guard_record *record = crash_guard_find(guard, module);
  if (record != NULL) {
    return record;
  }

  if (guard->count >= CRASH_GUARD_MAX_RECORDS) {
    return NULL;
  }

  record = &guard->records[guard->count];
  memset(record, 0, sizeof(*record));
  crash_guard_copy(record->module, sizeof(record->module), module);
  crash_guard_copy(record->reason, sizeof(record->reason), "unknown");
  guard->count++;

  return record;
}

void crash_guard_save(const struct crash_guard *guard) {
  if (guard == NULL || !guard->enabled) {
    return;
  }

  char tmp_path[sizeof(CRASH_GUARD_STATE_PATH) + 8];
  int written = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", CRASH_GUARD_STATE_PATH);
  if (written < 0 || (size_t)written >= sizeof(tmp_path)) {
    return;
  }

  FILE *file = fopen(tmp_path, "w");
  if (file == NULL) {
    return;
  }

  for (size_t i = 0; i < guard->count; i++) {
    const struct crash_guard_record *record = &guard->records[i];
    fprintf(file, "%s %u %u %u %s\n", record->module, (unsigned int)record->failures,
            record->skip_next ? 1u : 0u, record->skipped_boot ? 1u : 0u, record->reason);
  }

  if (fclose(file) != 0) {
    remove(tmp_path);

    return;
  }

  if (rename(tmp_path, CRASH_GUARD_STATE_PATH) != 0) {
    remove(tmp_path);
  } else {
    chmod(CRASH_GUARD_STATE_PATH, 0600);
  }
}

void crash_guard_write_status(const struct crash_guard *guard) {
  if (guard == NULL) {
    return;
  }

  if (!guard->enabled || guard->count == 0) {
    remove(CRASH_GUARD_STATUS_PATH);

    return;
  }

  char tmp_path[sizeof(CRASH_GUARD_STATUS_PATH) + 8];
  int written = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", CRASH_GUARD_STATUS_PATH);
  if (written < 0 || (size_t)written >= sizeof(tmp_path)) {
    return;
  }

  FILE *file = fopen(tmp_path, "w");
  if (file == NULL) {
    return;
  }

  for (size_t i = 0; i < guard->count; i++) {
    const struct crash_guard_record *record = &guard->records[i];
    fprintf(file, "%s %u %u %u %s\n", record->module, (unsigned int)record->failures,
            record->skip_next ? 1u : 0u, record->skipped_boot ? 1u : 0u, record->reason);
  }

  if (fclose(file) != 0) {
    remove(tmp_path);

    return;
  }

  if (rename(tmp_path, CRASH_GUARD_STATUS_PATH) != 0) {
    remove(tmp_path);
  } else {
    chmod(CRASH_GUARD_STATUS_PATH, 0600);
  }
}

void crash_guard_load(struct crash_guard *guard) {
  if (guard == NULL) {
    return;
  }

  if (!guard->enabled) {
    remove(CRASH_GUARD_STATUS_PATH);

    return;
  }

  FILE *file = fopen(CRASH_GUARD_STATE_PATH, "r");
  if (file != NULL) {
    char line[256];
    while (fgets(line, sizeof(line), file) != NULL) {
      if (strchr(line, '\n') == NULL && !feof(file)) {
        int ch;
        while ((ch = fgetc(file)) != EOF && ch != '\n') {
          /* INFO: Discard overlong state lines. */
        }

        continue;
      }

      char module[CRASH_GUARD_MODULE_NAME_MAX];
      char reason[CRASH_GUARD_REASON_MAX];
      unsigned int failures = 0;
      unsigned int skip_next = 0;
      unsigned int skipped_boot = 0;
      (void)skipped_boot;

      if (sscanf(line, "%63s %u %u %u %31s", module, &failures, &skip_next,
                 &skipped_boot, reason) != 5) {
        continue;
      }

      if (!crash_guard_valid_module(module) || !crash_guard_valid_reason(reason)) {
        continue;
      }

      struct crash_guard_record *record = crash_guard_get_or_add(guard, module);
      if (record == NULL) {
        break;
      }

      if (failures > CRASH_GUARD_FAILURE_LIMIT) {
        failures = CRASH_GUARD_FAILURE_LIMIT;
      }

      record->failures = (uint32_t)failures;
      record->skip_next = skip_next != 0;
      record->skipped_boot = false;
      crash_guard_copy(record->reason, sizeof(record->reason), reason);
    }

    fclose(file);
  }

  size_t kept = 0;
  for (size_t i = 0; i < guard->count; i++) {
    struct crash_guard_record *record = &guard->records[i];
    if (record->skip_next) {
      record->skip_next = false;
      record->skipped_boot = true;
      record->failures = 0;
    } else {
      record->skipped_boot = false;
    }

    /* INFO: A module skipped last boot or recovered without failures no
               longer needs a warning or skip record across boots. */
    if (record->failures == 0 && !record->skip_next && !record->skipped_boot) {
      continue;
    }

    if (kept != i) {
      guard->records[kept] = guard->records[i];
    }

    kept++;
  }

  guard->count = kept;

  crash_guard_save(guard);
  crash_guard_write_status(guard);
}

bool crash_guard_should_skip(const struct crash_guard *guard, const char *module) {
  if (guard == NULL || !guard->enabled || !crash_guard_valid_module(module)) {
    return false;
  }

  for (size_t i = 0; i < guard->count; i++) {
    if (strcmp(guard->records[i].module, module) == 0) {
      return guard->records[i].skipped_boot;
    }
  }

  return false;
}

void crash_guard_record_failure(struct crash_guard *guard, const char *module, const char *reason) {
  if (guard == NULL || !guard->enabled || !crash_guard_valid_module(module)) {
    return;
  }

  if (reason == NULL || !crash_guard_valid_reason(reason)) {
    reason = "unknown";
  }

  struct crash_guard_record *record = crash_guard_get_or_add(guard, module);
  if (record == NULL) {
    return;
  }

  if (record->failures < CRASH_GUARD_FAILURE_LIMIT) {
    record->failures++;
  }

  crash_guard_copy(record->reason, sizeof(record->reason), reason);
  record->skipped_boot = false;

  if (record->failures >= CRASH_GUARD_SKIP_THRESHOLD) {
    record->skip_next = true;
  }

  crash_guard_save(guard);
  crash_guard_write_status(guard);
}

#else

void crash_guard_load(struct crash_guard *guard) {
  (void)guard;
}

bool crash_guard_should_skip(const struct crash_guard *guard, const char *module) {
  (void)guard;
  (void)module;

  return false;
}

void crash_guard_record_failure(struct crash_guard *guard, const char *module, const char *reason) {
  (void)guard;
  (void)module;
  (void)reason;
}

void crash_guard_save(const struct crash_guard *guard) {
  (void)guard;
}

void crash_guard_write_status(const struct crash_guard *guard) {
  (void)guard;
}

#endif /* ENABLE_CUSTOM_HIDING */
