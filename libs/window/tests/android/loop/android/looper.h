#ifndef PORTICO_TEST_ANDROID_LOOPER_H
#define PORTICO_TEST_ANDROID_LOOPER_H

typedef struct ALooper {
    int unused;
} ALooper;

enum : int { ALOOPER_POLL_ERROR = -4, ALOOPER_POLL_TIMEOUT = -3 };
ALooper *ALooper_forThread(void);
int ALooper_pollOnce(int timeout_ms, int *fd, int *events, void **data);
static inline void ALooper_wake(ALooper *looper) {}

#endif
