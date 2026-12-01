/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 MarcS7 - IS0LTD (modifications)
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

namespace model {

// Order matches the nav keys 4..8.
enum class AppPage {
    Home = 0,
    Log = 1,
    Heard = 2,
    Radar = 3,
    Settings = 4,
};

constexpr int kPageCount = 5;

const char* page_name(AppPage page);

class BaseModel {
public:
    const char* app_title() const;

    bool dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    AppPage current_page() const;
    void set_current_page(AppPage page);

private:
    bool dark_mode_ = true;
    AppPage current_page_ = AppPage::Home;
};

} // namespace model
