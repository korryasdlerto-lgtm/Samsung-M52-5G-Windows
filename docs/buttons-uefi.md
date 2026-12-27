# Buttons in the M52 UEFI (Front Page, Qualcomm menu, dialogs)

Verified on the phone on 2026-12-02 (release build, no on-screen log).

## Entering the menus (hold the button(s) while powering on)

| Buttons | Result |
|---|---|
| Volume Up | Front Page ("Surface UEFI" settings) |
| Volume Down | Qualcomm boot menu (Start, Restart bootloader, Recovery mode, Power off, Boot to FFBM, Boot to QMMI) |
| Volume Up + Volume Down | USB recovery (UFP) screen with a QR code (aka.ms/devicerecovery) |

`ButtonsDxe` reports the power key as scan code `0x0080` and the combination of both volume keys as `0x0003`.

## Inside the menus

* Qualcomm menu: volume keys move, power confirms.
* Front Page, left menu: volume keys move the frame, power opens the page of the framed item, power again (no volume key between) enters the page.
* Front Page, page: volume Down / Up = next / previous control (the page is left only by Volume Up on its first control);
  inside a list volume moves over the rows; power ticks a list box or toggles a switch (Space) and presses buttons (Enter).
* Message boxes: volume = next / previous button, power = press the highlighted button (Cancel when none is highlighted).

## Where it lives

`tools/patches/m52-gpiobuttons.patch` adds `GpioButtons` to the Kodiak platform;
`tools/patches/m52-buttons-final.patch` holds the changes to `GpioButtons.c`, `MsBootPolicyLib.c`,
`MenuKeysDetection.c`, `FormDisplay.c` and `MessageBox.c` (apply on `mu_aloha_platforms`).

Known gaps: the "Hardware Health" page cannot be left with the buttons; the Front Page has no touch support;
most SMBIOS fields shown on "PC information" are empty.
