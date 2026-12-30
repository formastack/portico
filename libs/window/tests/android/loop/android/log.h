#ifndef PORTICO_TEST_ANDROID_LOG_H
#define PORTICO_TEST_ANDROID_LOG_H

enum : int { ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR };

static inline int __android_log_print(int priority, const char *tag, const char *format, ...) {
    return 0;
}
#endif
