#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "custom_hiding.h"

static bool runtime_logs_silent = false;

void custom_hiding_config_init(struct custom_hiding_config *config) {
  if (config == NULL) {
    return;
  }

  memset(config, 0, sizeof(*config));
}

#if ENABLE_CUSTOM_HIDING

#define CUSTOM_HIDING_LINE_MAX 512

static char *trim(char *str) {
  while (isspace((unsigned char)*str)) str++;

  char *end = str + strlen(str);
  while (end > str && isspace((unsigned char)end[-1])) end--;

  *end = '\0';

  return str;
}

static bool parse_bool_value(const char *value, bool *output) {
  if (value == NULL || output == NULL) {
    return false;
  }

  if (strcmp(value, "1") == 0 || strcmp(value, "true") == 0 ||
      strcmp(value, "yes") == 0 || strcmp(value, "on") == 0) {
    *output = true;

    return true;
  }

  if (strcmp(value, "0") == 0 || strcmp(value, "false") == 0 ||
      strcmp(value, "no") == 0 || strcmp(value, "off") == 0) {
    *output = false;

    return true;
  }

  return false;
}

static bool parse_policy_value(const char *value, enum custom_hiding_policy *output) {
  if (value == NULL || output == NULL) {
    return false;
  }

  if (strcmp(value, "none") == 0) {
    *output = CUSTOM_HIDING_POLICY_NONE;
  } else if (strcmp(value, "mount") == 0) {
    *output = CUSTOM_HIDING_POLICY_MOUNT;
  } else if (strcmp(value, "deny") == 0) {
    *output = CUSTOM_HIDING_POLICY_DENY;
  } else if (strcmp(value, "full") == 0) {
    *output = CUSTOM_HIDING_POLICY_FULL;
  } else {
    return false;
  }

  return true;
}

static bool parse_uid_token(const char *token, size_t token_len, uint32_t *output) {
  if (token == NULL || output == NULL || token_len == 0 || token_len > 10) {
    return false;
  }

  uint64_t value = 0;
  for (size_t i = 0; i < token_len; i++) {
    unsigned char ch = (unsigned char)token[i];
    if (!isdigit(ch)) {
      return false;
    }

    value = value * 10u + (uint64_t)(ch - (unsigned char)'0');
    if (value > 0xFFFFFFFFULL) {
      return false;
    }
  }

  *output = (uint32_t)value;

  return true;
}

static bool parse_uid_list(struct custom_hiding_config *config, char *value) {
  if (config == NULL || value == NULL) {
    return false;
  }

  config->target_uids_count = 0;

  char *cursor = value;
  while (*cursor != '\0') {
    while (*cursor == ',' || isspace((unsigned char)*cursor)) {
      cursor++;
    }

    if (*cursor == '\0') {
      break;
    }

    char *start = cursor;
    while (*cursor != '\0' && *cursor != ',' && !isspace((unsigned char)*cursor)) {
      cursor++;
    }

    size_t token_len = (size_t)(cursor - start);
    uint32_t parsed = 0;
    if (!parse_uid_token(start, token_len, &parsed)) {
      return false;
    }

    if (config->target_uids_count >= CUSTOM_HIDING_MAX_TARGET_UIDS) {
      return false;
    }

    config->target_uids[config->target_uids_count++] = parsed;
  }

  return true;
}

