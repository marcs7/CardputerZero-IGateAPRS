/*
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "igate_runtime.h"

#include "net/aprsis_client.h"
#include "vhf/direwolf_receiver.h"

#if USE_DESKTOP
#include "sim/sim_sources.h"
#endif

#include <chrono>
#include <cstdio>

namespace platform::runtime {
namespace {

bool same_modem(const igate::LoraModem& a, const igate::LoraModem& b) {
    return a.freq_hz == b.freq_hz && a.bandwidth_hz == b.bandwidth_hz && a.spreading_factor == b.spreading_factor &&
           a.coding_rate == b.coding_rate && a.sync_word == b.sync_word && a.preamble == b.preamble &&
           a.iq_inverted == b.iq_inverted && a.crc_on == b.crc_on;
}

} // namespace

std::string resolve_backend(const std::string& requested, const char* device_default) {
#if USE_DESKTOP
    if (requested.empty() || requested == "auto") {
        return "sim";
    }
    return requested;
#else
    // The simulator is not built into the device binary.
    if (requested.empty() || requested == "auto" || requested == "sim") {
        return device_default;
    }
    return requested;
#endif
}

IGateRuntime::IGateRuntime(RuntimeConfig config) : config_(std::move(config)), core_(config_.settings) {
    vhf_backend_ = resolve_backend(config_.vhf_backend, "direwolf");
    lora_backend_ = resolve_backend(config_.lora_backend, "sx1262");
    is_backend_ = resolve_backend(config_.aprsis_backend, "tcp");

#if USE_DESKTOP
    if (vhf_backend_ == "sim") {
        vhf_ = std::make_unique<sim::SimVhfSource>();
    }
    if (is_backend_ == "sim") {
        aprsis_ = std::make_unique<sim::SimAprsIs>();
    }
    if (lora_backend_ == "sim") {
        lora_ = std::make_unique<radio::LoraService>(std::make_unique<sim::SimLoraRadio>());
    }
#endif
    if (!vhf_) {
        vhf_ = std::make_unique<vhf::DirewolfReceiver>();
    }
    if (!aprsis_) {
        aprsis_ = std::make_unique<net::AprsIsClient>();
    }
    if (!lora_) {
        lora_ = std::make_unique<radio::LoraService>(std::make_unique<radio::Sx1262>(config_.sx1262));
    }

    core_.set_aprsis([this](const std::string& line) { return aprsis_->send(line); },
                     [this] { return aprsis_->ready(); });
    core_.set_lora([this](const std::vector<uint8_t>& payload) { return lora_->transmit(payload); },
                   [this] { return lora_->ready(); });
}

IGateRuntime::~IGateRuntime() {
    stop();
}

void IGateRuntime::start_vhf() {
    vhf_->stop();
    if (!config_.settings.vhf_enabled) {
        return;
    }
    vhf::VhfConfig c;
    c.freq_hz = config_.settings.vhf_freq_hz;
    c.gain_tenths = config_.settings.rtl_gain_tenths;
    c.ppm = config_.settings.rtl_ppm;
    c.device = config_.settings.rtl_device;
    c.kiss_port = config_.settings.kiss_port;
    c.rtl_fm = config_.rtl_fm;
    c.direwolf = config_.direwolf;
    c.work_dir = config_.work_dir;
    vhf_->start(c);
}

void IGateRuntime::start_aprsis() {
    aprsis_->stop();
    const auto& s = config_.settings;
    if (!s.aprsis_enabled || !igate::callsign_configured(s)) {
        return;
    }
    net::AprsIsConfig c;
    c.server = s.server;
    c.port = s.port;
    c.callsign = aprs::normalize_call(s.callsign);
    c.passcode = igate::effective_passcode(s);
    c.filter = s.filter;
    c.software = igate::kSoftware;
    c.version = config_.version;
    aprsis_->start(c);
}

void IGateRuntime::start_lora() {
    lora_->stop();
    if (!config_.settings.lora_enabled) {
        return;
    }
    lora_->start(config_.settings.lora, config_.settings.lora_tx_power_dbm);
}

void IGateRuntime::start() {
    if (started_) {
        return;
    }
    started_ = true;
    start_vhf();
    start_aprsis();
    start_lora();
}

void IGateRuntime::stop() {
    if (!started_) {
        return;
    }
    started_ = false;
    vhf_->stop();
    aprsis_->stop();
    lora_->stop();
}

void IGateRuntime::apply_settings(const igate::Settings& next) {
    const igate::Settings prev = config_.settings;
    config_.settings = next;
    core_.set_settings(next, std::chrono::steady_clock::now());
    if (!started_) {
        return;
    }
    if (prev.vhf_enabled != next.vhf_enabled || prev.vhf_freq_hz != next.vhf_freq_hz ||
        prev.rtl_gain_tenths != next.rtl_gain_tenths || prev.rtl_ppm != next.rtl_ppm ||
        prev.rtl_device != next.rtl_device || prev.kiss_port != next.kiss_port) {
        start_vhf();
    }
    if (prev.aprsis_enabled != next.aprsis_enabled || prev.server != next.server || prev.port != next.port ||
        aprs::normalize_call(prev.callsign) != aprs::normalize_call(next.callsign) ||
        prev.passcode != next.passcode || prev.filter != next.filter) {
        start_aprsis();
    }
    if (prev.lora_enabled != next.lora_enabled || !same_modem(prev.lora, next.lora) ||
        prev.lora_tx_power_dbm != next.lora_tx_power_dbm) {
        start_lora();
    }
}

void IGateRuntime::poll() {
    const auto now = std::chrono::steady_clock::now();
    const auto wall = std::chrono::system_clock::now();
    std::vector<uint8_t> frame;
    int budget = 32;
    while (budget-- > 0 && vhf_->poll(frame)) {
        core_.on_vhf_frame(frame, now, wall);
    }
    radio::LoraRx rx;
    budget = 16;
    while (budget-- > 0 && lora_->poll(rx)) {
        core_.on_lora_payload(rx.data, rx.rssi_dbm, rx.snr_db, rx.crc_error, now, wall);
    }
    std::string line;
    budget = 32;
    while (budget-- > 0 && aprsis_->poll_line(line)) {
        core_.on_aprsis_line(line, now, wall);
    }
    core_.tick(now, wall);

    // One console line per new packet (useful over SSH / in the launcher log).
    const auto& log = core_.log();
    std::size_t fresh = 0;
    while (fresh < log.size() && log[fresh].seq > last_logged_seq_) {
        ++fresh;
    }
    for (std::size_t i = fresh; i-- > 0;) {
        const auto& rec = log[i];
        std::printf("[igate][I] %-5s %s %s\n", igate::origin_tag(rec.origin),
                    rec.gated ? "GATED" : (rec.note.empty() ? "-" : rec.note.c_str()), rec.tnc2.c_str());
    }
    if (fresh > 0) {
        last_logged_seq_ = log.front().seq;
        std::fflush(stdout);
    }
}

vhf::VhfStatus IGateRuntime::vhf_status() const {
    return vhf_->status();
}

net::IsStatus IGateRuntime::is_status() const {
    return aprsis_->status();
}

radio::LoraStatus IGateRuntime::lora_status() const {
    return lora_->status();
}

bool IGateRuntime::simulated() const {
    return vhf_backend_ == "sim" || lora_backend_ == "sim" || is_backend_ == "sim";
}

} // namespace platform::runtime
