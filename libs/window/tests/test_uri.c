/* test_uri.c — portico_window_file_uri_to_path decoding contract.
 *
 * Headless: pure string transformation, no platform or portal deps.
 */

#include "optics_test.h"
#include "picker.h"
#include "uri_internal.h"
#include <portico/window/file_dialog.h>
#include <string.h>

static int uri_to_path(const char *uri, char *out_path, size_t out_cap) {
    return portico_window_file_uri_to_path(&(portico_window_file_uri_to_path_opts){
        .uri = uri,
        .out_path = out_path,
        .out_cap = out_cap,
    });
}

static int uri_to_path_target(const char *uri, char *out_path, size_t out_cap, bool windows_paths) {
    return portico_window__file_uri_to_path_target(
        &(portico_window_file_uri_to_path_opts){
            .uri = uri,
            .out_path = out_path,
            .out_cap = out_cap,
        },
        windows_paths);
}

/* Exercise both path syntaxes on every host and check the public OS dispatch. */
static void check_decodes(const char *uri, const char *posix, const char *windows) {
    char buf[512] = {};
    OT_EXPECT(uri_to_path_target(uri, buf, sizeof buf, false) == 0);
    OT_EXPECT_STR_EQ(buf, posix);
    OT_EXPECT(uri_to_path_target(uri, buf, sizeof buf, true) == 0);
    OT_EXPECT_STR_EQ(buf, windows);
    OT_EXPECT(uri_to_path(uri, buf, sizeof buf) == 0);
#ifdef _WIN32
    OT_EXPECT_STR_EQ(buf, windows);
#else
    OT_EXPECT_STR_EQ(buf, posix);
#endif
}

static void test_selection_buffers(void) {
    const char expected[] = "file:///a\0file:///b\0";
    char buf[sizeof expected];
    for (size_t cap = 1; cap <= sizeof buf; ++cap) {
        memset(buf, 'x', sizeof buf);
        size_t used = 0;
        portico_window_file_dialog_opts opts = {
            .out_path = buf, .out_cap = cap, .out_bytes_used = &used};
        picker_selection selection = {.opts = &opts, .multiple = true};
        picker_append(&selection, "file:///a");
        picker_append(&selection, "file:///b");
        int result = picker_finish(&selection);
        OT_EXPECT(used == sizeof expected - 1);
        if (cap == sizeof buf) {
            OT_EXPECT(result == 2);
            OT_EXPECT(memcmp(buf, expected, sizeof buf) == 0);
        } else {
            OT_EXPECT(result == PORTICO_WINDOW_PICK_TRUNCATED);
            OT_EXPECT(buf[0] == '\0' && buf[cap] == 'x');
        }
    }
    portico_window_file_dialog_opts opts = {.out_path = buf, .out_cap = sizeof "file:///a"};
    picker_selection single = {.opts = &opts};
    picker_append(&single, "file:///a");
    OT_EXPECT(picker_finish(&single) == 0);
    OT_EXPECT(strcmp(buf, "file:///a") == 0);
    picker_append(&single, "file:///b");
    OT_EXPECT(picker_finish(&single) == PORTICO_WINDOW_PICK_UNAVAILABLE);
}

int main(void) {
    test_selection_buffers();
    char buf[512];

    check_decodes("file:///home/user/foo.txt", "/home/user/foo.txt", "\\home\\user\\foo.txt");
    check_decodes("file:///", "/", "\\");
    check_decodes("file:///tmp", "/tmp", "\\tmp");
    check_decodes("file:///home/my%20docs/a.png", "/home/my docs/a.png", "\\home\\my docs\\a.png");
    check_decodes("file:///a%2Fb", "/a/b", "\\a\\b");
    check_decodes("file:///caf%C3%A9.png", "/café.png", "\\café.png");
    check_decodes("file:///café.png", "/café.png", "\\café.png");
    check_decodes("file:///100%25.png", "/100%.png", "\\100%.png");
    check_decodes("file:///a+b.txt", "/a+b.txt", "\\a+b.txt");

    /* Only Windows removes the slash before a drive letter. */
    check_decodes("file:///C:/Users/my%20docs/a.mp3", "/C:/Users/my docs/a.mp3",
                  "C:\\Users\\my docs\\a.mp3");
    check_decodes("file:///d%3A/music/caf%C3%A9.flac", "/d:/music/café.flac",
                  "d:\\music\\café.flac");
    check_decodes("file:///C:/", "/C:/", "C:\\");
    check_decodes("file:///C:", "/C:", "C:");
    check_decodes("file:///C%3A%2Fa", "/C:/a", "C:\\a");

    /* Non-empty authority is refused (a remote resource, not a local path). */
    OT_EXPECT(uri_to_path("file://server/share/x", buf, sizeof buf) == -2);

    /* Malformed escapes are refused, not repaired. */
    OT_EXPECT(uri_to_path("file:///a%2", buf, sizeof buf) == -3);
    OT_EXPECT(uri_to_path("file:///a%zz", buf, sizeof buf) == -3);
    OT_EXPECT(uri_to_path("file:///a%", buf, sizeof buf) == -3);

    OT_EXPECT(uri_to_path("file:///a%00b", buf, sizeof buf) == -3);

    /* Wrong scheme / missing path are refused. */
    OT_EXPECT(uri_to_path("http://example.com/x", buf, sizeof buf) == -1);
    OT_EXPECT(uri_to_path("file://host", buf, sizeof buf) == -1);

    /* Null / zero-cap arguments. */
    OT_EXPECT(portico_window_file_uri_to_path(nullptr) == -1);
    OT_EXPECT(uri_to_path(nullptr, buf, sizeof buf) == -1);
    OT_EXPECT(uri_to_path("file:///x", nullptr, 8) == -1);
    OT_EXPECT(uri_to_path("file:///x", buf, 0) == -1);

    /* Too-small output reports -4 and leaves a NUL-terminated prefix
     * (shorter than the decoded path, never unterminated). */
    OT_EXPECT(uri_to_path("file:///abcdefgh", buf, 5) == -4);
    OT_EXPECT(strlen(buf) == 4); /* cap-1 usable bytes */
    OT_EXPECT(buf[4] == '\0');

    /* Exact output capacity after stripping leading slash on Windows. */
    OT_EXPECT(uri_to_path_target("file:///C:/a", buf, 5, true) == 0);
    OT_EXPECT(strcmp(buf, "C:\\a") == 0);
    OT_EXPECT(uri_to_path_target("file:///C:/a", buf, 4, true) == -4);
    /* Malformed escapes and remote authorities remain rejected on Windows. */
    OT_EXPECT(uri_to_path_target("file:///C%zz/a", buf, sizeof buf, true) == -3);
    OT_EXPECT(uri_to_path_target("file://server/share/x", buf, sizeof buf, true) == -2);

    return OT_REPORT();
}
