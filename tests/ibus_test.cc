#include <ibus.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
std::string committed;
bool saw_candidates = false;

// The script runs this client under its own Xvfb with no other applications.
bool ClickFirstRow() {
  Display* d = XOpenDisplay(nullptr);
  if (!d) return false;
  Window root = DefaultRootWindow(d);
  Window parent, ignored, *children = nullptr;
  unsigned count = 0;
  bool clicked = false;
  XQueryTree(d, root, &ignored, &parent, &children, &count);
  for (unsigned i = 0; i < count; ++i) {
    XWindowAttributes a;
    if (!XGetWindowAttributes(d, children[i], &a) || a.map_state != IsViewable ||
        a.width < 50 || a.height < 45 || !a.override_redirect) continue;
    XTestFakeMotionEvent(d, DefaultScreen(d), a.x + 28, a.y + 14, 0);
    XTestFakeButtonEvent(d, 1, True, 0);
    XTestFakeButtonEvent(d, 1, False, 30);
    XSync(d, False);
    clicked = true;
    break;
  }
  if (children) XFree(children);
  XCloseDisplay(d);
  return clicked;
}

void Pump(int ms) {
  gint64 end = g_get_monotonic_time() + 1000 * ms;
  while (g_get_monotonic_time() < end) {
    while (g_main_context_iteration(nullptr, false)) {}
    g_usleep(1000);
  }
}
}  // namespace

int main(int argc, char** argv) {
  ibus_init();
  auto* bus = ibus_bus_new();
  if (!ibus_bus_is_connected(bus)) return 2;
  auto* ctx = ibus_bus_create_input_context(bus, "mimizc-test");
  if (!ctx) return 3;
  g_signal_connect(ctx, "commit-text", G_CALLBACK(+[](IBusInputContext*, IBusText* text, gpointer) {
    committed += ibus_text_get_text(text);
  }), nullptr);
  g_signal_connect(ctx, "update-lookup-table", G_CALLBACK(+[](IBusInputContext*,
      IBusLookupTable* table, gboolean visible, gpointer) {
    // The standard panel reports candidates through this signal.
    if (visible && ibus_lookup_table_get_number_of_candidates(table)) saw_candidates = true;
  }), nullptr);
  ibus_input_context_set_capabilities(ctx, IBUS_CAP_PREEDIT_TEXT |
      IBUS_CAP_FOCUS | IBUS_CAP_LOOKUP_TABLE | IBUS_CAP_AUXILIARY_TEXT);
  ibus_input_context_focus_in(ctx);
  Pump(100);
  if (!ibus_bus_set_global_engine(bus, "mimizc-on")) {
    std::fprintf(stderr, "global engine failed\n");
    return 10;
  }
  for (int i = 0; i < 50; ++i) {
    ibus_input_context_set_engine(ctx, "mimizc-on");
    Pump(100);
    auto* engine = ibus_input_context_get_engine(ctx);
    if (engine && !std::strcmp(ibus_engine_desc_get_name(engine), "mimizc-on")) break;
    if (i == 49) {
      std::fprintf(stderr, "mimizc-on did not activate\n");
      return 4;
    }
  }
  ibus_input_context_set_cursor_location(ctx, 100, 100, 2, 24);
  auto key = [&](guint code) {
    bool handled = ibus_input_context_process_key_event(ctx, code, 0, 0);
    ibus_input_context_process_key_event(ctx, code, 0, IBUS_RELEASE_MASK);
    Pump(40);
    if (!handled) std::fprintf(stderr, "unhandled test key %u\n", code);
    return handled;
  };
  for (char c : std::string("nihongo")) if (!key(c)) return 5;
  if (!key(IBUS_KEY_space)) return 6;
  if (committed.empty()) key(IBUS_KEY_space);
  Pump(1600);
  const bool standard = argc == 2 && !std::strcmp(argv[1], "standard");
  if (standard && !saw_candidates) Pump(2000);
  if (standard != saw_candidates) {
    std::fprintf(stderr, "unexpected IBus lookup table visibility\n");
    return 7;
  }
  if (committed.empty()) {
    if (!standard) {
      if (!ClickFirstRow()) {
        std::fprintf(stderr, "candidate popup not found\n");
        return 9;
      }
      Pump(400);
    } else {
      key(IBUS_KEY_Up);
    }
    if (committed.empty()) key(IBUS_KEY_Return);
  }
  Pump(200);
  ibus_input_context_focus_out(ctx);
  g_object_unref(ctx);
  g_object_unref(bus);
  std::printf("Committed %s\n", committed.c_str());
  return committed == "日本語" ? 0 : 8;
}
