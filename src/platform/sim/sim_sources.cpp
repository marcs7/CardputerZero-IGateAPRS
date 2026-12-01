/*
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "sim_sources.h"

#include "ax25.h"
#include "igate.h"

#include <thread>

namespace platform::sim {
namespace {

using Clock = std::chrono::steady_clock;

// Fictitious stations around the demo area (calls with "SIM" are not issued).
const char* const kVhfTraffic[] = {
    "IU5SIM-9>APDR16,IR5SIM*,WIDE2-1:=4346.69N/01113.12E>APRSdroid mobile",
    "IW5SIM>APMI06,WIDE2-2:@011200z4349.10N/01109.80E_180/004g009t054r000p000P000h71b10153WX Sesto",
    "IR5SIM>APNU19,WIDE2-2:!4352.40N/01117.70E#PHG5360 Digi Monte Morello",
    "IK5SIM-7>APK102,IR5SIM*,WIDE2-1:=4344.20N/01120.05E[Kenwood walk",
    "IZ5SIM-5>APRS,WIDE1-1:>QRV 145.500",
    "IU5SIM-9>APDR16,WIDE1-1:=4346.90N/01114.02E>090/036APRSdroid mobile",
    "IW5SIM-1>APOT30,IR5SIM*,WIDE2-1:!4341.85N/01105.60E-House Scandicci 13.8V",
    "IZ5SIM-5>APRS,WIDE1-1::IU5SIM-9 :ciao, sei in zona?{17",
    "IR5SIM>APNU19,WIDE2-2:;FIERA    *011200z4346.40N/01114.90E/Radio fair",
    "IK5SIM-7>APK102,WIDE1-1:=4344.32N/01120.30E[Kenwood walk",
    "IS5SIM-9>APAT51,WIDE1-1:!4338.20N/01120.80Ek Truck A1",
};

const char* const kLoraTraffic[] = {
    "IU5LRA-7>APLRT1,WIDE1-1:!4347.20N/01115.40E[LoRa tracker",
    "IZ5LRA-10>APLRG1,WIDE1-1:!4348.10NL01116.20E&LoRa iGate Fiesole",
    "IK5LRA-9>APLRT1,WIDE1-1:!4345.00N/01112.10E>LoRa car",
    "IU5LRA-7>APLRT1,WIDE1-1:!4347.31N/01115.62E[LoRa tracker",
};

const char* const kIsTraffic[] = {
    "IR5SIM-10>APMI06,TCPIP*,qAC,T2ITALY:!4355.20N/01106.30EI#Prato gateway",
    "IU5NET>APWW11,TCPIP*,qAC,T2ROMA:=4350.00N/01122.00E-Home on APRS-IS",
    "IZ5NET-9>APDR16,TCPIP*,qAC,T2ITALY:=4343.10N/01110.40E>APRSdroid",
};

} // namespace

// ---------------------------------------------------------------- VHF

SimVhfSource::SimVhfSource(uint32_t seed, int min_interval_ms, int max_interval_ms)
    : rng_(seed), min_ms_(min_interval_ms), max_ms_(max_interval_ms) {}

void SimVhfSource::start(const vhf::VhfConfig&) {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = true;
    started_ = Clock::now();
    next_ = started_ + std::chrono::milliseconds(1500);
    status_ = vhf::VhfStatus{};
    status_.simulated = true;
    status_.state = vhf::VhfState::Starting;
    status_.detail = "simulated rtl_fm + direwolf";
}

void SimVhfSource::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
    status_.state = vhf::VhfState::Off;
}

bool SimVhfSource::poll(std::vector<uint8_t>& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_) {
        return false;
    }
    const auto now = Clock::now();
    if (status_.state == vhf::VhfState::Starting && now - started_ > std::chrono::milliseconds(800)) {
        status_.state = vhf::VhfState::Running;
    }
    std::uniform_real_distribution<float> noise(-17.0f, -13.0f);
    status_.audio_dbfs = noise(rng_);
    if (now < next_) {
        return false;
    }
    std::uniform_int_distribution<int> gap(min_ms_, max_ms_);
    next_ = now + std::chrono::milliseconds(gap(rng_));
    aprs::Packet p;
    aprs::parse_tnc2(kVhfTraffic[index_++ % (sizeof(kVhfTraffic) / sizeof(kVhfTraffic[0]))], p);
    std::string error;
    if (!aprs::ax25_encode(p, frame, error)) {
        return false;
    }
    std::uniform_int_distribution<int> level(35, 62);
    status_.last_dw_level = level(rng_);
    ++status_.frames;
    return true;
}

vhf::VhfStatus SimVhfSource::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

// ---------------------------------------------------------------- LoRa

SimLoraRadio::SimLoraRadio(uint32_t seed) : rng_(seed) {}

bool SimLoraRadio::begin(std::string&) {
    next_ = Clock::now() + std::chrono::seconds(4);
    return true;
}

void SimLoraRadio::end() {}

bool SimLoraRadio::configure(const radio::LoraModem&, std::string&) { return true; }
bool SimLoraRadio::set_frequency(uint32_t, std::string&) { return true; }
bool SimLoraRadio::start_rx(uint32_t, std::string&) { return true; }
bool SimLoraRadio::start_cad(uint32_t, std::string&) { return true; }
bool SimLoraRadio::standby(std::string&) { return true; }

radio::RadioEvent SimLoraRadio::poll(radio::RxPacket& packet, std::string&) {
    const auto now = Clock::now();
    if (now < next_) {
        return radio::RadioEvent::None;
    }
    std::uniform_int_distribution<int> gap(7000, 14000);
    next_ = now + std::chrono::milliseconds(gap(rng_));
    aprs::Packet p;
    aprs::parse_tnc2(kLoraTraffic[index_++ % (sizeof(kLoraTraffic) / sizeof(kLoraTraffic[0]))], p);
    packet.data = aprs::lora_aprs_encode(p);
    std::uniform_real_distribution<float> rssi(-118.0f, -88.0f);
    std::uniform_real_distribution<float> snr(-12.0f, 9.0f);
    packet.rssi_dbm = rssi(rng_);
    packet.snr_db = snr(rng_);
    packet.signal_rssi_dbm = packet.rssi_dbm;
    packet.crc_error = false;
    return radio::RadioEvent::RxDone;
}

bool SimLoraRadio::read_rssi(float& dbm, std::string&) {
    std::uniform_real_distribution<float> n(-121.0f, -117.0f);
    dbm = n(rng_);
    return true;
}

bool SimLoraRadio::transmit(const std::vector<uint8_t>& payload, int8_t, std::string&) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50 + payload.size()));
    ++transmitted_;
    return true;
}

// ---------------------------------------------------------------- APRS-IS

SimAprsIs::SimAprsIs(uint32_t seed) : rng_(seed) {}

void SimAprsIs::start(const net::AprsIsConfig&) {
    std::lock_guard<std::mutex> lock(mutex_);
    status_ = net::IsStatus{};
    status_.simulated = true;
    status_.state = net::IsState::Connecting;
    status_.peer = "simulator";
    started_ = Clock::now();
    next_ = started_ + std::chrono::seconds(5);
}

void SimAprsIs::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    status_.state = net::IsState::Off;
    status_.verified = false;
}

bool SimAprsIs::send(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (status_.state != net::IsState::Connected) {
        return false;
    }
    sent_.push_back(line);
    ++status_.lines_tx;
    return true;
}

bool SimAprsIs::poll_line(std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = Clock::now();
    if (status_.state == net::IsState::Connecting && now - started_ > std::chrono::milliseconds(1200)) {
        status_.state = net::IsState::Connected;
        status_.verified = true;
        status_.server_name = "T2SIM";
        status_.connected_since = now;
        ++status_.connects;
    }
    if (status_.state != net::IsState::Connected || now < next_) {
        return false;
    }
    std::uniform_int_distribution<int> gap(9000, 20000);
    next_ = now + std::chrono::milliseconds(gap(rng_));
    line = kIsTraffic[index_++ % (sizeof(kIsTraffic) / sizeof(kIsTraffic[0]))];
    ++status_.lines_rx;
    return true;
}

net::IsStatus SimAprsIs::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

bool SimAprsIs::ready() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_.state == net::IsState::Connected && status_.verified;
}

std::vector<std::string> SimAprsIs::sent() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sent_;
}

} // namespace platform::sim
