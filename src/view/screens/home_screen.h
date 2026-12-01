/*
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Dashboard: station, gating state, VHF / APRS-IS / LoRa service rows, beacons.
 */

#pragma once

#include "base_screen.h"

#include <array>

namespace screen {

class HomeScreen : public BaseScreen {
public:
    HomeScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    bool handle_key(uint32_t key, bool long_pressed) override;

private:
    static constexpr std::size_t kServices = 3;

    void build_content(lv_obj_t* content) override;
    void refresh();
    static void refresh_cb(lv_observer_t* observer, lv_subject_t* subject);

    lv_obj_t* call_label_{nullptr};
    lv_obj_t* gate_label_{nullptr};
    std::array<lv_obj_t*, kServices> tag_panels_{};
    std::array<lv_obj_t*, kServices> tag_labels_{};
    std::array<lv_obj_t*, kServices> main_labels_{};
    std::array<lv_obj_t*, kServices> sub_labels_{};
    std::array<lv_obj_t*, kServices> count_labels_{};
    std::array<lv_obj_t*, kServices> count_sub_labels_{};
    lv_obj_t* footer_label_{nullptr};
};

} // namespace screen
