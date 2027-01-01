/* AppKit view, native events, NSTextInputClient and window delegate. */
#include "cocoa/internal.h"

/* ------------------------------------------------------------------ */
/*  Pointer                                                            */
/* ------------------------------------------------------------------ */

/* NSEvent buttonNumber (0 = left, 1 = right, 2 = middle) → ui mouse
 * index, via the shared portico_window_pointer_button layer (platform_input.h).
 * Buttons ≥ 3 (X1/X2/…) return -1 and the event is dropped, as
 * wayland/seat.c does for unknown evdev codes. */
static int mouse_index_from_event(NSEvent *event) {
    portico_window_pointer_button b;
    switch ([event buttonNumber]) {
    case 0:
        b = PORTICO_WINDOW_POINTER_BUTTON_LEFT;
        break;
    case 1:
        b = PORTICO_WINDOW_POINTER_BUTTON_RIGHT;
        break;
    case 2:
        b = PORTICO_WINDOW_POINTER_BUTTON_MIDDLE;
        break;
    case 3:
        b = PORTICO_WINDOW_POINTER_BUTTON_BACK;
        break;
    case 4:
        b = PORTICO_WINDOW_POINTER_BUTTON_FORWARD;
        break;
    default:
        b = PORTICO_WINDOW_POINTER_BUTTON_UNKNOWN;
        break;
    }
    return portico_window_pointer_button_index(b);
}

static void cocoa_release_pointer_lock(PorticoWindowPlatform *pl) {
    if (!pl || !pl->pointer_locked)
        return;
    pl->pointer_locked = false;
    CGAssociateMouseAndMouseCursorPosition(true);
    cocoa_apply_cursor(portico_window_cursor_current());
}

PORTICO_WINDOW_API bool portico_window_set_pointer_lock(bool locked) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!locked) {
        cocoa_release_pointer_lock(pl);
        return true;
    }
    if (!pl || !pl->window || ![pl->window isKeyWindow])
        return false;
    if (pl->pointer_locked)
        return true;
    if (CGAssociateMouseAndMouseCursorPosition(false) != kCGErrorSuccess)
        return false;
    pl->pointer_locked = true;
    if (pl->transparent_cursor)
        [pl->transparent_cursor set];
    return true;
}

PORTICO_WINDOW_API bool portico_window_pointer_locked(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    return pl && pl->pointer_locked;
}

static void update_cursor_pos(PorticoWindowPlatform *pl, NSEvent *event) {
    if (!pl->view)
        return;
    if (pl->pointer_locked) {
        CGFloat dx = [event deltaX], dy = [event deltaY];
        if (dx != 0.0 || dy != 0.0)
            portico_window_emit_pointer_delta((double)dx, (double)dy);
        return;
    }
    /* The view is flipped (isFlipped == YES), so the converted point is
     * already in ui's top-left-origin UI space — no Y inversion. */
    NSPoint p = [pl->view convertPoint:[event locationInWindow] fromView:nil];
    portico_window_emit_pointer(&pl->acc, PORTICO_WINDOW_EVENT_POINTER_MOVE, p.x, p.y);
}

static void mouse_button(PorticoWindowPlatform *pl, NSEvent *event, bool down) {
    int i = mouse_index_from_event(event);
    if (i < 0)
        return;
    portico_window_emit_button(&pl->acc, (portico_window_event_button){.x = (float)pl->acc.cx,
                                                                       .y = (float)pl->acc.cy,
                                                                       .button = i,
                                                                       .pressed = down});
}

/* ------------------------------------------------------------------ */
/*  Keyboard (NSEvent → key id, ADR-0202)                              */
/* ------------------------------------------------------------------ */

