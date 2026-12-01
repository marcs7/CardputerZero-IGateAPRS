/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD (modifications)
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "subjects.h"
#include "base_model.h"
#include "runtime/igate_runtime.h"

#include "lvgl.h"

#include <functional>
#include <string>

namespace viewmodel {

class BaseViewModel {
public:
    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    // ---- template-level state ----
    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* current_page_subject();
    lv_subject_t* quit_requested_subject();

    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    model::AppPage current_page() const;
    void show_page(model::AppPage page);
    void step_page(int delta);  // wraps around

    // Keyboard focus on the bottom tab bar (arrows switch pages).
    lv_subject_t* nav_focus_subject();
    bool nav_focused() const { return nav_focus_subject_.value(); }
    void set_nav_focus(bool focused);
    void request_quit();

    // ---- iGate ----
    // Attaches the runtime (owned by the application) and starts polling it.
    void attach_runtime(platform::runtime::IGateRuntime* runtime);
    platform::runtime::IGateRuntime* runtime() { return runtime_; }
    const igate::Core* core() const { return runtime_ ? &runtime_->core() : nullptr; }

    lv_subject_t* log_version_subject();       // new / cleared packets
    lv_subject_t* stations_version_subject();  // heard list changed
    lv_subject_t* status_version_subject();    // ~4 Hz
    lv_subject_t* settings_version_subject();  // settings changed

    const igate::Settings& settings() const;
    // Applies (and persists through the listener) new settings.
    void update_settings(const igate::Settings& settings);
    void beacon_now();
    void clear_log();
    void clear_stations();

    // Text entry mode: disables the arrow aliases on F/Z/X/C so they can be typed.
    void set_text_entry(bool enabled);

    // Called after any user-driven settings/theme change (persistence hook).
    void set_settings_listener(std::function<void()> listener);

private:
    void publish_all();
    void publish_title();
    static void poll_timer_cb(lv_timer_t* timer);
    void poll();

    model::BaseModel model_;
    reactive::StringSubject<40> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject current_page_subject_;
    reactive::BoolSubject quit_requested_subject_;
    reactive::BoolSubject nav_focus_subject_;
    reactive::IntSubject log_version_subject_;
    reactive::IntSubject stations_version_subject_;
    reactive::IntSubject status_version_subject_;
    reactive::IntSubject settings_version_subject_;

    platform::runtime::IGateRuntime* runtime_{nullptr};
    igate::Settings fallback_settings_;
    lv_timer_t* poll_timer_{nullptr};
    uint32_t poll_ticks_{0};
    uint64_t seen_log_version_{0};
    uint64_t seen_station_version_{0};
    std::function<void()> settings_listener_;
};

} // namespace viewmodel
