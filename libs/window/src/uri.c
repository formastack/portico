/* uri.c — file:// URI -> native local path conversion for file-dialog results. */

#include "uri_internal.h"

PORTICO_WINDOW_API int
portico_window_file_uri_to_path(const portico_window_file_uri_to_path_opts *opts) {
#ifdef _WIN32
    return portico_window__file_uri_to_path_target(opts, true);
#else
    return portico_window__file_uri_to_path_target(opts, false);
#endif
}
