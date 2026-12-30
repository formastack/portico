/* Private to each library. The public header supplies the version and visibility. */
#ifndef PORTICO_VERSION_H
#define PORTICO_VERSION_H

#define PORTICO_VERSION_STR_IMPL(x) #x
#define PORTICO_VERSION_STR(x) PORTICO_VERSION_STR_IMPL(x)

#define PORTICO_DEFINE_VERSION(prefix, PREFIX)                                                     \
    void prefix##_version(int *major, int *minor, int *patch) {                                    \
        if (major)                                                                                 \
            *major = PREFIX##_VERSION_MAJOR;                                                       \
        if (minor)                                                                                 \
            *minor = PREFIX##_VERSION_MINOR;                                                       \
        if (patch)                                                                                 \
            *patch = PREFIX##_VERSION_PATCH;                                                       \
    }                                                                                              \
    uint32_t prefix##_version_number(void) {                                                       \
        return PREFIX##_VERSION_NUMBER;                                                            \
    }                                                                                              \
    bool prefix##_version_check(int major, int minor, int patch) {                                 \
        return major == PREFIX##_VERSION_MAJOR &&                                                  \
               (minor < PREFIX##_VERSION_MINOR ||                                                  \
                (minor == PREFIX##_VERSION_MINOR && patch <= PREFIX##_VERSION_PATCH));             \
    }                                                                                              \
    const char *prefix##_version_string(void) {                                                    \
        return PORTICO_VERSION_STR(PREFIX##_VERSION_MAJOR) "." PORTICO_VERSION_STR(                \
            PREFIX##_VERSION_MINOR) "." PORTICO_VERSION_STR(PREFIX##_VERSION_PATCH);               \
    }

#endif