/* The shared keymap's key codes are HIToolbox's. */
static_assert(PORTICO_WINDOW_MAC_RETURN == kVK_Return, "kVK_Return");
static_assert(PORTICO_WINDOW_MAC_TAB == kVK_Tab, "kVK_Tab");
static_assert(PORTICO_WINDOW_MAC_DELETE == kVK_Delete, "kVK_Delete");
static_assert(PORTICO_WINDOW_MAC_ESCAPE == kVK_Escape, "kVK_Escape");
static_assert(PORTICO_WINDOW_MAC_KEYPAD_ENTER == kVK_ANSI_KeypadEnter, "kVK_ANSI_KeypadEnter");
static_assert(PORTICO_WINDOW_MAC_HOME == kVK_Home, "kVK_Home");
static_assert(PORTICO_WINDOW_MAC_FORWARD_DELETE == kVK_ForwardDelete, "kVK_ForwardDelete");
static_assert(PORTICO_WINDOW_MAC_END == kVK_End, "kVK_End");
static_assert(PORTICO_WINDOW_MAC_LEFT == kVK_LeftArrow, "kVK_LeftArrow");
static_assert(PORTICO_WINDOW_MAC_RIGHT == kVK_RightArrow, "kVK_RightArrow");
static_assert(PORTICO_WINDOW_MAC_DOWN == kVK_DownArrow, "kVK_DownArrow");
static_assert(PORTICO_WINDOW_MAC_UP == kVK_UpArrow, "kVK_UpArrow");
static_assert(PORTICO_WINDOW_MAC_F1 == kVK_F1, "kVK_F1");
static_assert(PORTICO_WINDOW_MAC_F2 == kVK_F2, "kVK_F2");
static_assert(PORTICO_WINDOW_MAC_F3 == kVK_F3, "kVK_F3");
static_assert(PORTICO_WINDOW_MAC_F4 == kVK_F4, "kVK_F4");
static_assert(PORTICO_WINDOW_MAC_F5 == kVK_F5, "kVK_F5");
static_assert(PORTICO_WINDOW_MAC_F6 == kVK_F6, "kVK_F6");
static_assert(PORTICO_WINDOW_MAC_F7 == kVK_F7, "kVK_F7");
static_assert(PORTICO_WINDOW_MAC_F8 == kVK_F8, "kVK_F8");
static_assert(PORTICO_WINDOW_MAC_F9 == kVK_F9, "kVK_F9");
static_assert(PORTICO_WINDOW_MAC_F10 == kVK_F10, "kVK_F10");
static_assert(PORTICO_WINDOW_MAC_F11 == kVK_F11, "kVK_F11");
static_assert(PORTICO_WINDOW_MAC_F12 == kVK_F12, "kVK_F12");

/* The key id of `event`: the shared keymap decides from the hardware key code
 * and the key's character with no modifiers at all in the active layout.
 * charactersIgnoringModifiers is not that — it keeps Shift, so Shift+A would
 * read as 'A' on press and, if Shift is released first, 'a' on release. */
static int key_id(NSEvent *event) {
    NSString *chars = [event charactersByApplyingModifiers:0];
    uint32_t c = ([chars length] == 1) ? (uint32_t)[chars characterAtIndex:0] : 0;
    return portico_window_key_from_mac((uint32_t)[event keyCode], c);
}

/* ------------------------------------------------------------------ */
/*  View — input, IME (NSTextInputClient), CAMetalLayer backing         */
/* ------------------------------------------------------------------ */

@implementation PorticoWindowView

