#ifndef CUSTOM_HIDING_H
#define CUSTOM_HIDING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/types.h>

#ifndef ENABLE_CUSTOM_HIDING
  #define ENABLE_CUSTOM_HIDING 0
#endif

#ifndef CUSTOM_HIDING_CONFIG_PATH
  #define CUSTOM_HIDING_CONFIG_PATH "/data/adb/modules/rezygisk/custom_hiding.conf"
#endif

#define CUSTOM_HIDING_MAX_TARGET_UIDS 64

enum custom_hiding_policy {
  CUSTOM_HIDING_POLICY_NONE = 0,
  CUSTOM_HIDING_POLICY_MOUNT,
  CUSTOM_HIDING_POLICY_DENY,
  CUSTOM_HIDING_POLICY_FULL
};

struct custom_hiding_config {
  bool enabled;
  bool mount_namespace_cleanup;
  bool deny_unmount;
  bool crash_guard;
  bool release_silent_logs;
  enum custom_hiding_policy hide_policy;
  size_t target_uids_count;
  uint32_t target_uids[CUSTOM_HIDING_MAX_TARGET_UIDS];
};

void custom_hiding_config_init(struct custom_hiding_config *config);

bool custom_hiding_config_load(struct custom_hiding_config *config);

bool custom_hiding_is_target(const struct custom_hiding_config *config, uid_t uid);

bool custom_hiding_should_cleanup_mns(const struct custom_hiding_config *config, uid_t uid);

bool custom_hiding_should_deny_unmount(const struct custom_hiding_config *config, uid_t uid);

bool custom_hiding_crash_guard_enabled(const struct custom_hiding_config *config);

bool custom_hiding_logs_silent(const struct custom_hiding_config *config);

bool custom_hiding_logs_should_silence(void);

#endif /* CUSTOM_HIDING_H */
