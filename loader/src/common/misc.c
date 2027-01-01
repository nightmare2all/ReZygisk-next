#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <sys/mman.h>
#include <sys/sysmacros.h>
#include <sys/utsname.h>
#include <ctype.h>

#include "logging.h"
#include "misc.h"

#if ENABLE_CUSTOM_HIDING && defined(NDEBUG)
static bool silent_logs = false;

bool rezygisk_logs_silent(void) {
  return silent_logs;
}

static char *logging_trim(char *str) {
  while (isspace((unsigned char)*str)) str++;

  char *end = str + strlen(str);
  while (end > str && isspace((unsigned char)end[-1])) end--;

  *end = '\0';

  return str;
}

static bool logging_parse_bool(const char *value, bool *output) {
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

static bool logging_valid_policy(const char *value) {
  return strcmp(value, "none") == 0 || strcmp(value, "mount") == 0 ||
         strcmp(value, "deny") == 0 || strcmp(value, "full") == 0;
}

static bool logging_valid_uid_list(const char *value) {
  const char *cursor = value;
  size_t count = 0;

  while (*cursor != '\0') {
    while (*cursor == ',' || isspace((unsigned char)*cursor)) cursor++;

    if (*cursor == '\0') break;

    const char *start = cursor;
    while (*cursor != '\0' && *cursor != ',' && !isspace((unsigned char)*cursor)) cursor++;

    size_t token_len = (size_t)(cursor - start);
    if (token_len == 0 || token_len > 10) return false;

    uint64_t parsed = 0;
    for (size_t i = 0; i < token_len; i++) {
      unsigned char ch = (unsigned char)start[i];
      if (!isdigit(ch)) return false;

      parsed = parsed * 10u + (uint64_t)(ch - (unsigned char)'0');
      if (parsed > 0xFFFFFFFFULL) return false;
    }

    if (count >= 64) return false;
    count++;
  }

  return true;
}

void rezygisk_load_logging_config(void) {
  silent_logs = false;

  FILE *file = fopen("/data/adb/modules/rezygisk/custom_hiding.conf", "r");
  if (file == NULL) {
    return;
  }

  bool enabled = false;
  bool release_silent = false;
  bool valid = true;
  char line[256];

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

    char *entry = logging_trim(line);
    if (*entry == '\0') {
      continue;
    }

    char *separator = strchr(entry, '=');
    if (separator == NULL) {
      valid = false;

      continue;
    }

    *separator = '\0';

    char *key = logging_trim(entry);
    char *value = logging_trim(separator + 1);
    if (*key == '\0') {
      valid = false;

      continue;
    }

    if (strcmp(key, "enabled") == 0) {
      if (!logging_parse_bool(value, &enabled)) {
        valid = false;
      }
    } else if (strcmp(key, "release_silent_logs") == 0) {
      if (!logging_parse_bool(value, &release_silent)) {
        valid = false;
      }
    } else if (strcmp(key, "mount_namespace_cleanup") == 0 ||
               strcmp(key, "deny_unmount") == 0 ||
               strcmp(key, "crash_guard") == 0) {
      bool ignored = false;
      if (!logging_parse_bool(value, &ignored)) {
        valid = false;
      }
    } else if (strcmp(key, "hide_policy") == 0) {
      if (!logging_valid_policy(value)) {
        valid = false;
      }
    } else if (strcmp(key, "target_uids") == 0) {
      if (!logging_valid_uid_list(value)) {
        valid = false;
      }
    }
  }

  if (ferror(file)) {
    valid = false;
  }

  fclose(file);

  silent_logs = valid && enabled && release_silent;
}
#else
bool rezygisk_logs_silent(void) {
  return false;
}

void rezygisk_load_logging_config(void) {
}
#endif

int parse_int(const char *str) {
  int val = 0;

  char *c = (char *)str;
  while (*c) {
    if (*c > '9' || *c < '0')
      return -1;

    val = val * 10 + *c - '0';
    c++;
  }

  return val;
}

struct kernel_version parse_kversion() {
  struct utsname uts;
  if (uname(&uts) == -1) {
    PLOGE("uname");

    return (struct kernel_version) { 0 };
  }

