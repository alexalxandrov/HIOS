# HIOS menu controller

**Status:** Integration layer joining the menu bar's menu IDs to their dropdown popovers.
**License:** HIOS-owned MIT implementation.

## Behavior

- Binds one initialized popover to each application menu in the menu bar.
- Clicking a menu-bar item opens its corresponding popover; clicking the same item closes it; choosing another menu atomically switches the open popover.
- Computes the dropdown anchor from the menu bar's measured layout, then delegates layout, rendering and hit testing to the popover component.
- Resolves a hit into a command ID only after checking that it belongs to the currently active menu and is not disabled/separator content.

## Boundary

The controller never executes commands. The caller receives a stable command ID and remains responsible for authorization, dispatch, confirmation and closing policy. The controller borrows the menu bar and popover objects; they must outlive it and callers must not mutate their open/highlight state directly after binding.
