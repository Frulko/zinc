# display-x11-soft

Use this Linux display driver to open an X11 window on a machine where OpenGL runs in software.
Zinc draws into one persistent CPU buffer. Xlib copies the damaged rectangle to the window with
`XPutImage`. When the window is uncovered the driver sends the saved pixels again.

## Use

```json
{
  "targets": {
    "linux": { "display": "x11-soft", "width": 800, "height": 480 }
  }
}
```

Build with the Xlib headers and library (`libx11-dev` on Debian). Run with `libX11` and an accessible
X server selected by `DISPLAY`. The default visual must be 24-bit TrueColor with red, green and blue
in bits 16–23, 8–15 and 0–7 respectively, stored in native 32-bit words.

Set `ZINC_X11_FULLSCREEN=1` to request fullscreen from the window manager. The logical surface stays
at its configured size, centered and unscaled. A smaller window clips it. Choose the screen dimensions
for a kiosk. `ZINC_BACKGROUND=1` requests no keyboard focus. `ZINC_FRAMES` limits the frame count.

Arrow keys and WASD control direction. Space or Z, X, C and V map to A, B, X and Y. Q and E map to
the shoulder buttons, Return to Start and Tab to Select. Escape closes the window. Pointer motion,
three mouse buttons and vertical scrolling are supported. This driver targets raster applications
with button input. It does not provide text input, hardware layers or a GL context.

## Test

On Linux with a C++17 compiler, Xlib development files, Xvfb and xauth, run
`tests/run --tier t0 --only x11_soft`. The test uses a private X server.
