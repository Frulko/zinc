// Fixed-size software surface. XImage owns the pixels, including between Expose events.
#include "hal.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <unistd.h>

namespace {
struct ScreenState {
  Display* d;
  Window win;
  XImage* image;
  Atom protocols, close;
  bool ready, exposed, quit;
  int dx, dy, x, y;
  uint32_t buttons, mouse;
  long frames;
};
ScreenState s{};

void shutdown() {
  if (s.image) XDestroyImage(s.image);
  if (s.d) XCloseDisplay(s.d);
  s = {};
  hal_x11_window = 0;
}

int fail(const char* reason) {
  fprintf(stderr, "display-x11-soft: %s\n", reason);
  shutdown();
  return 0;
}

int init(const HalConfig* cfg) {
  const int w = cfg->width, h = cfg->height;
  if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return fail("invalid surface dimensions");
  Display* d = s.d = XOpenDisplay(nullptr);
  if (!d) return fail("cannot open DISPLAY");
  const int screen = DefaultScreen(d);
  Visual* v = DefaultVisual(d, screen);
  const uint32_t one = 1;
  const int order = *reinterpret_cast<const unsigned char*>(&one) ? LSBFirst : MSBFirst;
  if (DefaultDepth(d, screen) != 24 || v->c_class != TrueColor ||
      v->red_mask != 0xff0000 || v->green_mask != 0xff00 || v->blue_mask != 0xff)
    return fail("requires 24-bit TrueColor with RGB masks");
  XImage* im = s.image = XCreateImage(d, v, 24, ZPixmap, 0, nullptr, w, h, 32, 0);
  if (!im || im->bits_per_pixel != 32 || im->bytes_per_line != w * 4 || im->byte_order != order)
    return fail("requires native 32-bit pixel storage");
  im->data = static_cast<char*>(calloc(h, im->bytes_per_line));
  if (!im->data) return fail("cannot allocate the frame");

  Window win = s.win = XCreateSimpleWindow(d, RootWindow(d, screen), 0, 0, w, h, 0, 0, 0);
  XStoreName(d, win, cfg->title ? cfg->title : "Zinc");
  s.protocols = XInternAtom(d, "WM_PROTOCOLS", False);
  s.close = XInternAtom(d, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(d, win, &s.close, 1);
  unsigned long pid = getpid();
  XChangeProperty(d, win, XInternAtom(d, "_NET_WM_PID", False), XA_CARDINAL, 32, PropModeReplace,
                  reinterpret_cast<unsigned char*>(&pid), 1);
  if (const char* bg = getenv("ZINC_BACKGROUND"); bg && *bg != '0') {
    XWMHints hints{};
    hints.flags = InputHint;
    hints.input = False;
    XSetWMHints(d, win, &hints);
  }
  if (const char* full = getenv("ZINC_X11_FULLSCREEN"); full && atoi(full)) {
    Atom atom = XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False);
    XChangeProperty(d, win, XInternAtom(d, "_NET_WM_STATE", False), XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char*>(&atom), 1);
  }
  s.frames = getenv("ZINC_FRAMES") ? atol(getenv("ZINC_FRAMES")) : -1;
  XSelectInput(d, win, StructureNotifyMask | ExposureMask | FocusChangeMask | KeyPressMask | KeyReleaseMask |
                       ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
  XMapWindow(d, win);
  XFlush(d);
  hal_x11_window = win;
  return 1;
}

void present(const HalFrame* f) {
  XImage* im = s.image;
  if (!im || f->w != im->width || f->h != im->height) return;
  const bool changed = f->x1 > f->x0 && f->y1 > f->y0;
  if (s.ready && !changed && !s.exposed) return;
  const bool all = !s.ready || s.exposed;
  auto* pixels = reinterpret_cast<uint32_t*>(im->data);
  if (!s.ready) f->render(pixels, 0, f->h);
  else if (changed) {
    auto draw = f->render_damage ? f->render_damage : f->render;
    draw(pixels + f->y0 * f->w, f->y0, f->y1);
  }
  const int x = all ? 0 : f->x0, y = all ? 0 : f->y0;
  XPutImage(s.d, s.win, DefaultGC(s.d, DefaultScreen(s.d)), im, x, y, x + s.dx, y + s.dy,
            all ? f->w : f->x1 - x, all ? f->h : f->y1 - y);
  XFlush(s.d);
  s.exposed = false;
  s.ready = true;
}

static uint32_t key_bit(KeySym k) {
  switch (k) {
    case XK_Up: case XK_w: return HAL_UP;
    case XK_Down: case XK_s: return HAL_DOWN;
    case XK_Left: case XK_a: return HAL_LEFT;
    case XK_Right: case XK_d: return HAL_RIGHT;
    case XK_space: case XK_z: return HAL_A;
    case XK_x: return HAL_B;
    case XK_c: return HAL_X;
    case XK_v: return HAL_Y;
    case XK_q: return HAL_L;
    case XK_e: return HAL_R;
    case XK_Return: return HAL_START;
    case XK_Tab: return HAL_SELECT;
  }
  return 0;
}

void poll(HalInput* in) {
  in->nbtn = 0;
  // Keep a quick press visible for one poll even when its release is already queued.
  bool edge = false;
  while (!edge && s.d && XPending(s.d)) {
    XEvent e;
    XNextEvent(s.d, &e);
    switch (e.type) {
      case ClientMessage:
        if (e.xclient.message_type == s.protocols && Atom(e.xclient.data.l[0]) == s.close) s.quit = true;
        break;
      case DestroyNotify: s.quit = true; break;
      case FocusOut: s.buttons = s.mouse = 0; break;
      case ConfigureNotify:
        s.dx = (e.xconfigure.width - s.image->width) / 2;
        s.dy = (e.xconfigure.height - s.image->height) / 2;
        XClearWindow(s.d, s.win);
        s.exposed = true;
        break;
      case Expose: s.exposed = true; break;
      case KeyPress: case KeyRelease: {
        const KeySym key = XLookupKeysym(&e.xkey, 0);
        const uint32_t bit = key_bit(key);
        if (key == XK_Escape && e.type == KeyPress) s.quit = true;
        edge = bit != 0;
        s.buttons = e.type == KeyPress ? s.buttons | bit : s.buttons & ~bit;
        break;
      }
      case MotionNotify: s.x = e.xmotion.x; s.y = e.xmotion.y; break;
      case ButtonPress: case ButtonRelease: {
        const unsigned b = e.xbutton.button;
        const bool down = e.type == ButtonPress;
        s.x = e.xbutton.x;
        s.y = e.xbutton.y;
        if (b >= 1 && b <= 3) {
          const uint32_t bit = b == 1 ? 1 : b == 2 ? 4 : 2;
          edge = true;
          s.mouse = down ? s.mouse | bit : s.mouse & ~bit;
          in->btn[in->nbtn++] = {float(s.x - s.dx), float(s.y - s.dy), int(b - 1), down};
        } else if (down && (b == 4 || b == 5)) in->wheel += b == 4 ? 1 : -1;
        break;
      }
    }
  }
  in->buttons = s.buttons;
  in->px = s.x - s.dx;
  in->py = s.y - s.dy;
  in->pbuttons = s.mouse;
  in->pdown = s.mouse & 1;
  in->quit = !s.d || s.quit || (s.frames >= 0 && s.frames-- == 0);
}

HalDisplay driver = {init, present, poll, shutdown, 1};
int registered = (hal_display = &driver, 0);
}  // namespace
