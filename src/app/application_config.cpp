/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD (modifications)
 *
 * SPDX-License-Identifier: MIT
 */

#include "application_config.h"

#include "ax25.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>

namespace app {
namespace {

std::string trim(std::string value) {
    const auto is_not_space = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), is_not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), is_not_space).base(), value.end());
    return value;
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string strip_comment(const std::string& value) {
    const auto pos = value.find_first_of(";#");
    return trim(pos == std::string::npos ? value : value.substr(0, pos));
}

bool parse_bool(const std::string& value, bool& result) {
    const auto v = lowercase(value);
    if (v == "yes" || v == "true" || v == "1" || v == "on") { result = true; return true; }
    if (v == "no" || v == "false" || v == "0" || v == "off") { result = false; return true; }
    return false;
}

bool parse_long(const std::string& value, long long& out) {
    if (value.empty()) return false;
    char* end = nullptr;
    out = std::strtoll(value.c_str(), &end, 0);  // accepts 0x.. too
    return end && *end == '\0';
}

bool parse_float(const std::string& value, float& out) {
    if (value.empty()) return false;
    char* end = nullptr;
    out = std::strtof(value.c_str(), &end);
    return end && *end == '\0';
}

template <typename T>
bool parse_uint(const std::string& value, T& out, long long lo, long long hi) {
    long long v;
    if (!parse_long(value, v) || v < lo || v > hi) return false;
    out = static_cast<T>(v);
    return true;
}

bool parse_int(const std::string& value, int& out) {
    long long v;
    if (!parse_long(value, v) || v < -1 || v > 100000) return false;
    out = static_cast<int>(v);
    return true;
}

std::string format_mhz(uint32_t hz) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%u", hz);
    return buf;
}

