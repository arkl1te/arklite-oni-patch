// update-screenshots copy of ~/Apps/uitest/eitool.c with `r DX DY` added.
// Sends real input to the nested KWin through libei (KWin EIS D-Bus).
// Reads commands from stdin, one per line:
//   m X Y         absolute pointer motion (compositor coords)
//   r DX DY       relative pointer motion (Oni locks the pointer once a level loads: only this moves it then)
//   d l|r|m       button down;   u l|r|m  button up
//   k CODE 0|1    evdev key up/down
//   w DY          scroll (discrete, 120 = one notch down)
//   s MS          sleep
#include <libei.h>
#include <systemd/sd-bus.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <linux/input-event-codes.h>
#include <time.h>

static struct ei *ei;
static struct ei_device *ptrAbs, *ptrRel, *btn, *kbd, *scr;
static int resumed = 0;

static void pump(int ms) {
  struct pollfd p = { ei_get_fd(ei), POLLIN, 0 };
  poll(&p, 1, ms);
  ei_dispatch(ei);
  struct ei_event *e;
  while ((e = ei_get_event(ei))) {
    switch (ei_event_get_type(e)) {
    case EI_EVENT_SEAT_ADDED:
      ei_seat_bind_capabilities(ei_event_get_seat(e), EI_DEVICE_CAP_POINTER_ABSOLUTE,
        EI_DEVICE_CAP_POINTER, EI_DEVICE_CAP_BUTTON, EI_DEVICE_CAP_KEYBOARD, EI_DEVICE_CAP_SCROLL, NULL);
      break;
    case EI_EVENT_DEVICE_RESUMED: {
      struct ei_device *d = ei_event_get_device(e);
      ei_device_ref(d);
      if (ei_device_has_capability(d, EI_DEVICE_CAP_POINTER_ABSOLUTE)) ptrAbs = d;
      if (ei_device_has_capability(d, EI_DEVICE_CAP_POINTER)) ptrRel = d;
      if (ei_device_has_capability(d, EI_DEVICE_CAP_BUTTON)) btn = d;
      if (ei_device_has_capability(d, EI_DEVICE_CAP_KEYBOARD)) kbd = d;
      if (ei_device_has_capability(d, EI_DEVICE_CAP_SCROLL)) scr = d;
      ei_device_start_emulating(d, 1);
      resumed++;
      break; }
    default: break;
    }
    ei_event_unref(e);
  }
}

static uint64_t now() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ull + t.tv_nsec / 1000; }

int main() {
  sd_bus *bus; sd_bus_message *reply = NULL; sd_bus_error err = SD_BUS_ERROR_NULL;
  if (sd_bus_open_user(&bus) < 0) { fprintf(stderr, "no bus\n"); return 1; }
  if (sd_bus_call_method(bus, "org.kde.KWin", "/org/kde/KWin/EIS/RemoteDesktop",
        "org.kde.KWin.EIS.RemoteDesktop", "connectToEIS", &err, &reply, "i", 0xff) < 0) {
    fprintf(stderr, "connectToEIS: %s\n", err.message); return 1; }
  int fd, cookie;
  sd_bus_message_read(reply, "hi", &fd, &cookie);
  ei = ei_new_sender(NULL);
  ei_configure_name(ei, "eitool");
  if (ei_setup_backend_fd(ei, dup(fd)) < 0) { fprintf(stderr, "setup\n"); return 1; }
  for (int i = 0; i < 100 && !(ptrAbs && btn && kbd); i++) pump(50);
  if (!ptrAbs || !btn) { fprintf(stderr, "no devices (abs %p btn %p kbd %p)\n", ptrAbs, btn, kbd); return 1; }
  char line[256];
  while (fgets(line, sizeof line, stdin)) {
    char c; double x, y; char b[8]; int code, st;
    pump(0);
    if (sscanf(line, "r %lf %lf", &x, &y) == 2 && ptrRel) { ei_device_pointer_motion(ptrRel, x, y); ei_device_frame(ptrRel, now()); }
    else if (sscanf(line, "m %lf %lf", &x, &y) == 2) { ei_device_pointer_motion_absolute(ptrAbs, x, y); ei_device_frame(ptrAbs, now()); }
    else if (sscanf(line, "d %7s", b) == 1 || sscanf(line, "u %7s", b) == 1) {
      int bt = b[0] == 'r' ? BTN_RIGHT : b[0] == 'm' ? BTN_MIDDLE : BTN_LEFT;
      ei_device_button_button(btn, bt, line[0] == 'd'); ei_device_frame(btn, now()); }
    else if (sscanf(line, "k %d %d", &code, &st) == 2 && kbd) { ei_device_keyboard_key(kbd, code, st); ei_device_frame(kbd, now()); }
    else if (sscanf(line, "w %d", &code) == 1 && scr) { ei_device_scroll_discrete(scr, 0, code); ei_device_frame(scr, now()); }
    else if (sscanf(line, "s %d", &code) == 1) { usleep(code * 1000); }
    else if (!strncmp(line, "sync", 4)) { printf("ok\n"); fflush(stdout); }
    (void)c;
    pump(0);
    usleep(15000);
  }
  pump(100);
  return 0;
}
