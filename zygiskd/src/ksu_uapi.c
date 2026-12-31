#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/ioctl.h>

#include "ksu_uapi.h"

#define KSU_UAPI_MAX_ENTRIES 256u
#define KSU_UAPI_REFRESH_SECONDS 2
#define KSU_UAPI_STATUS_MAX 32

struct ksu_get_info_cmd {
  uint32_t version;
  uint32_t flags;
  uint32_t features;
  uint32_t uapi_version;
};

struct ksu_get_info_legacy_cmd {
  uint32_t version;
  uint32_t flags;
  uint32_t features;
};

struct ksu_uid_policy {
  uint32_t uid;
  uint8_t allow_su;
  uint8_t umount_modules;
  uint16_t reserved;
};

struct ksu_get_uid_policy_snapshot_cmd {
  uint64_t entries;
  uint64_t generation;
  uint32_t capacity;
  uint32_t count;
  uint32_t manager_appid;
  uint8_t default_umount_modules;
  uint8_t reserved[3];
};

struct ksu_get_uid_policy_event_fd_cmd {
  uint64_t generation;
  uint32_t flags;
  uint32_t reserved;
};

struct ksu_uid_policy_event {
  uint64_t generation;
};

#define KSU_UAPI_IOCTL_GET_INFO _IOR('K', 2, struct ksu_get_info_cmd)
#define KSU_UAPI_IOCTL_GET_INFO_LEGACY _IOC(_IOC_READ, 'K', 2, 0)
#define KSU_UAPI_IOCTL_GET_UID_POLICY_SNAPSHOT _IOWR('K', 24, struct ksu_get_uid_policy_snapshot_cmd)
#define KSU_UAPI_IOCTL_GET_UID_POLICY_EVENT_FD _IOW('K', 25, struct ksu_get_uid_policy_event_fd_cmd)

/* INFO: Keep the userspace ABI layout identical to the kernel UAPI. */
typedef char ksu_uapi_check_info_size[(sizeof(struct ksu_get_info_cmd) == 16) ? 1 : -1];
typedef char ksu_uapi_check_policy_size[(sizeof(struct ksu_uid_policy) == 8) ? 1 : -1];
typedef char ksu_uapi_check_snapshot_size[(sizeof(struct ksu_get_uid_policy_snapshot_cmd) == 32) ? 1 : -1];
typedef char ksu_uapi_check_event_fd_size[(sizeof(struct ksu_get_uid_policy_event_fd_cmd) == 16) ? 1 : -1];
typedef char ksu_uapi_check_event_size[(sizeof(struct ksu_uid_policy_event) == 8) ? 1 : -1];

#if ENABLE_CUSTOM_HIDING

struct ksu_uapi_state {
  int ksu_fd;
  int event_fd;
  bool runtime_enabled;
  bool snapshot_valid;
  bool snapshot_unavailable;
  uint32_t version;
  uint32_t manager_appid;
  bool default_umount_modules;
  uint64_t generation;
  size_t entry_count;
  struct ksu_uid_policy entries[KSU_UAPI_MAX_ENTRIES];
  time_t last_attempt;
  char status[KSU_UAPI_STATUS_MAX];
};

static struct ksu_uapi_state uapi = {
  .ksu_fd = -1,
  .event_fd = -1
};

static void ksu_uapi_set_status(const char *status) {
  size_t i = 0;
  while (status[i] != '\0' && i + 1 < sizeof(uapi.status)) {
    uapi.status[i] = status[i];
    i++;
  }

  uapi.status[i] = '\0';
}

static void ksu_uapi_close_event_fd(void) {
  if (uapi.event_fd >= 0) {
    close(uapi.event_fd);
    uapi.event_fd = -1;
  }
}

static void ksu_uapi_mark_fallback(void) {
  /* INFO: Permanently fall back to the direct ioctl queries for this boot.
             The fixed cache cannot be used or the kernel refused the
             snapshot interface. */
  uapi.snapshot_unavailable = true;
  uapi.snapshot_valid = false;
  uapi.entry_count = 0;
  ksu_uapi_close_event_fd();
  ksu_uapi_set_status("v7-fallback");
}

