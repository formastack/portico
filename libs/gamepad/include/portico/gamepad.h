/* Independent controller polling. A manager and its devices belong to one
 * thread. The owner polls at its simulation rate, independently of rendering. */
#ifndef PORTICO_GAMEPAD_H
#define PORTICO_GAMEPAD_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && !defined(PORTICO_GAMEPAD_STATIC)
#ifdef PORTICO_GAMEPAD_BUILDING
#define PORTICO_GAMEPAD_API __declspec(dllexport)
#else
#define PORTICO_GAMEPAD_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PORTICO_GAMEPAD_API __attribute__((visibility("default")))
#else
#define PORTICO_GAMEPAD_API
#endif

#define PORTICO_GAMEPAD_VERSION_MAJOR 0
#define PORTICO_GAMEPAD_VERSION_MINOR 0
#define PORTICO_GAMEPAD_VERSION_PATCH 11
#define PORTICO_GAMEPAD_VERSION_NUMBER                                                             \
    (((uint32_t)PORTICO_GAMEPAD_VERSION_MAJOR << 16) |                                             \
     ((uint32_t)PORTICO_GAMEPAD_VERSION_MINOR << 8) | (uint32_t)PORTICO_GAMEPAD_VERSION_PATCH)

#ifdef __cplusplus
extern "C" {
#endif
PORTICO_GAMEPAD_API void portico_gamepad_version(int *major, int *minor, int *patch);
PORTICO_GAMEPAD_API uint32_t portico_gamepad_version_number(void);
/* Return true only for an exact match with the loaded library version. */
PORTICO_GAMEPAD_API bool portico_gamepad_version_check(int major, int minor, int patch);
PORTICO_GAMEPAD_API const char *portico_gamepad_version_string(void);

typedef struct portico_gamepad_manager portico_gamepad_manager;

typedef enum portico_gamepad_button : uint32_t {
    PORTICO_GAMEPAD_SOUTH = 1u << 0,
    PORTICO_GAMEPAD_EAST = 1u << 1,
    PORTICO_GAMEPAD_WEST = 1u << 2,
    PORTICO_GAMEPAD_NORTH = 1u << 3,
    PORTICO_GAMEPAD_LEFT_SHOULDER = 1u << 4,
    PORTICO_GAMEPAD_RIGHT_SHOULDER = 1u << 5,
    PORTICO_GAMEPAD_SELECT = 1u << 6,
    PORTICO_GAMEPAD_START = 1u << 7,
    PORTICO_GAMEPAD_LEFT_STICK = 1u << 8,
    PORTICO_GAMEPAD_RIGHT_STICK = 1u << 9,
    PORTICO_GAMEPAD_UP = 1u << 10,
    PORTICO_GAMEPAD_DOWN = 1u << 11,
    PORTICO_GAMEPAD_LEFT = 1u << 12,
    PORTICO_GAMEPAD_RIGHT = 1u << 13,
    PORTICO_GAMEPAD_GUIDE = 1u << 14,
} portico_gamepad_button;

typedef struct portico_gamepad_state {
    /* Nonzero connection ID, stable across polls until disconnection.
     * A native slot reused after observed removal receives a fresh ID. */
    uint32_t id;
    /* Bitsets of portico_gamepad_button. Edges accumulate between polls.
     * A short tap can have both edges. XInput samples only the latest state. */
    uint32_t held, pressed, released;
    /* Signed sticks in [-1,1], +X right, +Y up. No deadzone policy.
     * Triggers in [0,1]. Missing controls read as zero. */
    float left_x, left_y, right_x, right_y;
    float left_trigger, right_trigger;
} portico_gamepad_state;

#define PORTICO_GAMEPAD_CAPACITY 16

typedef struct portico_gamepad_view {
    const portico_gamepad_state *states;
    size_t count;
} portico_gamepad_view;

typedef struct portico_gamepad_opts {
    /* Android requires a JavaVM* from ANativeActivity for hotplug discovery.
     * Borrowed until close. Ignored on other systems. */
    void *android_vm;
} portico_gamepad_opts;

typedef enum portico_gamepad_kind : uint32_t {
    PORTICO_GAMEPAD_KIND_GENERIC = 0,
    PORTICO_GAMEPAD_KIND_XBOX = 1,
    PORTICO_GAMEPAD_KIND_PLAYSTATION = 2,
    PORTICO_GAMEPAD_KIND_NINTENDO = 3,
} portico_gamepad_kind;

#define PORTICO_GAMEPAD_NAME_MAX 128

typedef struct portico_gamepad_info {
    uint32_t id;
    uint16_t vendor_id;
    uint16_t product_id;
    portico_gamepad_kind kind;
    bool has_rumble;
    char name[PORTICO_GAMEPAD_NAME_MAX];
} portico_gamepad_info;

typedef struct portico_gamepad_rumble_opts {
    uint32_t id;
    float low_frequency;  /* heavy motor intensity in [0, 1] */
    float high_frequency; /* light motor intensity in [0, 1] */
    uint32_t duration_ms; /* 0 stops any active rumble       */
} portico_gamepad_rumble_opts;

/* Open a manager, or return nullptr on allocation or initialization failure.
 * Desktop accepts nullptr for default options. No attached controller is fine.
 * On Linux only readable standard evdev gamepads can appear in the view. */
[[nodiscard]] PORTICO_GAMEPAD_API portico_gamepad_manager *
portico_gamepad_open(const portico_gamepad_opts *opts);

/* Obtain all current connections, up to PORTICO_GAMEPAD_CAPACITY.
 * The view remains valid until the next poll or close. A missing ID has
 * disconnected. Release all controls owned by that ID. Never rely on order. */
[[nodiscard]] PORTICO_GAMEPAD_API portico_gamepad_view
portico_gamepad_poll(portico_gamepad_manager *manager);

/* Query static device metadata for a currently connected controller ID.
 * Returns false if the manager is null, out is null, or the ID is not active. */
[[nodiscard]] PORTICO_GAMEPAD_API bool
portico_gamepad_get_info(const portico_gamepad_manager *manager, uint32_t id,
                         portico_gamepad_info *out);

/* Trigger or stop dual-motor haptic feedback on a connected controller.
 * Strengths outside [0, 1] are rejected. Returns false if unsupported or not
 * connected. Passing zero duration or zero intensities stops active rumble. */
[[nodiscard]] PORTICO_GAMEPAD_API bool
portico_gamepad_rumble(portico_gamepad_manager *manager, const portico_gamepad_rumble_opts *opts);

/* Close all input handles and release the manager. Accepts nullptr. */
PORTICO_GAMEPAD_API void portico_gamepad_close(portico_gamepad_manager *manager);

#ifdef __ANDROID__
struct AInputEvent;
/* Forward borrowed controller events on the manager thread before dispatching
 * keyboard and touch. Return true only for events consumed by the manager. */
[[nodiscard]] PORTICO_GAMEPAD_API bool
portico_gamepad_android_input(portico_gamepad_manager *manager, const struct AInputEvent *event);

/* Cancel input for all controllers on the manager thread. Keep connection
 * IDs, discard pending presses, release held buttons and neutralize axes.
 * Call from the window's on_input_cancel hook. Accepts nullptr. */
PORTICO_GAMEPAD_API void portico_gamepad_android_cancel(portico_gamepad_manager *manager);
#endif

#ifdef __cplusplus
}
#endif
#endif
