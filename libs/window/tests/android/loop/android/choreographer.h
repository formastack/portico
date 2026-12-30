#ifndef PORTICO_TEST_ANDROID_CHOREOGRAPHER_H
#define PORTICO_TEST_ANDROID_CHOREOGRAPHER_H

#include <stdint.h>

typedef struct AChoreographer {
    void (*pulse)(int64_t, void *);
    void *user;
} AChoreographer;

AChoreographer *AChoreographer_getInstance(void);
void AChoreographer_postFrameCallback64(AChoreographer *clock, void (*pulse)(int64_t, void *),
                                        void *user);

#endif
