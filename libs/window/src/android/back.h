#ifndef PORTICO_WINDOW_ANDROID_BACK_H
#define PORTICO_WINDOW_ANDROID_BACK_H

#include "input/platform_input.h"
#include <android/native_activity.h>

/* Glue looper only. Suspend delivery on each input cancellation, while
 * retaining the application's preference for the next active frame. */
void android_back_init(ANativeActivity *activity, portico_window_accum *input);
void android_back_focus(bool focused);
void android_back_shutdown(void);

#endif
