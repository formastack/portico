/* Pure cross-platform file:// URI -> native path decoder (ADR-0008).
 *
 * Header-only so unit tests on any host OS can exercise both POSIX and Windows
 * normalization rules directly without conditional compilation gaps. */
#ifndef PORTICO_WINDOW_URI_INTERNAL_H
#define PORTICO_WINDOW_URI_INTERNAL_H

#include <portico/window/file_dialog.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static inline int portico_window__uri_hex_val(unsigned char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static inline bool portico_window__uri_is_ascii_alpha(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

/* Decode one byte from *cursor, advancing *cursor.
 * Returns 0 on byte decoded, 1 at NUL terminator, -3 on malformed escape / NUL byte. */
static inline int portico_window__uri_next_byte(const char **cursor, char *out) {
    const char *p = *cursor;
    if (!*p)
        return 1;
    if (*p == '%') {
        const int hi = portico_window__uri_hex_val((unsigned char)p[1]);
        if (hi < 0)
            return -3;
        const int lo = portico_window__uri_hex_val((unsigned char)p[2]);
        if (lo < 0 || (hi == 0 && lo == 0))
            return -3;
        *out = (char)((hi << 4) | lo);
        *cursor = p + 3;
        return 0;
    }
    *out = *p;
    *cursor = p + 1;
    return 0;
}

static inline bool portico_window__uri_push(char *out, size_t cap, size_t *n, char c) {
    if (*n + 1 >= cap) {
        out[*n] = '\0';
        return false;
    }
    out[(*n)++] = c;
    return true;
}

static inline int
portico_window__file_uri_to_path_target(const portico_window_file_uri_to_path_opts *opts,
                                        bool windows_paths) {
    if (!opts || !opts->uri || !opts->out_path || opts->out_cap == 0)
        return -1;
    const char *uri = opts->uri;
    char *out_path = opts->out_path;
    const size_t out_cap = opts->out_cap;
    out_path[0] = '\0';

    static const char scheme[] = "file://";
    const size_t scheme_len = sizeof scheme - 1;
    if (strncmp(uri, scheme, scheme_len) != 0)
        return -1;
    const char *p = uri + scheme_len;

    /* Authority: only the empty authority (a local path) is convertible.
     * "file://host/share" names a remote resource — refuse it rather than
     * returning a wrong local path. */
    const char *slash = strchr(p, '/');
    if (slash != p) {
        if (!slash)
            return -1; /* file:// with neither authority nor path */
        return -2;     /* non-empty authority: not a local path */
    }

    /* RFC 8089 Windows drive-letter form: "file:///C:/dir/file" (or %3A).
     * Strip the leading '/' before decoding so out_cap is checked against the
     * exact normalized Windows path length. */
    if (windows_paths) {
        const char *probe = p + 1; /* skip the leading '/' verified above */
        char drive = '\0', colon = '\0';
        if (portico_window__uri_next_byte(&probe, &drive) == 0 &&
            portico_window__uri_next_byte(&probe, &colon) == 0 &&
            portico_window__uri_is_ascii_alpha((unsigned char)drive) && colon == ':') {
            char after = '\0';
            const int rc = portico_window__uri_next_byte(&probe, &after);
            if (rc == 1 || (rc == 0 && (after == '/' || after == '\\')))
                ++p;
        }
    }

    size_t n = 0;
    for (;;) {
        char decoded = '\0';
        const int rc = portico_window__uri_next_byte(&p, &decoded);
        if (rc == 1)
            break;
        if (rc < 0) {
            out_path[0] = '\0';
            return rc;
        }
        if (windows_paths && decoded == '/')
            decoded = '\\';
        if (!portico_window__uri_push(out_path, out_cap, &n, decoded))
            return -4;
    }
    out_path[n] = '\0';
    return 0;
}

#endif /* PORTICO_WINDOW_URI_INTERNAL_H */