bool apply_key(ApplicationConfig& c, const std::string& section, const std::string& key,
               const std::string& raw_value) {
    // Free text values keep '#' and ';' (beacon comment, APRS-IS filter).
    const bool free_text = (section == "station" && key == "comment") || (section == "aprsis" && key == "filter");
    const std::string value = free_text ? trim(raw_value) : strip_comment(raw_value);
    auto& s = c.runtime.settings;
    auto& r = c.runtime.sx1262;
    if (section == "application") {
        if (key == "dark_mode") return parse_bool(value, c.dark_mode);
        return true;
    }
    if (section == "station") {
        if (key == "callsign") {
            const std::string call = aprs::normalize_call(value);
            if (call.empty()) return false;
            s.callsign = call;
            return true;
        }
        if (key == "passcode") {
            if (lowercase(value) == "auto" || value.empty()) { s.passcode = -1; return true; }
            return parse_uint(value, s.passcode, 0, 32767);
        }
        if (key == "latitude") {
            if (value.empty()) { s.position_set = false; return true; }
            if (!igate::parse_coordinate(value, true, s.latitude)) return false;
            s.position_set = true;
            return true;
        }
        if (key == "longitude") return value.empty() || igate::parse_coordinate(value, false, s.longitude);
        if (key == "symbol") {
            if (value.size() != 2) return false;
            s.symbol_table = value[0];
            s.symbol_code = value[1];
            return true;
        }
        if (key == "comment") { s.comment = value.substr(0, 60); return true; }
        return true;
    }
    if (section == "aprsis") {
        if (key == "enabled") return parse_bool(value, s.aprsis_enabled);
        if (key == "server") { if (value.empty()) return false; s.server = value; return true; }
        if (key == "port") return parse_uint(value, s.port, 1, 65535);
        if (key == "filter") { s.filter = value; return true; }
        if (key == "beacon_minutes") return parse_uint(value, s.is_beacon_minutes, 0, 1440);
        if (key == "backend") { c.runtime.aprsis_backend = lowercase(value); return true; }
        return true;
    }
    if (section == "vhf") {
        if (key == "enabled") return parse_bool(value, s.vhf_enabled);
        if (key == "frequency_hz") return parse_uint(value, s.vhf_freq_hz, 24000000, 1766000000);
        if (key == "gain") {
            if (lowercase(value) == "auto") { s.rtl_gain_tenths = -1; return true; }
            float g = 0;
            if (!parse_float(value, g) || g < 0 || g > 60) return false;
            s.rtl_gain_tenths = static_cast<int>(g * 10.0f + 0.5f);
            return true;
        }
        if (key == "ppm") {
            long long v = 0;
            if (!parse_long(value, v) || v < -200 || v > 200) return false;
            s.rtl_ppm = static_cast<int>(v);
            return true;
        }
        if (key == "device") return parse_uint(value, s.rtl_device, 0, 16);
        if (key == "kiss_port") return parse_uint(value, s.kiss_port, 1024, 65535);
        if (key == "backend") { c.runtime.vhf_backend = lowercase(value); return true; }
        if (key == "rtl_fm") { c.runtime.rtl_fm = value; return true; }
        if (key == "direwolf") { c.runtime.direwolf = value; return true; }
        return true;
    }
    if (section == "lora") {
        auto& m = s.lora;
        if (key == "enabled") return parse_bool(value, s.lora_enabled);
        if (key == "frequency_hz") return parse_uint(value, m.freq_hz, 150000000, 960000000);
        if (key == "bandwidth_hz") return parse_uint(value, m.bandwidth_hz, 7800, 500000);
        if (key == "spreading_factor") return parse_uint(value, m.spreading_factor, 5, 12);
        if (key == "coding_rate") return parse_uint(value, m.coding_rate, 5, 8);
        if (key == "sync_word") return parse_uint(value, m.sync_word, 0, 255);
        if (key == "preamble") return parse_uint(value, m.preamble, 6, 65535);
        if (key == "tx_power_dbm") {
            long long v = 0;
            if (!parse_long(value, v) || v < -9 || v > 22) return false;
            s.lora_tx_power_dbm = static_cast<int>(v);
            return true;
        }
        if (key == "gate_to_aprsis") return parse_bool(value, s.lora_gate);
        if (key == "beacon_minutes") return parse_uint(value, s.lora_beacon_minutes, 0, 1440);
        if (key == "bridge_vhf") return parse_bool(value, s.lora_bridge);
        if (key == "bridge_interval_s") return parse_uint(value, s.bridge_interval_s, 5, 3600);
        if (key == "path") {
            if (!value.empty() && !aprs::valid_ax25_call(value)) return false;
            s.lora_path = value;
            return true;
        }
        if (key == "backend") { c.runtime.lora_backend = lowercase(value); return true; }
        return true;
    }
    if (section == "radio") {
        if (key == "spi_device") { r.spi.path = value; return true; }
        if (key == "spi_speed_hz") return parse_uint(value, r.spi.speed_hz, 100000, 16000000);
        if (key == "gpio_chip") { r.gpio_chip = value; return true; }
        if (key == "pin_reset") return parse_int(value, r.pin_reset);
        if (key == "pin_busy") return parse_int(value, r.pin_busy);
        if (key == "pin_rxen") return parse_int(value, r.pin_rxen);
        if (key == "pin_txen") return parse_int(value, r.pin_txen);
        if (key == "tcxo_voltage") return parse_float(value, r.tcxo_voltage);
        if (key == "dio2_rf_switch") return parse_bool(value, r.dio2_rf_switch);
        if (key == "use_dcdc") return parse_bool(value, r.use_dcdc);
        if (key == "rx_boosted_gain") return parse_bool(value, r.rx_boosted_gain);
        if (key == "power_switch") { r.power_switch = value == "none" ? "" : value; return true; }
        if (key == "power_on_delay_ms") return parse_uint(value, r.power_on_delay_ms, 0, 5000);
        if (key == "antenna_switch_i2c") { r.antenna_switch_i2c = value; return true; }
        if (key == "antenna_switch_address") return parse_uint(value, r.antenna_switch_address, 0x03, 0x77);
        if (key == "antenna_switch_pin") return parse_int(value, r.antenna_switch_pin) && r.antenna_switch_pin <= 7;
        return true;
    }
    return true;
}

} // namespace

bool load_application_config(const std::string& path, ApplicationConfig& config, std::string& error) {
    error.clear();
    std::ifstream input(path);
    if (!input) {
        error = "could not open file";
        return false;
    }
    std::string section;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        line = trim(line);
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = lowercase(trim(line.substr(1, line.size() - 2)));
            continue;
        }
        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        const auto key = lowercase(trim(line.substr(0, separator)));
        if (!apply_key(config, section, key, line.substr(separator + 1))) {
            if (!error.empty()) error += "; ";
            error += "bad " + key + " at line " + std::to_string(line_number);
        }
    }
    return true;
}

