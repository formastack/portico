#ifndef PORTICO_WINDOW_ANDROID_ACCESSIBILITY_H
#define PORTICO_WINDOW_ANDROID_ACCESSIBILITY_H

#include <android/native_activity.h>
#include <portico/window/host.h>

/* NativeActivity glue looper only. Shutdown uses portico_window_a11y_shutdown. */
void android_accessibility_init(ANativeActivity *activity);
void android_accessibility_update(const portico_window_ui_host *ui, float scale);

#endif
