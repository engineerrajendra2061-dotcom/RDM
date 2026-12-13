#pragma once

#include "rdm/core/settings.hpp"

class QApplication;

namespace rdm::ui {

class ThemeManager {
public:
    static void ApplyTheme(QApplication& app, rdm::core::ThemeMode mode);
    [[nodiscard]] static bool IsEffectiveDark(rdm::core::ThemeMode mode);
};

}  // namespace rdm::ui