static bool ksu_uapi_refresh_snapshot(void) {
  if (uapi.ksu_fd < 0 || uapi.snapshot_unavailable || uapi.version < 7u) {
    return false;
  }

  uapi.last_attempt = time(NULL);

  struct ksu_get_uid_policy_snapshot_cmd cmd;
  memset(&cmd, 0, sizeof(cmd));
  cmd.entries = (uint64_t)(uintptr_t)uapi.entries;
  cmd.capacity = KSU_UAPI_MAX_ENTRIES;

  if (ioctl(uapi.ksu_fd, KSU_UAPI_IOCTL_GET_UID_POLICY_SNAPSHOT, &cmd) == -1) {
    int error = errno;
    if (error == ENOSPC || error == ENOTTY || error == EINVAL || error == ENOSYS ||
        error == EOPNOTSUPP || error == EPERM || error == EACCES) {
      ksu_uapi_mark_fallback();
    } else {
      uapi.snapshot_valid = false;
    }

    return false;
  }

  if (cmd.count > KSU_UAPI_MAX_ENTRIES) {
    ksu_uapi_mark_fallback();

    return false;
  }

  uapi.generation = cmd.generation;
  uapi.manager_appid = cmd.manager_appid;
  uapi.default_umount_modules = cmd.default_umount_modules != 0;
  uapi.entry_count = (size_t)cmd.count;
  uapi.snapshot_valid = true;

  return true;
}

static void ksu_uapi_setup_event_fd(void) {
  if (uapi.ksu_fd < 0 || !uapi.snapshot_valid || uapi.event_fd >= 0) {
    return;
  }

  struct ksu_get_uid_policy_event_fd_cmd cmd;
  memset(&cmd, 0, sizeof(cmd));
  cmd.generation = uapi.generation;

  int fd = (int)ioctl(uapi.ksu_fd, KSU_UAPI_IOCTL_GET_UID_POLICY_EVENT_FD, &cmd);
  if (fd >= 0) {
    uapi.event_fd = fd;
  }
  /* INFO: Failure is non-fatal; time-based refresh covers kernels without the
             event fd ioctl. */
}

static bool ksu_uapi_ensure_snapshot(void) {
  if (uapi.ksu_fd < 0 || !uapi.runtime_enabled || uapi.snapshot_unavailable || uapi.version < 7u) {
    return false;
  }

  bool need_refresh = false;

  if (uapi.event_fd >= 0) {
    struct pollfd pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.fd = uapi.event_fd;
    pfd.events = POLLIN;

    int poll_result = poll(&pfd, 1, 0);
    if (poll_result > 0) {
      if ((pfd.revents & POLLIN) != 0) {
        struct ksu_uid_policy_event event;
        ssize_t nread = read(uapi.event_fd, &event, sizeof(event));
        if (nread == (ssize_t)sizeof(event)) {
          need_refresh = true;
        } else if (nread >= 0) {
          /* INFO: EOF or a short read leaves the event stream out of sync. */
          ksu_uapi_close_event_fd();
          need_refresh = true;
        } else if (errno != EAGAIN && errno != EINTR) {
          ksu_uapi_close_event_fd();
        }
      }

      if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        ksu_uapi_close_event_fd();
      }
    } else if (poll_result < 0 && errno != EINTR) {
      ksu_uapi_close_event_fd();
    }
  }

  if (!need_refresh && uapi.event_fd < 0) {
    time_t now = time(NULL);
    if (now < uapi.last_attempt || (now - uapi.last_attempt) >= KSU_UAPI_REFRESH_SECONDS) {
      need_refresh = true;
    }
  } else if (!need_refresh && !uapi.snapshot_valid) {
    time_t now = time(NULL);
    if (now >= uapi.last_attempt && (now - uapi.last_attempt) < KSU_UAPI_REFRESH_SECONDS) {
      return false;
    }

    need_refresh = true;
  }

  if (!need_refresh) {
    return uapi.snapshot_valid;
  }

  return ksu_uapi_refresh_snapshot();
}

void ksu_uapi_init(int ksu_fd, bool uses_ioctl, bool runtime_enabled) {
  ksu_uapi_cleanup();

  memset(&uapi, 0, sizeof(uapi));
  uapi.ksu_fd = ksu_fd;
  uapi.event_fd = -1;
  uapi.runtime_enabled = runtime_enabled;

  if (!uses_ioctl || ksu_fd < 0) {
    uapi.ksu_fd = -1;
    ksu_uapi_set_status("prctl-fallback");

    return;
  }

  struct ksu_get_info_cmd info;
  memset(&info, 0, sizeof(info));

  if (ioctl(ksu_fd, KSU_UAPI_IOCTL_GET_INFO, &info) == 0) {
    uapi.version = info.uapi_version;

    if (!runtime_enabled || info.uapi_version < 7) {
      int written = snprintf(uapi.status, sizeof(uapi.status), "v%" PRIu32 "-direct", info.uapi_version);
      if (written < 0) {
        uapi.status[0] = '\0';
      }

      return;
    }

    if (!ksu_uapi_refresh_snapshot()) {
      ksu_uapi_mark_fallback();

      return;
    }

    ksu_uapi_setup_event_fd();
    ksu_uapi_set_status("v7-snapshot");

    return;
  }

  struct ksu_get_info_legacy_cmd legacy_info;
  memset(&legacy_info, 0, sizeof(legacy_info));

  if (ioctl(ksu_fd, KSU_UAPI_IOCTL_GET_INFO_LEGACY, &legacy_info) == 0) {
    uapi.version = 0;
    ksu_uapi_set_status("legacy-ioctl");

    return;
  }

  ksu_uapi_set_status("ioctl-fallback");
}

