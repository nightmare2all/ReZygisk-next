#ifndef CRASH_GUARD_H
#define CRASH_GUARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef ENABLE_CUSTOM_HIDING
  #define ENABLE_CUSTOM_HIDING 0
#endif

#ifndef CRASH_GUARD_STATE_PATH
  #define CRASH_GUARD_STATE_PATH "/data/adb/rezygisk/crash_guard.state"
#endif

#ifndef CRASH_GUARD_STATUS_PATH
  #define CRASH_GUARD_STATUS_PATH "/data/adb/rezygisk/crash_guard.status"
#endif

#define CRASH_GUARD_MAX_RECORDS 32u
#define CRASH_GUARD_MODULE_NAME_MAX 64u
#define CRASH_GUARD_REASON_MAX 32u
#define CRASH_GUARD_FAILURE_LIMIT 99u
#define CRASH_GUARD_SKIP_THRESHOLD 2u

struct crash_guard_record {
  char module[CRASH_GUARD_MODULE_NAME_MAX];
  uint32_t failures;
  bool skip_next;
  bool skipped_boot;
  char reason[CRASH_GUARD_REASON_MAX];
};

struct crash_guard {
  bool enabled;
  size_t count;
  struct crash_guard_record records[CRASH_GUARD_MAX_RECORDS];
};

void crash_guard_init(struct crash_guard *guard, bool enabled, bool preserve_state);

void crash_guard_load(struct crash_guard *guard);

bool crash_guard_should_skip(const struct crash_guard *guard, const char *module);

void crash_guard_record_failure(struct crash_guard *guard, const char *module, const char *reason);

void crash_guard_save(const struct crash_guard *guard);

void crash_guard_write_status(const struct crash_guard *guard);

#endif /* CRASH_GUARD_H */
