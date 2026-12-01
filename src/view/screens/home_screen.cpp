/*
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "home_screen.h"

#include "bindings.h"
#include "screen_utils.h"

#include <chrono>
#include <cstdio>
#include <string>

namespace screen {
namespace {

constexpr const char* kTags[] = {"VHF", "NET", "LoRa"};
constexpr int32_t kRowY = 20;
constexpr int32_t kRowH = 24;

enum class Tone { Off, Busy, Ok, Bad };

lv_color_t tone_color(Tone tone, const view::ThemePalette& c) {
    switch (tone) {
        case Tone::Ok: return c.success;
        case Tone::Busy: return c.warning;
        case Tone::Bad: return c.error;
        default: return c.text_disabled;
    }
}

} // namespace

HomeScreen::HomeScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void HomeScreen::build_content(lv_obj_t* content) {
    auto& vm = view_model();
    const auto* big = ui::font(assets(), 14, true);
    const auto* small = ui::font(assets(), 12);
    const auto* bold = ui::font(assets(), 12, true);
    const auto* tiny = ui::font(assets(), 10);

    call_label_ = ui::label(content, big, 6, 1, 140, LV_LABEL_LONG_DOT);
    gate_label_ = ui::label(content, bold, 146, 2, 168, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(gate_label_, LV_TEXT_ALIGN_RIGHT, 0);

    for (std::size_t i = 0; i < kServices; ++i) {
        const int32_t y = kRowY + static_cast<int32_t>(i) * kRowH;
        auto* tag = ui::panel(content, 4, y + 2, 38, 20);
        lv_obj_set_style_radius(tag, 4, 0);
        lv_obj_set_style_bg_opa(tag, LV_OPA_COVER, 0);
        tag_panels_[i] = tag;
        tag_labels_[i] = ui::label(tag, bold, 0, 3, 38);
        lv_obj_set_style_text_align(tag_labels_[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(tag_labels_[i], kTags[i]);
        main_labels_[i] = ui::label(content, small, 48, y, 200, LV_LABEL_LONG_DOT);
        sub_labels_[i] = ui::label(content, tiny, 48, y + 13, 200, LV_LABEL_LONG_DOT);
        count_labels_[i] = ui::label(content, bold, 248, y, 68, LV_LABEL_LONG_CLIP);
        count_sub_labels_[i] = ui::label(content, tiny, 248, y + 13, 68, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_align(count_labels_[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_align(count_sub_labels_[i], LV_TEXT_ALIGN_RIGHT, 0);
    }
    footer_label_ = ui::label(content, tiny, 6, kRowY + 3 * kRowH + 3, 308, LV_LABEL_LONG_DOT);

    reactive::observe_obj(content, vm.status_version_subject(), refresh_cb, this);
    reactive::observe_obj(content, vm.settings_version_subject(), refresh_cb, this);
    reactive::observe_obj(content, vm.dark_mode_subject(), refresh_cb, this);
    refresh();
}

void HomeScreen::refresh() {
    auto& vm = view_model();
    const auto colors = view::palette(vm.is_dark_mode());
    auto* rt = vm.runtime();
    const auto& s = vm.settings();
    char buf[128];
    char sub[128];

    lv_label_set_text(call_label_, igate::callsign_configured(s) ? s.callsign.c_str() : "NO CALLSIGN");
    lv_obj_set_style_text_color(call_label_, igate::callsign_configured(s) ? colors.primary : colors.error, 0);
    if (!rt) {
        return;
    }
    const auto& core = rt->core();
    const auto& st = core.stats();
    const std::string blocker = core.gate_blocker();
    if (blocker.empty()) {
        std::snprintf(buf, sizeof(buf), "GATING  %u", st.gated);
        lv_obj_set_style_text_color(gate_label_, colors.success, 0);
    } else {
        std::snprintf(buf, sizeof(buf), "%s", blocker.c_str());
        lv_obj_set_style_text_color(gate_label_, colors.warning, 0);
    }
    lv_label_set_text(gate_label_, buf);

    const auto now = std::chrono::steady_clock::now();
    Tone tones[kServices] = {Tone::Off, Tone::Off, Tone::Off};

    // ---- VHF ----
    {
        const auto v = rt->vhf_status();
        if (!s.vhf_enabled) {
            std::snprintf(buf, sizeof(buf), "%s MHz  off", ui::mhz(s.vhf_freq_hz).c_str());
            std::snprintf(sub, sizeof(sub), "RTL-SDR receiver disabled (Cfg)");
        } else {
            std::snprintf(buf, sizeof(buf), "%s MHz  %s", ui::mhz(s.vhf_freq_hz).c_str(),
                          v.state == platform::vhf::VhfState::Running ? "receiving" : platform::vhf::vhf_state_name(v.state));
            if (v.state == platform::vhf::VhfState::Running) {
                tones[0] = Tone::Ok;
                if (v.last_dw_level >= 0) {
                    std::snprintf(sub, sizeof(sub), "audio %.0f dBFS   last lvl %d", v.audio_dbfs, v.last_dw_level);
                } else {
                    std::snprintf(sub, sizeof(sub), "audio %.0f dBFS   rtl_fm + direwolf", v.audio_dbfs);
                }
            } else if (v.state == platform::vhf::VhfState::Error) {
                tones[0] = Tone::Bad;
                std::snprintf(sub, sizeof(sub), "%s", v.error.c_str());
            } else {
                tones[0] = Tone::Busy;
                std::snprintf(sub, sizeof(sub), "%s", v.error.empty() ? "starting rtl_fm + direwolf" : v.error.c_str());
            }
        }
        lv_label_set_text(main_labels_[0], buf);
        lv_label_set_text(sub_labels_[0], sub);
        std::snprintf(buf, sizeof(buf), "RX %u", st.vhf_rx);
        lv_label_set_text(count_labels_[0], buf);
        std::snprintf(buf, sizeof(buf), "bad %u", st.vhf_bad);
        lv_label_set_text(count_sub_labels_[0], buf);
    }
    // ---- APRS-IS ----
    {
        const auto n = rt->is_status();
        using platform::net::IsState;
        if (!s.aprsis_enabled) {
            std::snprintf(buf, sizeof(buf), "APRS-IS off");
            std::snprintf(sub, sizeof(sub), "gating disabled (Cfg)");
        } else if (!igate::callsign_configured(s)) {
            tones[1] = Tone::Bad;
            std::snprintf(buf, sizeof(buf), "APRS-IS waiting");
            std::snprintf(sub, sizeof(sub), "set your callsign in Cfg (8)");
        } else if (n.state == IsState::Connected) {
            tones[1] = n.verified ? Tone::Ok : Tone::Busy;
            std::snprintf(buf, sizeof(buf), "%s  %s", n.server_name.empty() ? s.server.c_str() : n.server_name.c_str(),
                          n.verified ? "verified" : "UNVERIFIED");
            const int up = static_cast<int>(
                std::chrono::duration_cast<std::chrono::seconds>(now - n.connected_since).count());
            if (n.verified) {
                std::snprintf(sub, sizeof(sub), "up %s   %s", ui::duration(up).c_str(), n.peer.c_str());
            } else {
                std::snprintf(sub, sizeof(sub), "check passcode: packets are dropped");
            }
        } else {
            tones[1] = n.state == IsState::Error ? Tone::Bad : Tone::Busy;
            std::snprintf(buf, sizeof(buf), "%s  %s", s.server.c_str(), platform::net::is_state_name(n.state));
            std::snprintf(sub, sizeof(sub), "%s", n.error.empty() ? "connecting..." : n.error.c_str());
        }
        lv_label_set_text(main_labels_[1], buf);
        lv_label_set_text(sub_labels_[1], sub);
        std::snprintf(buf, sizeof(buf), "TX %u", n.lines_tx);
        lv_label_set_text(count_labels_[1], buf);
        std::snprintf(buf, sizeof(buf), "RX %u", n.lines_rx);
        lv_label_set_text(count_sub_labels_[1], buf);
    }
    // ---- LoRa ----
    {
        const auto l = rt->lora_status();
        using platform::radio::LoraState;
        std::snprintf(buf, sizeof(buf), "%s SF%u  %s", ui::mhz(s.lora.freq_hz).c_str(), s.lora.spreading_factor,
                      s.lora_enabled ? platform::radio::lora_state_name(l.state) : "off");
        if (!s.lora_enabled) {
            std::snprintf(sub, sizeof(sub), "Cap LoRa-1262 disabled (Cfg)");
        } else if (l.state == LoraState::Listening || l.state == LoraState::Transmitting) {
            tones[2] = l.state == LoraState::Transmitting ? Tone::Busy : Tone::Ok;
            if (l.rx > 0) {
                std::snprintf(sub, sizeof(sub), "noise %.0f dBm  last %.0f dBm %.1f dB", l.noise_dbm, l.last_rssi,
                              l.last_snr);
            } else {
                std::snprintf(sub, sizeof(sub), "noise %.0f dBm  %s%s", l.noise_dbm,
                              s.lora_gate ? "RX>NET" : "RX only", s.lora_bridge ? "  VHF>LoRa" : "");
            }
        } else if (l.state == LoraState::Error) {
            tones[2] = Tone::Bad;
            std::snprintf(sub, sizeof(sub), "%s", l.error.c_str());
        } else {
            tones[2] = Tone::Busy;
            std::snprintf(sub, sizeof(sub), "starting SX1262...");
        }
        lv_label_set_text(main_labels_[2], buf);
        lv_label_set_text(sub_labels_[2], sub);
        std::snprintf(buf, sizeof(buf), "RX %u", st.lora_rx);
        lv_label_set_text(count_labels_[2], buf);
        std::snprintf(buf, sizeof(buf), "TX %u", l.tx);
        lv_label_set_text(count_sub_labels_[2], buf);
    }

    for (std::size_t i = 0; i < kServices; ++i) {
        lv_obj_set_style_bg_color(tag_panels_[i], tone_color(tones[i], colors), 0);
        lv_obj_set_style_text_color(tag_labels_[i], colors.background, 0);
        lv_obj_set_style_text_color(main_labels_[i], colors.text, 0);
        lv_obj_set_style_text_color(sub_labels_[i], tones[i] == Tone::Bad ? colors.error : colors.text, 0);
        lv_obj_set_style_text_opa(sub_labels_[i], tones[i] == Tone::Bad ? LV_OPA_COVER : LV_OPA_70, 0);
        lv_obj_set_style_text_color(count_labels_[i], colors.primary, 0);
        lv_obj_set_style_text_color(count_sub_labels_[i], colors.text, 0);
        lv_obj_set_style_text_opa(count_sub_labels_[i], LV_OPA_70, 0);
    }

    // ---- footer: beacons ----
    const int is_s = core.seconds_to_is_beacon(now);
    const int lr_s = core.seconds_to_lora_beacon(now);
    std::string footer = "Beacon NET ";
    footer += is_s >= 0 ? ui::duration(is_s) : (s.position_set ? "-" : "no position");
    footer += "   LoRa ";
    footer += lr_s >= 0 ? ui::duration(lr_s) : (s.lora_beacon_minutes ? "-" : "off");
    std::snprintf(buf, sizeof(buf), "   dupes %u  B=beacon", st.dupes);
    footer += buf;
    lv_label_set_text(footer_label_, footer.c_str());
    lv_obj_set_style_text_color(footer_label_, colors.text, 0);
    lv_obj_set_style_text_opa(footer_label_, LV_OPA_70, 0);
}

bool HomeScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return false;
    }
    switch (key) {
        case 'b':
        case 'B':
            view_model().beacon_now();
            return true;
        case LV_KEY_ENTER:
            view_model().show_page(model::AppPage::Log);
            return true;
        case 't':
        case 'T':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

void HomeScreen::refresh_cb(lv_observer_t* observer, lv_subject_t*) {
    auto* self = static_cast<HomeScreen*>(lv_observer_get_user_data(observer));
    if (self) {
        self->refresh();
    }
}

} // namespace screen