- (instancetype)initWithFrame:(NSRect)frame platform:(PorticoWindowPlatform *)pl {
    self = [super initWithFrame:frame];
    if (self) {
        _platform = pl;
        _selected_in_marked = NSMakeRange(NSNotFound, 0);
        /* Layer-backed by CAMetalLayer (makeBackingLayer below). */
        [self setWantsLayer:YES];
        [self registerForDraggedTypes:@[ NSPasteboardTypeString, NSPasteboardTypeFileURL ]];
        NSTrackingAreaOptions opts = NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                     NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect |
                                     NSTrackingCursorUpdate;
        [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                           options:opts
                                                             owner:self
                                                          userInfo:nil]];
    }
    return self;
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    if (_platform)
        _platform->drag_inside = true;
    return [self draggingUpdated:sender];
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    if (!_platform || !_platform->ui || !_platform->ui->drop)
        return NSDragOperationNone;
    return [sender draggingSourceOperationMask] & NSDragOperationCopy;
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    if (_platform)
        _platform->drag_inside = false;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    if (_platform)
        _platform->drag_inside = false;
    if ([self draggingUpdated:sender] != NSDragOperationCopy)
        return NO;
    NSPasteboard *pboard = [sender draggingPasteboard];
    NSPoint loc = [self convertPoint:[sender draggingLocation] fromView:nil];
    portico_window_point drop_pos = (portico_window_point){(float)loc.x, (float)loc.y};

    if ([[pboard types] containsObject:NSPasteboardTypeString]) {
        NSString *str = [pboard stringForType:NSPasteboardTypeString];
        if (str) {
            const char *utf8 = [str UTF8String];
            if (utf8 && *utf8) {
                portico_window__ui_drop(_platform->ui, utf8, strlen(utf8), drop_pos);
                return YES;
            }
        }
    }

    if ([[pboard types] containsObject:NSPasteboardTypeFileURL]) {
        NSURL *fileURL = [NSURL URLFromPasteboard:pboard];
        if (fileURL) {
            NSString *path = [fileURL path];
            if (path) {
                const char *utf8 = [path UTF8String];
                if (utf8 && *utf8) {
                    portico_window__ui_drop(_platform->ui, utf8, strlen(utf8), drop_pos);
                    return YES;
                }
            }
        }
    }
    return NO;
}

- (NSDragOperation)draggingSession:(NSDraggingSession *)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    (void)session;
    (void)context;
    return _platform ? portico_window_drag_offer(cocoa_drag_actions, _platform->drag_source.actions)
                     : NSDragOperationNone;
}

- (void)draggingSession:(NSDraggingSession *)session
           endedAtPoint:(NSPoint)screenPoint
              operation:(NSDragOperation)operation {
    (void)session;
    (void)screenPoint;
    if (_platform && _platform->drag_active) {
        const portico_window_drag drag = _platform->drag_source;
        _platform->drag_source = (portico_window_drag){};
        _platform->drag_active = false;
        portico_window_drag_complete(cocoa_drag_actions, drag, (uint32_t)operation);
    }
}

