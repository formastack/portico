# API design

## Parameters

Distinguish operands from configuration. For public C functions, use at
most four parameters and at most one typed descriptor. Group additional
configuration in a single `const portico_<mod>_<item>_opts *` or `_desc *`.

- Creation and widget calls take a descriptor even for small configurations.
- Keep scalar accessors and lifecycle operations positional.
- Pure math and geometry kernels, including path verbs, keep operands
  positional and are exempt from the parameter limit under
  [ADR-0166](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0166-one-way-library-graph-and-enforced-invariants.md).

Express variants through fields such as `variant` or `axis`. Avoid suffixes
such as `_ex`, `_wrapped`, `_sized` and `_primary`. Pass item configuration
directly rather than mutating the next item implicitly. Allow caller-side
iteration when callbacks add no functionality.

## Initialization and results

Document required fields and defaults. Use a compound literal when omitted
fields accept zero initialization.

```c
portico_ui_response response = portico_ui_button(ui, &(portico_ui_button_opts){
    .label = "Save",
    .variant = PORTICO_UI_BUTTON_PRIMARY,
});
```

Use the owning module's result type, such as `portico_audio_result`, for
service failures. Keep Optics types out of native service contracts.
Specify when output parameters become valid and what remains owned on failure.
Queries may return values directly. Avoid bare integer error codes.

## Ownership and lifetime

Document the contract of each pointer, buffer and handle at its declaration.
Specify the lifetime of referenced data separately from the descriptor.

| Contract | Guarantee |
| :--- | :--- |
| Copied | The caller can reuse the source once the copy completes. |
| Borrowed | The owner keeps the object valid through a named event or operation. |
| Retained | The recipient holds its own reference and releases it when finished. |
| Transferred | State when responsibility passes to the recipient and how it releases the resource. |

For example, the [gamepad view](../../../libs/gamepad/include/portico/gamepad.h)
borrows states from the manager until the next poll or close. Copy values
that need to survive another poll. Manage persistent state through explicit
objects, stores or handles. Follow the [UI allocation contract](architecture.md#steady-state-ui-allocation)
within the frame loop.

## Review

Check new declarations against these rules and the binding surface.
Regenerate the [symbol reference](../../reference/symbols.md) with
`python3 tools/gen_symbols.py` after changing exported symbols.