void ksu_uapi_cleanup(void) {
  ksu_uapi_close_event_fd();
  memset(&uapi, 0, sizeof(uapi));
  uapi.ksu_fd = -1;
  uapi.event_fd = -1;
}

static const struct ksu_uid_policy *ksu_uapi_find_entry(uint32_t uid) {
  for (size_t i = 0; i < uapi.entry_count; i++) {
    if (uapi.entries[i].uid == uid) {
      return &uapi.entries[i];
    }
  }

  return NULL;
}

static bool ksu_uapi_is_manager_uid(uint32_t uid) {
  if (uapi.manager_appid == 0xFFFFFFFFu) {
    return false;
  }

  return (uid % 100000u) == uapi.manager_appid || uid == uapi.manager_appid;
}

static bool ksu_uapi_snapshot_eligible(uint32_t uid) {
  /* INFO: KernelSU applies extra shell/allow_shell and system-UID rules in its
             direct queries that are not represented in the snapshot. Let the
             direct ioctl answer every non-app UID, the manager, and the
             reserved app profile UID. */
  if (uid < 10000u) {
    return false;
  }

  if (ksu_uapi_is_manager_uid(uid)) {
    return false;
  }

  return uid != 9999u && (uid % 100000u) != 9999u;
}

bool ksu_uapi_uid_granted_root(uid_t uid, bool *result) {
  if (result == NULL || !ksu_uapi_ensure_snapshot()) {
    return false;
  }

  uint32_t full_uid = (uint32_t)uid;
  if (!ksu_uapi_snapshot_eligible(full_uid)) {
    return false;
  }

  /* INFO: The snapshot does not expose the default profile's allow_su value.
             Unrecorded UIDs fall back to the direct ioctl. */
  const struct ksu_uid_policy *entry = ksu_uapi_find_entry(full_uid);
  if (entry == NULL) {
    return false;
  }

  *result = entry->allow_su != 0;

  return true;
}

bool ksu_uapi_uid_should_umount(uid_t uid, bool *result) {
  if (result == NULL || !ksu_uapi_ensure_snapshot()) {
    return false;
  }

  uint32_t full_uid = (uint32_t)uid;
  if (!ksu_uapi_snapshot_eligible(full_uid)) {
    return false;
  }

  const struct ksu_uid_policy *entry = ksu_uapi_find_entry(full_uid);
  if (entry != NULL) {
    *result = entry->umount_modules != 0;

    return true;
  }

  /* INFO: Unrecorded app UIDs use the kernel's default non-root profile. */
  *result = uapi.default_umount_modules;

  return true;
}

const char *ksu_uapi_status(void) {
  if (uapi.status[0] == '\0') {
    return "unavailable";
  }

  return uapi.status;
}

uint32_t ksu_uapi_version(void) {
  return uapi.version;
}

bool ksu_uapi_snapshot_active(void) {
  return uapi.runtime_enabled && uapi.snapshot_valid && uapi.event_fd >= 0;
}

#else

void ksu_uapi_init(int ksu_fd, bool uses_ioctl, bool runtime_enabled) {
  (void)ksu_fd;
  (void)uses_ioctl;
  (void)runtime_enabled;
}

void ksu_uapi_cleanup(void) {
}

bool ksu_uapi_uid_granted_root(uid_t uid, bool *result) {
  (void)uid;
  (void)result;

  return false;
}

bool ksu_uapi_uid_should_umount(uid_t uid, bool *result) {
  (void)uid;
  (void)result;

  return false;
}

const char *ksu_uapi_status(void) {
  return "disabled";
}

uint32_t ksu_uapi_version(void) {
  return 0;
}

bool ksu_uapi_snapshot_active(void) {
  return false;
}

#endif /* ENABLE_CUSTOM_HIDING */