- (BOOL)isFlipped {
    /* ui's UI space is top-left-origin; flipping the view keeps input
     * coordinates and portico_ui_caret_rect in the same space as view bounds. */
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (CALayer *)makeBackingLayer {
    return [CAMetalLayer layer];
}

/* contentsScale + drawableSize in *device* pixels; the Metal content buffer is
 * sized to match drawableSize. Safe to call before the view has a window. */
- (void)porticoUpdateMetalLayer {
    CALayer *layer = [self layer];
    if (![layer isKindOfClass:[CAMetalLayer class]])
        return;
    CAMetalLayer *metal = (CAMetalLayer *)layer;
    NSRect backing = [self convertRectToBacking:[self bounds]];
    if (backing.size.width < 1 || backing.size.height < 1)
        return;
    CGFloat factor = [self window] ? [[self window] backingScaleFactor] : 1.0;
    if (factor <= 0.0)
        factor = 1.0;
    [metal setContentsScale:factor];
    [metal setDrawableSize:backing.size];
}

/* --- Tracking / pointer ------------------------------------------- */

- (void)cursorUpdate:(NSEvent *)event {
    (void)event;
    if (_platform) {
        _platform->cursor_inside = true;
        cocoa_apply_cursor(portico_window_cursor_current());
    }
}

- (void)mouseEntered:(NSEvent *)event {
    if (!_platform)
        return;
    update_cursor_pos(_platform, event);
    _platform->cursor_inside = true;
    cocoa_apply_cursor(portico_window_cursor_current());
}

- (void)mouseExited:(NSEvent *)event {
    (void)event;
    if (!_platform)
        return;
    _platform->cursor_inside = false;
    [[NSCursor arrowCursor] set];
    portico_window_emit_pointer(&_platform->acc, PORTICO_WINDOW_EVENT_POINTER_LEAVE, -100000.0,
                                -100000.0);
}

- (void)mouseMoved:(NSEvent *)event {
    if (_platform)
        update_cursor_pos(_platform, event);
}
- (void)mouseDragged:(NSEvent *)event {
    if (_platform)
        update_cursor_pos(_platform, event);
}
- (void)rightMouseDragged:(NSEvent *)event {
    if (_platform)
        update_cursor_pos(_platform, event);
}
- (void)otherMouseDragged:(NSEvent *)event {
    if (_platform)
        update_cursor_pos(_platform, event);
}

- (void)mouseDown:(NSEvent *)event {
    if (_platform) {
        update_cursor_pos(_platform, event);
        mouse_button(_platform, event, true);
    }
}
- (void)mouseUp:(NSEvent *)event {
    if (_platform) {
        update_cursor_pos(_platform, event);
        mouse_button(_platform, event, false);
    }
}
- (void)rightMouseDown:(NSEvent *)event {
    if (_platform) {
        update_cursor_pos(_platform, event);
        mouse_button(_platform, event, true);
    }
}
- (void)rightMouseUp:(NSEvent *)event {
    if (_platform) {
        update_cursor_pos(_platform, event);
        mouse_button(_platform, event, false);
    }
}
- (void)otherMouseDown:(NSEvent *)event {
    if (_platform) {
        update_cursor_pos(_platform, event);
        mouse_button(_platform, event, true);
    }
}
- (void)otherMouseUp:(NSEvent *)event {
    if (_platform) {
        update_cursor_pos(_platform, event);
        mouse_button(_platform, event, false);
    }
}

/* Scroll: two distinct channels. Trackpads (and Magic Mice) deliver precise
 * deltas in points — those land in portico_window_input.scroll_pixels_* so widgets do
 * not multiply finger motion by a line factor. Classic wheel mice deliver
 * line-step deltas — those land in scroll_x/y. Both follow the same sign
 * convention ui uses on Wayland (wheel-down / content-down is negative);
 * NSEvent deltas already honour the user's natural-scrolling preference, so
 * they are passed through un-inverted. Momentum phases arrive as precise
 * deltas and are passed through like any other trackpad motion. */
- (void)scrollWheel:(NSEvent *)event {
    if (!_platform)
        return;
    if ([event hasPreciseScrollingDeltas]) {
        portico_window_emit_scroll(&_platform->acc, [event scrollingDeltaX],
                                   [event scrollingDeltaY], true);
    } else {
        portico_window_emit_scroll(&_platform->acc, [event deltaX], [event deltaY], false);
    }
    (void)[event momentumPhase]; /* momentum is precise-delta traffic; handled above */
}

/* --- Keyboard ------------------------------------------------------ */

/* Manual key processing for events the IME is not composing over: the key id
 * from the shared keymap (key_id), and plain text from characters. skipText is set when the
 * input context already delivered this key's text via insertText: — the key
 * event still goes to ui (Wayland parity: a plain letter is both a key
 * event AND text), but the text must not be appended twice. */
- (void)porticoHandleKey:(NSEvent *)event skipText:(BOOL)skipText {
    PorticoWindowPlatform *pl = _platform;
    if (!pl)
        return;

    int fk = key_id(event);
    portico_window_scancode sc = portico_window_scancode_from_mac((uint32_t)[event keyCode]);
    if (fk || sc != PORTICO_WINDOW_SCANCODE_NONE)
        portico_window_emit_key_physical(&pl->acc, fk, sc, true, [event isARepeat]);

    /* Committed text, only when the input context did not already deliver
     * it and no Command / Control chord is down (otherwise Cmd+C would
     * insert "c"). Control characters (Return "\r", Tab "\t", DEL 0x7f)
     * are not text — the shared portico_window_cp_is_text predicate, so all three
     * backends agree. */
    NSEventModifierFlags mods = [event modifierFlags];
    if (skipText || (mods & (NSEventModifierFlagCommand | NSEventModifierFlagControl)))
        return;
    NSString *chars = [event characters];
    if ([chars length] > 0) {
        unichar c0 = [chars characterAtIndex:0];
        if (portico_window_cp_is_text(c0)) {
            const char *utf8 = [chars UTF8String];
            if (utf8)
                portico_window_emit_text(&pl->acc, utf8, strlen(utf8));
        }
    }
}

- (void)keyDown:(NSEvent *)event {
    PorticoWindowPlatform *pl = _platform;
    if (!pl)
        return;
    _ime_delivered_this_event = false;
    BOOL was_composing = [self hasMarkedText];
    /* Route through the input context so IMEs can start/update a
     * composition; the NSTextInputClient callbacks below fire synchronously
     * from inside this call. While a composition is active (running, or
     * just started/committed by this very key) the IME owns the key stream
     * — candidate-window navigation keys must not reach ui. */
    [[self inputContext] handleEvent:event];
    if (was_composing || [self hasMarkedText])
        return;
    [self porticoHandleKey:event skipText:_ime_delivered_this_event];
}

- (void)keyUp:(NSEvent *)event {
    /* The input context sees the release first — some IMEs track key-up
     * state. Then report the release edge to ui: the keyboard contract
     * (platform_internal.h) requires both edges for every reported key,
     * with the same id the press had (key_id reads no modifier state).
     * Repeat is always false on release. */
    [[self inputContext] handleEvent:event];
    PorticoWindowPlatform *pl = _platform;
    if (!pl)
        return;
    int fk = key_id(event);
    portico_window_scancode sc = portico_window_scancode_from_mac((uint32_t)[event keyCode]);
    if (fk || sc != PORTICO_WINDOW_SCANCODE_NONE)
        portico_window_emit_key_physical(&pl->acc, fk, sc, false, false);
}

- (void)flagsChanged:(NSEvent *)event {
    PorticoWindowPlatform *pl = _platform;
    if (!pl)
        return;
    NSEventModifierFlags f = [event modifierFlags];
    uint32_t m = 0;
    if (f & NSEventModifierFlagShift)
        m |= PORTICO_WINDOW_MOD_SHIFT;
    if (f & NSEventModifierFlagControl)
        m |= PORTICO_WINDOW_MOD_CTRL;
    if (f & NSEventModifierFlagOption)
        m |= PORTICO_WINDOW_MOD_ALT;
    if (f & NSEventModifierFlagCommand)
        m |= PORTICO_WINDOW_MOD_SUPER;
    portico_window_emit_modifiers(&pl->acc, m);
    portico_window_scancode sc = portico_window_scancode_from_mac((uint32_t)[event keyCode]);
    if (sc != PORTICO_WINDOW_SCANCODE_NONE) {
        bool down = false;
        switch (sc) {
        case PORTICO_WINDOW_SCANCODE_SHIFT_LEFT:
        case PORTICO_WINDOW_SCANCODE_SHIFT_RIGHT:
            down = (m & PORTICO_WINDOW_MOD_SHIFT) != 0;
            break;
        case PORTICO_WINDOW_SCANCODE_CONTROL_LEFT:
        case PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT:
            down = (m & PORTICO_WINDOW_MOD_CTRL) != 0;
            break;
        case PORTICO_WINDOW_SCANCODE_ALT_LEFT:
        case PORTICO_WINDOW_SCANCODE_ALT_RIGHT:
            down = (m & PORTICO_WINDOW_MOD_ALT) != 0;
            break;
        case PORTICO_WINDOW_SCANCODE_META_LEFT:
        case PORTICO_WINDOW_SCANCODE_META_RIGHT:
            down = (m & PORTICO_WINDOW_MOD_SUPER) != 0;
            break;
        default:
            break;
        }
        portico_window_emit_key_physical(&pl->acc, 0, sc, down, false);
    }
}

/* --- NSTextInputClient (IME) --------------------------------------- */

/* Byte offset of character index `loc` in `s` (UTF-8), for preedit_cursor /
 * preedit_sel_*. */
static uint32_t utf8_byte_offset(NSString *s, NSUInteger loc) {
    if (loc > [s length])
        loc = [s length];
    return (uint32_t)[[s substringToIndex:loc] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
}

- (void)opticsUnmark {
    _marked_text = nil;
    _selected_in_marked = NSMakeRange(NSNotFound, 0);
    if (_platform)
        portico_window_emit_preedit(&_platform->acc, (portico_window_event_preedit){.utf8 = ""});
}

- (void)insertText:(id)string replacementRange:(NSRange)replacementRange {
    (void)replacementRange; /* ui textfields own the buffer; the IME commit
                             * is plain inserted text from our side          */
    PorticoWindowPlatform *pl = _platform;
    if (!pl)
        return;
    NSString *s = [string isKindOfClass:[NSAttributedString class]] ? [string string] : string;
    if (![s isKindOfClass:[NSString class]] || [s length] == 0)
        return;
    /* A commit ends any in-flight composition. */
    [self opticsUnmark];
    const char *utf8 = [s UTF8String];
    if (utf8)
        portico_window_emit_text(&pl->acc, utf8, strlen(utf8));
    _ime_delivered_this_event = true;
}

- (void)setMarkedText:(id)string
        selectedRange:(NSRange)selectedRange
     replacementRange:(NSRange)replacementRange {
    (void)replacementRange;
    PorticoWindowPlatform *pl = _platform;
    if (!pl)
        return;
    NSString *s = [string isKindOfClass:[NSAttributedString class]] ? [string string] : string;
    if (![s isKindOfClass:[NSString class]] || [s length] == 0) {
        [self opticsUnmark];
        _ime_delivered_this_event = true;
        return;
    }
    _marked_text = [s copy];

    char pre[PORTICO_WINDOW_PREEDIT_MAX];
    const char *utf8 = [_marked_text UTF8String];
    if (utf8) {
        /* boundary-aware copy: a raw byte cap could split a multi-byte
         * sequence at PORTICO_WINDOW_PREEDIT_MAX and hand ui invalid UTF-8. */
        portico_window_utf8_copy(pre, sizeof pre, utf8);
    } else {
        pre[0] = '\0';
    }

    NSUInteger loc = selectedRange.location;
    NSUInteger len = selectedRange.length;
    if (loc == NSNotFound || loc > [_marked_text length]) {
        loc = [_marked_text length];
        len = 0;
    }
    if (len > [_marked_text length] - loc)
        len = [_marked_text length] - loc;
    _selected_in_marked = NSMakeRange(loc, len);
    /* The preedit buffer caps at PORTICO_WINDOW_PREEDIT_MAX - 1 bytes; portico_window_emit_preedit
     * truncates on a code-point boundary and clamps the offsets to match. */
    const uint32_t cursor = utf8_byte_offset(_marked_text, loc);
    portico_window_emit_preedit(&pl->acc, (portico_window_event_preedit){
                                              .utf8 = pre,
                                              .cursor = cursor,
                                              .sel_lo = cursor,
                                              .sel_hi = utf8_byte_offset(_marked_text, loc + len)});
    _ime_delivered_this_event = true;
}

- (void)unmarkText {
    [self opticsUnmark];
}

- (BOOL)hasMarkedText {
    return [_marked_text length] > 0;
}

- (NSRange)markedRange {
    if ([_marked_text length] > 0)
        return NSMakeRange(0, [_marked_text length]);
    return NSMakeRange(NSNotFound, 0);
}

- (NSRange)selectedRange {
    if ([_marked_text length] > 0)
        return _selected_in_marked;
    /* ui exposes no app-level selection through this seam. */
    return NSMakeRange(NSNotFound, 0);
}

- (NSArray *)validAttributesForMarkedText {
    return @[];
}

- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range
                                                actualRange:(NSRangePointer)actualRange {
    /* ui owns the text buffer; we cannot hand out attributed substrings.
     * Returning nil is documented ("could not extract") and IMEs cope. */
    (void)range;
    if (actualRange)
        *actualRange = NSMakeRange(NSNotFound, 0);
    return nil;
}

- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    /* ui has no point→text-index seam; 0 is a safe, in-range answer. */
    (void)point;
    return 0;
}

/* IME candidate-window anchor. portico_ui_caret_rect is in view (UI) coordinates
 * — the view is flipped, so no Y inversion. convertRectToScreen: returns
 * global screen coordinates (bottom-left origin), which is exactly the
 * coordinate system this method must answer in; the flip is subsumed by the
 * conversion chain. */
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange {
    if (actualRange)
        *actualRange = range;
    PorticoWindowPlatform *pl = _platform;
    if (!pl || !pl->ui || ![self window])
        return NSZeroRect;
    portico_window_rect caret = pl->ui_frame.text.caret;
    if (caret.w <= 0.0f)
        return NSZeroRect;
    NSRect r = NSMakeRect(caret.x, caret.y, caret.w, caret.h);
    r = [self convertRect:r toView:nil];
    r = [[self window] convertRectToScreen:r];
    return r;
}

/* Swallow unhandled action selectors (moveLeft:, deleteBackward:, …) so
 * AppKit does not beep for keys ui already consumed through portico_window_input. */
- (void)doCommandBySelector:(SEL)selector {
    (void)selector;
}

@end

/* ------------------------------------------------------------------ */
/*  Window delegate                                                    */
/* ------------------------------------------------------------------ */

@implementation PorticoWindowDelegate

- (instancetype)initWithPlatform:(PorticoWindowPlatform *)pl {
    self = [super init];
    if (self)
        _platform = pl;
    return self;
}

- (BOOL)windowShouldClose:(NSWindow *)sender {
    (void)sender;
    if (_platform) {
        portico_window_emit_close();
        _platform->running = false;
    }
    return NO; /* teardown happens on the portico_window_run_cocoa exit path */
}

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    PorticoWindowPlatform *pl = _platform;
    if (!pl || !pl->view)
        return;
    NSSize s = [pl->view bounds].size;
    int w = (int)s.width;
    int h = (int)s.height;
    if (w > 0 && h > 0 && (w != pl->width || h != pl->height)) {
        pl->width = w;
        pl->height = h;
        pl->resized = true;
        portico_window_emit_resize((uint32_t)w, (uint32_t)h);
    }
    [pl->view porticoUpdateMetalLayer];
}

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    portico_window_emit_focus(true);
}

- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    PorticoWindowPlatform *pl = _platform;
    if (pl) {
        cocoa_release_pointer_lock(pl);
        portico_window_clear_held_keys(&pl->acc.key_state, &pl->acc.mods);
    }
    portico_window_emit_focus(false);
}

- (void)windowDidChangeScreen:(NSNotification *)notification {
    (void)notification;
    PorticoWindowPlatform *pl = _platform;
    if (!pl || !pl->window)
        return;
    pl->refresh_ns = cocoa_query_refresh_ns(pl->window);
    CGFloat f = [pl->window backingScaleFactor];
    if (f > 0.0)
        pl->pending_scale = (float)f;
    [pl->view porticoUpdateMetalLayer];
}

- (void)windowDidChangeBackingProperties:(NSNotification *)notification {
    (void)notification;
    PorticoWindowPlatform *pl = _platform;
    if (!pl || !pl->window)
        return;
    pl->refresh_ns = cocoa_query_refresh_ns(pl->window);
    CGFloat f = [pl->window backingScaleFactor];
    if (f > 0.0)
        pl->pending_scale = (float)f;
    [pl->view porticoUpdateMetalLayer];
}

@end
