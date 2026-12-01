/*
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "log_screen.h"

#include "bindings.h"
#include "screen_utils.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace screen {
namespace {

constexpr const char* kFilterNames[] = {"all", "RF", "gated"};

bool passes(const igate::PacketRecord& rec, int filter) {
    switch (filter) {
        case 1: return rec.origin == igate::Origin::Vhf || rec.origin == igate::Origin::Lora;
        case 2: return rec.gated;
        default: return true;
    }
}

} // namespace

LogScreen::LogScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void LogScreen::build_content(lv_obj_t* content) {
    auto& vm = view_model();
    const auto* small = ui::font(assets(), 12);
    const auto* tiny = ui::font(assets(), 10);
    const auto* tiny_bold = ui::font(assets(), 10, true);

    header_label_ = ui::label(content, tiny, 6, 1, 308, LV_LABEL_LONG_DOT);
    reactive::bind_theme(header_label_, vm.dark_mode_subject(), reactive::ThemeRole::Text);

    for (std::size_t i = 0; i < kRows; ++i) {
        auto* row = ui::panel(content, 2, 14 + static_cast<int32_t>(i) * 16, 316, 16);
        lv_obj_set_style_radius(row, 3, 0);
        row_panels_[i] = row;
        tag_labels_[i] = ui::label(row, tiny_bold, 3, 2, 28);
        mark_labels_[i] = ui::label(row, tiny_bold, 31, 2, 10);
        row_labels_[i] = ui::label(row, small, 42, 1, 272, LV_LABEL_LONG_DOT);
    }

    detail_ = lv_obj_create(content);
    lv_obj_remove_style_all(detail_);
    lv_obj_set_size(detail_, 320, 110);
    lv_obj_set_pos(detail_, 0, 0);
    lv_obj_set_style_bg_opa(detail_, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(detail_, 6, 0);
    lv_obj_set_style_pad_ver(detail_, 2, 0);
    lv_obj_set_scroll_dir(detail_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(detail_, LV_SCROLLBAR_MODE_ACTIVE);
    detail_label_ = lv_label_create(detail_);
    lv_obj_set_width(detail_label_, 300);
    lv_label_set_long_mode(detail_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(detail_label_, small, 0);
    lv_obj_add_flag(detail_, LV_OBJ_FLAG_HIDDEN);

    reactive::observe_obj(content, vm.log_version_subject(), refresh_cb, this);
    reactive::observe_obj(content, vm.dark_mode_subject(), refresh_cb, this);
    refresh();
}

int LogScreen::selected_index() {
    const auto* core = view_model().core();
    if (!core) return -1;
    const auto& log = core->log();
    int first = -1;
    for (std::size_t i = 0; i < log.size(); ++i) {
        if (!passes(log[i], filter_)) continue;
        if (first < 0) first = static_cast<int>(i);
        if (log[i].seq == selected_seq_) return static_cast<int>(i);
    }
    return first;
}

void LogScreen::refresh() {
    auto& vm = view_model();
    const auto colors = view::palette(vm.is_dark_mode());
    lv_obj_set_style_bg_color(detail_, colors.surface, 0);
    lv_obj_set_style_text_color(detail_label_, colors.text, 0);
    const auto* core = vm.core();
    if (!core) return;
    const auto& log = core->log();

    // Indices of the visible (filtered) records.
    std::vector<std::size_t> idx;
    idx.reserve(log.size());
    for (std::size_t i = 0; i < log.size(); ++i) {
        if (passes(log[i], filter_)) idx.push_back(i);
    }
    if (follow_newest_ && !idx.empty()) {
        selected_seq_ = log[idx.front()].seq;
    }
    int sel = -1;
    for (std::size_t k = 0; k < idx.size(); ++k) {
        if (log[idx[k]].seq == selected_seq_) sel = static_cast<int>(k);
    }
    if (sel < 0 && !idx.empty()) {
        sel = 0;
        selected_seq_ = log[idx[0]].seq;
    }
    if (sel >= 0) {
        if (static_cast<std::size_t>(sel) < top_) top_ = static_cast<std::size_t>(sel);
        if (static_cast<std::size_t>(sel) >= top_ + kRows) top_ = static_cast<std::size_t>(sel) - kRows + 1;
    } else {
        top_ = 0;
    }

    if (idx.empty()) {
        lv_label_set_text_fmt(header_label_, "No packets (%s) yet - listening on VHF / LoRa / NET",
                              kFilterNames[filter_]);
    } else {
        const auto& st = core->stats();
        lv_label_set_text_fmt(header_label_, "%u/%u %s  gated %u  ENTER detail  G filter  E clear",
                              static_cast<unsigned>(sel + 1), static_cast<unsigned>(idx.size()),
                              kFilterNames[filter_], st.gated);
    }

    for (std::size_t i = 0; i < kRows; ++i) {
        const std::size_t k = top_ + i;
        auto* row = row_panels_[i];
        if (k >= idx.size()) {
            lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
        const auto& rec = log[idx[k]];
        const bool selected = static_cast<int>(k) == sel;
        lv_obj_set_style_bg_color(row, colors.primary, 0);
        lv_obj_set_style_bg_opa(row, selected ? LV_OPA_30 : LV_OPA_TRANSP, 0);
        lv_label_set_text(tag_labels_[i], ui::origin_short(rec.origin));
        lv_obj_set_style_text_color(tag_labels_[i], ui::origin_color(rec.origin, colors), 0);
        // Mark: '^' gated to APRS-IS, '>' bridged to LoRa, '.' not gated
        const char* mark = rec.gated ? "^" : (rec.bridged ? ">" : "");
        if (rec.origin == igate::Origin::Vhf || rec.origin == igate::Origin::Lora) {
            if (!rec.gated && !rec.bridged) mark = "x";
        }
        lv_label_set_text(mark_labels_[i], mark);
        lv_obj_set_style_text_color(mark_labels_[i], rec.gated ? colors.success : colors.text_disabled, 0);
        const std::string text = ui::time_hms(rec.time).substr(0, 5) + " " + rec.tnc2;
        lv_label_set_text(row_labels_[i], text.c_str());
        lv_obj_set_style_text_color(row_labels_[i], colors.text, 0);
    }
}

void LogScreen::open_detail() {
    const auto* core = view_model().core();
    const int sel = selected_index();
    if (!core || sel < 0) return;
    const auto& rec = core->log()[static_cast<std::size_t>(sel)];
    const auto& d = rec.decoded;
    char buf[200];
    std::string text;
    std::snprintf(buf, sizeof(buf), "#%llu  %s  %s  %s\n", static_cast<unsigned long long>(rec.seq),
                  igate::origin_tag(rec.origin), ui::time_hms(rec.time).c_str(), aprs::info_type_name(d.type));
    text += buf;
    if (rec.gated) {
        text += "Gated to APRS-IS\n";
    } else if (!rec.note.empty()) {
        text += "Not gated: " + rec.note + "\n";
    }
    if (rec.bridged) text += "Bridged to LoRa\n";
    if (rec.has_rf_level) {
        std::snprintf(buf, sizeof(buf), "RSSI %.1f dBm  SNR %.2f dB\n", rec.rssi_dbm, rec.snr_db);
        text += buf;
    }
    text += "\n" + rec.tnc2 + "\n\n";
    if (d.has_position) {
        std::snprintf(buf, sizeof(buf), "Position %.5f %.5f  %s\n", d.latitude, d.longitude,
                      aprs::maidenhead(d.latitude, d.longitude).c_str());
        text += buf;
        const char* sym = aprs::symbol_name(d.symbol_table, d.symbol_code);
        std::snprintf(buf, sizeof(buf), "Symbol %c%c %s%s\n", d.symbol_table, d.symbol_code, sym,
                      d.compressed ? "  (compressed)" : "");
        text += buf;
        const auto& s = view_model().settings();
        if (s.position_set) {
            const double km = aprs::distance_km(s.latitude, s.longitude, d.latitude, d.longitude);
            const double brg = aprs::bearing_deg(s.latitude, s.longitude, d.latitude, d.longitude);
            std::snprintf(buf, sizeof(buf), "Distance %s  bearing %.0f %s\n", ui::distance(km).c_str(), brg,
                          aprs::compass_point(brg));
            text += buf;
        }
        if (d.speed_kmh >= 0 || d.course >= 0) {
            std::snprintf(buf, sizeof(buf), "Speed %d km/h  course %d\n", d.speed_kmh < 0 ? 0 : d.speed_kmh,
                          d.course < 0 ? 0 : d.course);
            text += buf;
        }
    }
    if (!d.name.empty()) text += std::string(d.type == aprs::InfoType::Item ? "Item " : "Object ") + d.name +
                                 (d.killed ? " (killed)" : "") + "\n";
    if (!d.addressee.empty()) text += "To " + d.addressee + ": " + aprs::printable(d.text) + "\n";
    else if (!d.text.empty()) text += aprs::printable(d.text) + "\n";
    if (!d.comment.empty()) text += "Comment: " + aprs::printable(d.comment) + "\n";
    lv_label_set_text(detail_label_, text.c_str());
    lv_obj_scroll_to_y(detail_, 0, LV_ANIM_OFF);
    lv_obj_remove_flag(detail_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(detail_);
}

void LogScreen::close_detail() {
    lv_obj_add_flag(detail_, LV_OBJ_FLAG_HIDDEN);
}

bool LogScreen::handle_key(uint32_t key, bool long_pressed) {
    auto& vm = view_model();
    const bool detail_open = !lv_obj_has_flag(detail_, LV_OBJ_FLAG_HIDDEN);
    if (detail_open) {
        switch (key) {
            case LV_KEY_UP: lv_obj_scroll_by_bounded(detail_, 0, long_pressed ? 90 : 30, LV_ANIM_ON); return true;
            case LV_KEY_DOWN: lv_obj_scroll_by_bounded(detail_, 0, long_pressed ? -90 : -30, LV_ANIM_ON); return true;
            case LV_KEY_ESC:
            case LV_KEY_ENTER:
            case LV_KEY_BACKSPACE:
                if (!long_pressed) close_detail();
                return !long_pressed;
            default: return false;
        }
    }
    const auto* core = vm.core();
    if (!core) return false;
    const auto& log = core->log();
    std::vector<std::size_t> idx;
    for (std::size_t i = 0; i < log.size(); ++i) {
        if (passes(log[i], filter_)) idx.push_back(i);
    }
    int sel = -1;
    for (std::size_t k = 0; k < idx.size(); ++k) {
        if (log[idx[k]].seq == selected_seq_) sel = static_cast<int>(k);
    }
    const int step = long_pressed ? 5 : 1;
    switch (key) {
        case LV_KEY_UP:
            if (sel > 0) selected_seq_ = log[idx[static_cast<std::size_t>(std::max(0, sel - step))]].seq;
            follow_newest_ = !idx.empty() && selected_seq_ == log[idx[0]].seq;
            refresh();
            return true;
        case LV_KEY_DOWN:
            if (sel >= 0 && sel + 1 < static_cast<int>(idx.size()))
                selected_seq_ = log[idx[static_cast<std::size_t>(std::min<int>(sel + step, static_cast<int>(idx.size()) - 1))]].seq;
            follow_newest_ = !idx.empty() && selected_seq_ == log[idx[0]].seq;
            refresh();
            return true;
        default:
            break;
    }
    if (long_pressed) return false;
    switch (key) {
        case LV_KEY_ENTER:
            open_detail();
            return true;
        case 'e':
        case 'E':
            vm.clear_log();
            selected_seq_ = 0;
            top_ = 0;
            follow_newest_ = true;
            return true;
        case 'g':
        case 'G':
        case 'r':
        case 'R':
            filter_ = (filter_ + 1) % 3;
            follow_newest_ = true;
            top_ = 0;
            refresh();
            return true;
        default:
            return false;
    }
}

void LogScreen::refresh_cb(lv_observer_t* observer, lv_subject_t*) {
    auto* self = static_cast<LogScreen*>(lv_observer_get_user_data(observer));
    if (self) {
        self->refresh();
    }
}

} // namespace screen