bool save_application_config(const std::string& path, const ApplicationConfig& config, std::string& error) {
    error.clear();
    const std::filesystem::path config_path(path);
    if (const auto parent = config_path.parent_path(); !parent.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "could not create parent directory: " + ec.message();
            return false;
        }
    }

    const auto& s = config.runtime.settings;
    const auto& rt = config.runtime;
    char sync[8];
    std::snprintf(sync, sizeof(sync), "0x%02X", s.lora.sync_word);
    char gain[16];
    if (s.rtl_gain_tenths < 0) {
        std::snprintf(gain, sizeof(gain), "auto");
    } else {
        std::snprintf(gain, sizeof(gain), "%.1f", s.rtl_gain_tenths / 10.0);
    }
    const std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> managed = {
        {"application", {{"dark_mode", config.dark_mode ? "yes" : "no"}}},
        {"station",
         {{"callsign", s.callsign},
          {"passcode", s.passcode < 0 ? "auto" : std::to_string(s.passcode)},
          {"latitude", s.position_set ? igate::format_coordinate(s.latitude, true) : ""},
          {"longitude", s.position_set ? igate::format_coordinate(s.longitude, false) : ""},
          {"symbol", igate::symbol_string(s)},
          {"comment", s.comment}}},
        {"aprsis",
         {{"enabled", s.aprsis_enabled ? "yes" : "no"},
          {"server", s.server},
          {"port", std::to_string(s.port)},
          {"filter", s.filter},
          {"beacon_minutes", std::to_string(s.is_beacon_minutes)},
          {"backend", rt.aprsis_backend}}},
        {"vhf",
         {{"enabled", s.vhf_enabled ? "yes" : "no"},
          {"frequency_hz", format_mhz(s.vhf_freq_hz)},
          {"gain", gain},
          {"ppm", std::to_string(s.rtl_ppm)},
          {"device", std::to_string(s.rtl_device)},
          {"kiss_port", std::to_string(s.kiss_port)},
          {"backend", rt.vhf_backend},
          {"rtl_fm", rt.rtl_fm},
          {"direwolf", rt.direwolf}}},
        {"lora",
         {{"enabled", s.lora_enabled ? "yes" : "no"},
          {"frequency_hz", format_mhz(s.lora.freq_hz)},
          {"bandwidth_hz", std::to_string(s.lora.bandwidth_hz)},
          {"spreading_factor", std::to_string(s.lora.spreading_factor)},
          {"coding_rate", std::to_string(s.lora.coding_rate)},
          {"sync_word", sync},
          {"preamble", std::to_string(s.lora.preamble)},
          {"tx_power_dbm", std::to_string(s.lora_tx_power_dbm)},
          {"gate_to_aprsis", s.lora_gate ? "yes" : "no"},
          {"beacon_minutes", std::to_string(s.lora_beacon_minutes)},
          {"bridge_vhf", s.lora_bridge ? "yes" : "no"},
          {"bridge_interval_s", std::to_string(s.bridge_interval_s)},
          {"path", s.lora_path},
          {"backend", rt.lora_backend}}},
    };

    // Keep everything outside the managed sections untouched.
    // Lines before the first section (file header comments) stay on top.
    std::vector<std::string> preamble;
    std::vector<std::string> kept;
    {
        std::ifstream input(path);
        std::string line;
        bool skipping = false;
        bool in_preamble = true;
        while (std::getline(input, line)) {
            const auto t = trim(line);
            if (t.size() >= 2 && t.front() == '[' && t.back() == ']') {
                const auto name = lowercase(trim(t.substr(1, t.size() - 2)));
                skipping = name == "application" || name == "station" || name == "aprsis" ||
                           name == "vhf" || name == "lora";
                in_preamble = false;
            }
            if (in_preamble) {
                preamble.push_back(line);
            } else if (!skipping) {
                kept.push_back(line);
            }
        }
    }
    while (!preamble.empty() && trim(preamble.back()).empty()) {
        preamble.pop_back();
    }
    while (!kept.empty() && trim(kept.back()).empty()) {
        kept.pop_back();
    }

    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        error = "could not open file for writing";
        return false;
    }
    for (const auto& line : preamble) {
        output << line << '\n';
    }
    if (!preamble.empty()) {
        output << '\n';
    }
    for (const auto& [name, values] : managed) {
        output << '[' << name << "]\n";
        for (const auto& [k, v] : values) {
            output << k << '=' << v << '\n';
        }
        output << '\n';
    }
    for (const auto& line : kept) {
        output << line << '\n';
    }
    if (!output) {
        error = "failed while writing file";
        return false;
    }
    return true;
}

} // namespace app
