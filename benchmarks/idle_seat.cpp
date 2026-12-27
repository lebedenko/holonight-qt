// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

// Detect interaction without reading input devices or logging input events.
#include <cstdio>
#include <string_view>
#include <wayland-client.h>
#include <wayland-ext-idle-notify-v1-client-protocol.h>

namespace {
struct Seat {
  wl_seat* seat = nullptr;
  ext_idle_notifier_v1* notifier = nullptr;
};
void global(void* data, wl_registry* registry, uint32_t id, const char* interface, uint32_t version) {
  auto& globals = *static_cast<Seat*>(data);
  const std::string_view name{interface};
  if (name == wl_seat_interface.name)
    globals.seat = static_cast<wl_seat*>(wl_registry_bind(registry, id, &wl_seat_interface, 1));
  if (name == ext_idle_notifier_v1_interface.name && version >= 2)
    globals.notifier =
        static_cast<ext_idle_notifier_v1*>(wl_registry_bind(registry, id, &ext_idle_notifier_v1_interface, 2));
}
void notify(const char* state) {
  puts(state);
  fflush(stdout);
}
}  // namespace

int main() {
  auto* display = wl_display_connect(nullptr);
  if (!display) return 1;
  Seat globals;
  auto* registry = wl_display_get_registry(display);
  const wl_registry_listener listener{global, [](void*, wl_registry*, uint32_t) {}};
  wl_registry_add_listener(registry, &listener, &globals);
  if (wl_display_roundtrip(display) < 0 || !globals.seat || !globals.notifier) return 2;
  auto* idle = ext_idle_notifier_v1_get_input_idle_notification(globals.notifier, 500, globals.seat);
  const ext_idle_notification_v1_listener events{[](void*, ext_idle_notification_v1*) { notify("idle"); },
                                                 [](void*, ext_idle_notification_v1*) { notify("resumed"); }};
  ext_idle_notification_v1_add_listener(idle, &events, nullptr);
  while (wl_display_dispatch(display) >= 0) {
  }
  return 3;
}
