// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#pragma once

#include <QGuiApplication>
#include <QJsonObject>
#include <QScreen>
#include <QWindow>
#include <qguiapplication_platform.h>
#include <qpa/qplatformwindow_p.h>
#include <qscreen_platform.h>

#include <array>
#include <ctime>
#include <functional>
#include <utility>
#include <wayland-client.h>
#include <wayland-presentation-time-client-protocol.h>

namespace Presentation {
inline qint64 now(clockid_t clock = CLOCK_MONOTONIC) {
  timespec ts{};
  clock_gettime(clock, &ts);
  return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

struct Step {
  QJsonObject state;
  // Render-thread fields are read only after the queued swap notification.
  qint64 syncStart = 0;
  qint64 syncEnd = 0;
  qint64 renderStart = 0;
  qint64 renderEnd = 0;
  qint64 request = 0;
  qint64 call = 0;
  qint64 visual = 0;
  qint64 paced = 0;
  uint32_t feedbackId = 0;
  wl_output* output = nullptr;
  bool complete = false;

  void finish(struct wp_presentation_feedback* feedback, bool discarded) {
    if (complete || feedbackId != wl_proxy_get_id(reinterpret_cast<wl_proxy*>(feedback))) qFatal("Invalid feedback");
    state["received"] = now();
    complete = true;
    state["discarded"] = discarded;
    wp_presentation_feedback_destroy(feedback);
  }

  static void sync(void* data, struct wp_presentation_feedback*, wl_output* output) {
    auto& step = *static_cast<Step*>(data);
    if (step.output && step.output != output) qFatal("Multiple presentation outputs");
    step.output = output;
  }
  static void presented(void* data, struct wp_presentation_feedback* feedback, uint32_t hi, uint32_t lo, uint32_t ns,
                        uint32_t refresh, uint32_t seqHi, uint32_t seqLo, uint32_t flags) {
    auto& step = *static_cast<Step*>(data);
    step.state.insert("seconds_hi", qint64(hi));
    step.state.insert("seconds_lo", qint64(lo));
    step.state.insert("ns", qint64(ns));
    step.state.insert("refresh", qint64(refresh));
    step.state.insert("seq_hi", qint64(seqHi));
    step.state.insert("seq_lo", qint64(seqLo));
    step.state.insert("flags", qint64(flags));
    step.finish(feedback, false);
  }
  static void discarded(void* data, struct wp_presentation_feedback* feedback) {
    static_cast<Step*>(data)->finish(feedback, true);
  }
  static void ready(void* data, wl_callback* callback, uint32_t) {
    static_cast<Step*>(data)->paced = now();
    wl_callback_destroy(callback);
  }
};

class Probe {
  wp_presentation* protocol_ = nullptr;
  wl_surface* surface_ = nullptr;
  int clock_ = -1;

  static void global(void* data, wl_registry* registry, uint32_t name, const char* iface, uint32_t version) {
    if (qstrcmp(iface, "wp_presentation") != 0 || version < 2) return;
    auto& probe = *static_cast<Probe*>(data);
    probe.protocol_ = static_cast<wp_presentation*>(wl_registry_bind(registry, name, &wp_presentation_interface, 2));
    static const wp_presentation_listener listener{
        [](void* self, wp_presentation*, uint32_t id) { static_cast<Probe*>(self)->clock_ = int(id); }};
    wp_presentation_add_listener(probe.protocol_, &listener, data);
  }

 public:
  std::array<Step, 161> steps;
  std::function<bool()> verify;
  Step* pending = nullptr;
  Step* rendering = nullptr;
  bool hardware = false;
  void setup(QWindow* window) {
    hardware = QGuiApplication::platformName() == "wayland";
    if (!hardware) return;
    auto* native = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    if (!native || !(surface_ = native->surface())) qFatal("Missing Wayland surface");
    QObject::connect(native, &QNativeInterface::Private::QWaylandWindow::surfaceDestroyed, window, [this] {
      if (protocol_) qFatal("Surface destroyed during measurement");
    });
    auto* display = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()->display();
    auto* registry = wl_display_get_registry(display);
    static const wl_registry_listener listener{global, [](void*, wl_registry*, uint32_t) {}};
    wl_registry_add_listener(registry, &listener, this);
    if (wl_display_roundtrip(display) < 0 || wl_display_roundtrip(display) < 0 || clock_ != CLOCK_MONOTONIC)
      qFatal("Missing monotonic presentation v2");
    wl_registry_destroy(registry);
  }

  // Quick synchronization blocks the GUI thread. Only rendering is used
  // after that barrier on the render thread. Listeners run on Qt's GUI queue.
  Step* submit(bool continuous) {
    // An older update may synchronize before the resize event is delivered.
    if (pending && verify && !verify()) return nullptr;
    auto* step = std::exchange(pending, nullptr);
    if (!step || !hardware) return step;
    static const wp_presentation_feedback_listener feedbackListener{Step::sync, Step::presented, Step::discarded};
    auto* feedback = wp_presentation_feedback(protocol_, surface_);
    step->feedbackId = wl_proxy_get_id(reinterpret_cast<wl_proxy*>(feedback));
    wp_presentation_feedback_add_listener(feedback, &feedbackListener, step);
    if (continuous) {
      static const wl_callback_listener listener{Step::ready};
      wl_callback_add_listener(wl_surface_frame(surface_), &listener, step);
    }
    return step;
  }
  QJsonObject record(int index, QScreen* screen) const {
    auto& s = steps.at(index);
    auto data = s.state;
    if (s.syncStart) {
      data["sync_start"] = s.syncStart;
      data["sync_end"] = s.syncEnd;
      data["render_start"] = s.renderStart;
      data["render_end"] = s.renderEnd;
    }
    data["id"] = index;
    data["request"] = s.request;
    data["call"] = s.call;
    data["visual"] = s.visual;
    if (hardware) {
      auto* output = screen->nativeInterface<QNativeInterface::QWaylandScreen>()->output();
      if ((s.output || !data.value("discarded").toBool()) && s.output != output) qFatal("Unexpected sync_output");
      data["output"] = qint64(wl_proxy_get_id(reinterpret_cast<wl_proxy*>(output)));
      data["surface"] = qint64(wl_proxy_get_id(reinterpret_cast<wl_proxy*>(surface_)));
      data["feedback"] = qint64(s.feedbackId);
      data["paced"] = s.paced;
    }
    return data;
  }
  void close() {
    if (protocol_) wp_presentation_destroy(std::exchange(protocol_, nullptr));
  }
};
}  // namespace Presentation
