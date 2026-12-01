/*
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Wires the iGate core to its I/O: VHF receiver (rtl_fm + direwolf), APRS-IS
 * client and LoRa service. Owned by the application; poll() runs on the UI thread.
 */

#pragma once

#include "igate_core.h"
#include "net/aprsis_link.h"
#include "radio/lora_service.h"
#include "radio/sx1262.h"
#include "vhf/vhf_source.h"

#include <memory>
#include <string>

namespace platform::runtime {

struct RuntimeConfig {
    igate::Settings settings;
    radio::Sx1262Config sx1262;
    // auto = real hardware/network on the device, simulator on desktop builds.
    std::string vhf_backend{"auto"};     // auto | direwolf | sim
    std::string lora_backend{"auto"};    // auto | sx1262 | sim
    std::string aprsis_backend{"auto"};  // auto | tcp | sim
    std::string rtl_fm{"rtl_fm"};
    std::string direwolf{"direwolf"};
    std::string work_dir{"/tmp/igate-aprs"};
    std::string version{"0"};
};

class IGateRuntime {
public:
    explicit IGateRuntime(RuntimeConfig config);
    ~IGateRuntime();

    void start();
    void stop();
    // Applies new settings, restarting only the services whose parameters changed.
    void apply_settings(const igate::Settings& settings);
    // Moves received data into the core and runs beacons. Call every ~50 ms.
    void poll();

    igate::Core& core() { return core_; }
    const igate::Core& core() const { return core_; }
    const igate::Settings& settings() const { return config_.settings; }

    vhf::VhfStatus vhf_status() const;
    net::IsStatus is_status() const;
    radio::LoraStatus lora_status() const;
    bool simulated() const;
    const std::string& vhf_backend() const { return vhf_backend_; }

private:
    void start_vhf();
    void start_aprsis();
    void start_lora();

    RuntimeConfig config_;
    igate::Core core_;
    std::string vhf_backend_;
    std::string lora_backend_;
    std::string is_backend_;
    std::unique_ptr<vhf::VhfSource> vhf_;
    std::unique_ptr<net::AprsIsLink> aprsis_;
    std::unique_ptr<radio::LoraService> lora_;
    bool started_{false};
    uint64_t last_logged_seq_{0};
};

std::string resolve_backend(const std::string& requested, const char* device_default);

} // namespace platform::runtime
