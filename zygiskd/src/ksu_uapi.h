#ifndef KSU_UAPI_H
#define KSU_UAPI_H

#include <stdbool.h>
#include <stdint.h>

#include <sys/types.h>

#ifndef ENABLE_CUSTOM_HIDING
  #define ENABLE_CUSTOM_HIDING 0
#endif

void ksu_uapi_init(int ksu_fd, bool uses_ioctl, bool runtime_enabled);

void ksu_uapi_cleanup(void);

bool ksu_uapi_uid_granted_root(uid_t uid, bool *result);

bool ksu_uapi_uid_should_umount(uid_t uid, bool *result);

const char *ksu_uapi_status(void);

uint32_t ksu_uapi_version(void);

bool ksu_uapi_snapshot_active(void);

#endif /* KSU_UAPI_H */