bool custom_hiding_config_load(struct custom_hiding_config *config) {
  if (config == NULL) {
    runtime_logs_silent = false;

    return false;
  }

  custom_hiding_config_init(config);

  FILE *file = fopen(CUSTOM_HIDING_CONFIG_PATH, "r");
  if (file == NULL) {
    runtime_logs_silent = false;

    return false;
  }

  bool valid = true;
  char line[CUSTOM_HIDING_LINE_MAX];

  while (fgets(line, sizeof(line), file) != NULL) {
    if (strchr(line, '\n') == NULL && !feof(file)) {
      int ch;
      while ((ch = fgetc(file)) != EOF && ch != '\n') {
        /* INFO: Discard the remainder of an overlong line. */
      }

      valid = false;

      continue;
    }

    char *comment = strchr(line, '#');
    if (comment != NULL) {
      *comment = '\0';
    }

    char *entry = trim(line);
    if (*entry == '\0') {
      continue;
    }

    char *separator = strchr(entry, '=');
    if (separator == NULL) {
      valid = false;

      continue;
    }

    *separator = '\0';

    char *key = trim(entry);
    char *value = trim(separator + 1);
    if (*key == '\0') {
      valid = false;

      continue;
    }

    if (strcmp(key, "enabled") == 0) {
      if (!parse_bool_value(value, &config->enabled)) {
        valid = false;
      }
    } else if (strcmp(key, "mount_namespace_cleanup") == 0) {
      if (!parse_bool_value(value, &config->mount_namespace_cleanup)) {
        valid = false;
      }
    } else if (strcmp(key, "deny_unmount") == 0) {
      if (!parse_bool_value(value, &config->deny_unmount)) {
        valid = false;
      }
    } else if (strcmp(key, "crash_guard") == 0) {
      if (!parse_bool_value(value, &config->crash_guard)) {
        valid = false;
      }
    } else if (strcmp(key, "release_silent_logs") == 0) {
      if (!parse_bool_value(value, &config->release_silent_logs)) {
        valid = false;
      }
    } else if (strcmp(key, "hide_policy") == 0) {
      if (!parse_policy_value(value, &config->hide_policy)) {
        valid = false;
      }
    } else if (strcmp(key, "target_uids") == 0) {
      if (!parse_uid_list(config, value)) {
        valid = false;
      }
    }
    /* INFO: Unknown keys are ignored for forward compatibility. */
  }

  if (ferror(file)) {
    valid = false;
  }

  fclose(file);

  if (!valid) {
    custom_hiding_config_init(config);
    runtime_logs_silent = false;

    return false;
  }

#ifndef DEBUG
  runtime_logs_silent = config->enabled && config->release_silent_logs;
#else
  runtime_logs_silent = false;
#endif

  return true;
}

#else

bool custom_hiding_config_load(struct custom_hiding_config *config) {
  if (config == NULL) {
    runtime_logs_silent = false;

    return false;
  }

  custom_hiding_config_init(config);
  runtime_logs_silent = false;

  return false;
}

#endif /* ENABLE_CUSTOM_HIDING */

bool custom_hiding_logs_should_silence(void) {
  return runtime_logs_silent;
}

bool custom_hiding_is_target(const struct custom_hiding_config *config, uid_t uid) {
  if (config == NULL || !config->enabled) {
    return false;
  }

  uint32_t full_uid = (uint32_t)uid;
  uint32_t app_id = full_uid % 100000u;

  for (size_t i = 0; i < config->target_uids_count; i++) {
    if (config->target_uids[i] == full_uid || config->target_uids[i] == app_id) {
      return true;
    }
  }

  return false;
}

bool custom_hiding_should_cleanup_mns(const struct custom_hiding_config *config, uid_t uid) {
  if (!custom_hiding_is_target(config, uid)) {
    return false;
  }

  if (config->mount_namespace_cleanup) {
    return true;
  }

  return config->hide_policy == CUSTOM_HIDING_POLICY_MOUNT ||
         config->hide_policy == CUSTOM_HIDING_POLICY_FULL;
}

bool custom_hiding_should_deny_unmount(const struct custom_hiding_config *config, uid_t uid) {
  if (!custom_hiding_is_target(config, uid)) {
    return false;
  }

  if (config->deny_unmount) {
    return true;
  }

  return config->hide_policy == CUSTOM_HIDING_POLICY_DENY ||
         config->hide_policy == CUSTOM_HIDING_POLICY_FULL;
}

bool custom_hiding_crash_guard_enabled(const struct custom_hiding_config *config) {
#if ENABLE_CUSTOM_HIDING
  if (config == NULL) {
    return false;
  }

  return config->enabled && config->crash_guard;
#else
  (void)config;

  return false;
#endif
}

bool custom_hiding_logs_silent(const struct custom_hiding_config *config) {
#if ENABLE_CUSTOM_HIDING && !defined(DEBUG)
  if (config == NULL) {
    return false;
  }

  return config->enabled && config->release_silent_logs;
#else
  (void)config;

  return false;
#endif
}
