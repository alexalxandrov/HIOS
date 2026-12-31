# HIOS graphics input/focus routing

**Status:** bounded host-testable integration primitive. It is not an input-device driver, app IPC transport, compositor service or scanout owner.

## Contract

- Consumes normalized, broker-assigned HIOS input events in strictly increasing sequence order.
- Binds one pointer device and one keyboard device at a time; device removal clears pointer capture and pressed-key routing state.
- Maintains a bounded 16.16 pointer position and clamps it to the current scene extent with overflow-safe arithmetic.
- Uses the generation-tagged scene hit-test to identify the topmost window under the pointer.
- A primary-button press focuses a visible/focusable window and starts pointer capture. Captured motion and release continue to target that window, including when the pointer moves outside its bounds.
- HID Tab cycles focus; Shift+Tab cycles in reverse. Tab is consumed by the router.
- Keyboard key-up is delivered to the same generation-tagged window that received key-down, even if the focused window changes between the two events.
- Text and scroll events are addressed to the focused or pointer-under window respectively. Unicode scalar values are validated before routing.
- The router returns a window token only. The token is not a capability; trusted desktop/Process Manager code must still resolve it to an authorized per-app endpoint.
- Fixed capacity, no heap allocation, no device I/O, no framebuffer mapping and no locks. Calls are serialized by the owning desktop/input service.

## Validation

A dedicated CTest target exercises device lifecycle, pointer movement and bounds, hit testing, focus on click, Tab/Shift+Tab, key-up ownership across focus changes, Cyrillic text routing, pointer scroll, background focus clearing, sequence replay rejection, invalid Unicode and reserved-field rejection. The target is compiled with strict C11 warnings as part of the graphics CTest suite.

## Explicit gaps

Window move/resize and control-button semantics still require a policy consumer. This module does not dispatch events to arbitrary process IDs, mint capabilities, or transfer VFS/graphics authority. Real Display TCB GOP ownership remains governed by ADR-0010 and its PTE/cache/quiescence gates.