  struct kernel_version version;
  if (sscanf(uts.release, "%hhu.%u.%u", &version.major, &version.minor, &version.patch) != 3) {
    LOGE("Failed to parse kernel version");

    return (struct kernel_version) { 0 };
  }

  return version;
}

/* INFO: Accessing /proc/.../maps will update its access time. This is detectable
           by using stat() to check when the application takes control of the
           execution of the process. However, if we do this before the fork(),
           it will update the access time of the maps file of the parent process,
           not child, making it undetectable.
*/
struct maps_info *parse_maps(const char *pid) {
  /* INFO: The character limit for a 32-bit PID is 10 */
  char path[(sizeof("/proc//maps") - 1) + 10 + 1];
  snprintf(path, sizeof(path), "/proc/%s/maps", pid);

  FILE *fp = fopen(path, "r");
  if (!fp) {
    PLOGE("Failed to open %s", path);

    return NULL;
  }

  struct maps_info *info_array = calloc(1, sizeof(struct maps_info));
  if (!info_array) {
    PLOGE("allocate memory");

    fclose(fp);

    return NULL;
  }

  size_t infos_capacity = 2;
  info_array->maps = malloc(infos_capacity * sizeof(struct map_entry));
  if (!info_array->maps) {
    PLOGE("allocate memory for maps");

    free(info_array);
    fclose(fp);

    return NULL;
  }
  info_array->length = 0;

  char line[1024];
  while (fgets(line, sizeof(line), fp) != NULL) {
    line[strlen(line) - 1] = '\0';

    uintptr_t start, end, offset;
    unsigned int dev_major, dev_minor;
    ino_t inode;
    char perms[5] = { 0 };
    int path_off;

    if (sscanf(line, "%" PRIxPTR "-%" PRIxPTR " %4s %" PRIxPTR " %x:%x %lu %n",
               &start, &end, perms, &offset, &dev_major, &dev_minor, &inode, &path_off) != 7) {
      continue;
    }

    uint8_t perms_bit = 0;
    if (perms[0] == 'r') perms_bit |= PROT_READ;
    if (perms[1] == 'w') perms_bit |= PROT_WRITE;
    if (perms[2] == 'x') perms_bit |= PROT_EXEC;

    while (isspace((unsigned char)line[path_off]))
      path_off++;

    char *path_str = strdup(line + path_off);
    if (!path_str) {
      PLOGE("allocate memory for map path");

      goto cleanup_maps;
    }

    if (info_array->length >= infos_capacity) {
      infos_capacity *= 2;
      struct map_entry *tmp_maps = realloc(info_array->maps, infos_capacity * sizeof(struct map_entry));
      if (!tmp_maps) {
        PLOGE("reallocate (extend: %zu -> %zu) memory for maps", infos_capacity / 2, infos_capacity);

        goto cleanup_maps_and_path;
      }
      info_array->maps = tmp_maps;
    }

    struct map_entry new_map = {
      .start = start,
      .end = end,
      .perms = perms_bit,
      .is_private = (perms[3] == 'p'),
      .offset = offset,
      .dev = makedev(dev_major, dev_minor),
      .inode = inode,
      .path = path_str
    };

    info_array->maps[info_array->length++] = new_map;

    continue;

    cleanup_maps_and_path:
      free(path_str);
    cleanup_maps:
      for (size_t i = 0; i < info_array->length; i++) {
        free(info_array->maps[i].path);
      }
      free(info_array->maps);
      free(info_array);

      fclose(fp);

      return NULL;
  }

  fclose(fp);

  if (info_array->length == 0) {
    LOGE("Failed to find any maps in %s", pid);

    free(info_array);

    return NULL;
  }

  /* INFO: Resize to the actual size */
  struct map_entry *tmp_maps = realloc(info_array->maps, info_array->length * sizeof(struct map_entry));
  if (!tmp_maps)
    PLOGE("reallocate (reduce: %zu -> %zu) memory for maps", infos_capacity, info_array->length);

  if (tmp_maps) info_array->maps = tmp_maps;

  return info_array;
}

void free_maps(struct maps_info *maps) {
  for (size_t i = 0; i < maps->length; i++) {
    free(maps->maps[i].path);
  }

  free(maps->maps);
  free(maps);
}
