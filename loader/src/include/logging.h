#ifndef LOGGING_H
#define LOGGING_H

#include <errno.h>
#include <string.h>

#include <android/log.h>

#include "misc.h"

#ifndef ENABLE_CUSTOM_HIDING
  #define ENABLE_CUSTOM_HIDING 0
#endif

#ifndef LOG_TAG
  #define LOG_TAG "core" LP_SELECT("32", "64")
#endif

bool rezygisk_logs_silent(void);

void rezygisk_load_logging_config(void);

#ifndef NDEBUG
  #define LOGD(...)                                              \
    do {                                                         \
      if (!rezygisk_logs_silent())                               \
        __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__); \
    } while (0)
  #define LOGV(...)                                              \
    do {                                                         \
      if (!rezygisk_logs_silent())                               \
        __android_log_print(ANDROID_LOG_VERBOSE, LOG_TAG, __VA_ARGS__); \
    } while (0)
#else
  #define LOGD(...)
  #define LOGV(...)
#endif

#define LOGI(...)                                                       \
  do {                                                                  \
    if (!rezygisk_logs_silent())                                        \
      __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__);      \
  } while (0)
#define LOGW(...)                                                       \
  do {                                                                  \
    if (!rezygisk_logs_silent())                                        \
      __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__);      \
  } while (0)
#define LOGE(...)                                                       \
  do {                                                                  \
    if (!rezygisk_logs_silent())                                        \
      __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__);     \
  } while (0)
#define LOGF(...)                                                       \
  do {                                                                  \
    if (!rezygisk_logs_silent())                                        \
      __android_log_print(ANDROID_LOG_FATAL, LOG_TAG, __VA_ARGS__);     \
  } while (0)
#define PLOGE(fmt, args...) LOGE(fmt " failed with %d: %s", ##args, errno, strerror(errno))

#endif /* LOGGING_H */
