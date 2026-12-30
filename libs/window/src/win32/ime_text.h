/* IMM32 reports UTF-16 code-unit offsets. Portico exposes UTF-8 byte
 * offsets into the retained prefix of the composition. */
#ifndef PORTICO_WINDOW_WIN32_IME_TEXT_H
#define PORTICO_WINDOW_WIN32_IME_TEXT_H

#include <stdint.h>
#include <windows.h>

[[nodiscard]] static inline uint32_t w32_preedit_offset(const WCHAR *text, int count, LONG offset,
                                                        size_t retained) {
    if (offset < 0 || offset >= count)
        return (uint32_t)retained;
    /* Converting an isolated high surrogate would count a replacement
     * character and place the caret inside the UTF-8 scalar. */
    if (offset > 0 && IS_SURROGATE_PAIR(text[offset - 1], text[offset]))
        --offset;
    if (!offset)
        return 0;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, offset, nullptr, 0, nullptr, nullptr);
    return (uint32_t)((size_t)bytes < retained ? (size_t)bytes : retained);
}

#endif
