// The real display driver against a private X server. No desktop or GPU required.
#include "hal.h"
#include <assert.h>
#include "../../plugins/display-x11-soft/x11.cpp"

HalDisplay* hal_display = nullptr;
uintptr_t hal_x11_window = 0;
static int draws;
static void render(uint32_t* rows, int y0, int y1) {
  ++draws;
  for (int i = 0; i < (y1 - y0) * 64; ++i) rows[i] = 0x123456;
}
static void damage(uint32_t* rows, int y0, int y1) {
  assert(y0 == 5 && y1 == 6);
  ++draws;
  rows[3] = 0xff3210;
}
static unsigned long pixel(int x, int y) {
  XImage* im = XGetImage(s.d, s.win, x, y, 1, 1, AllPlanes, ZPixmap);
  assert(im);
  auto color = XGetPixel(im, 0, 0);
  XDestroyImage(im);
  return color;
}
int main() {
  HalConfig cfg{64, 48, "Test", 1};
  assert(hal_display && hal_display->init(&cfg));
  assert(hal_x11_window == s.win);
  XSync(s.d, False);
  HalInput in{};
  hal_display->poll(&in);
  HalFrame f{};
  f.w = f.x1 = 64;
  f.h = f.y1 = 48;
  f.render = render;
  f.render_damage = damage;
  hal_display->present(&f);
  assert(draws == 1 && pixel(3, 5) == 0x123456);
  f.x0 = 3; f.x1 = 4; f.y0 = 5; f.y1 = 6;
  hal_display->present(&f);
  assert(draws == 2 && pixel(3, 5) == 0xff3210 && pixel(4, 5) == 0x123456);
  f.x1 = f.x0;
  XClearArea(s.d, s.win, 0, 0, 0, 0, True);
  XSync(s.d, False);
  assert(pixel(3, 5) == 0);
  hal_display->poll(&in);
  hal_display->present(&f);
  assert(draws == 2 && pixel(3, 5) == 0xff3210);
  XResizeWindow(s.d, s.win, 84, 68);
  XSync(s.d, False);
  hal_display->poll(&in);
  hal_display->present(&f);
  assert(pixel(13, 15) == 0xff3210 && draws == 2);
  XEvent e{};
  e.xbutton.type = ButtonPress;
  e.xbutton.button = Button1;
  e.xbutton.x = 13; e.xbutton.y = 15;
  e.type = ButtonRelease;
  XPutBackEvent(s.d, &e);
  e.type = ButtonPress;
  XPutBackEvent(s.d, &e);
  hal_display->poll(&in);
  assert(in.pdown && in.px == 3 && in.py == 5 && in.nbtn == 1);
  hal_display->poll(&in);
  assert(!in.pdown && in.nbtn == 1 && !in.btn[0].down);
  e.xkey.type = KeyPress;
  e.xkey.display = s.d;
  e.xkey.keycode = XKeysymToKeycode(s.d, XK_Left);
  XPutBackEvent(s.d, &e);
  hal_display->poll(&in);
  assert(in.buttons == HAL_LEFT && !in.quit);
  e.type = FocusOut;
  XPutBackEvent(s.d, &e);
  hal_display->poll(&in);
  assert(!in.buttons && !in.pdown);
  e.xclient.type = ClientMessage;
  e.xclient.message_type = s.protocols;
  e.xclient.data.l[0] = s.close;
  XPutBackEvent(s.d, &e);
  hal_display->poll(&in);
  assert(in.quit);
  hal_display->shutdown();
  assert(!hal_x11_window);
  setenv("ZINC_FRAMES", "1", 1);
  assert(hal_display->init(&cfg));
  hal_display->poll(&in);
  assert(!in.quit);
  hal_display->poll(&in);
  assert(in.quit);
  hal_display->shutdown();
}
