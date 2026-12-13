#include "ui/themes/theme_manager.hpp"

#include <QApplication>
#include <QFile>
#include <QPalette>
#include <QStyleHints>

namespace rdm::ui {

bool ThemeManager::IsEffectiveDark(rdm::core::ThemeMode mode) {
    if (mode == rdm::core::ThemeMode::Dark) {
        return true;
    }
    if (mode == rdm::core::ThemeMode::Light) {
        return false;
    }
    const auto* hints = QApplication::styleHints();
    if (hints != nullptr) {
        return hints->colorScheme() == Qt::ColorScheme::Dark;
    }
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

void ThemeManager::ApplyTheme(QApplication& app, rdm::core::ThemeMode mode) {
    const bool use_dark = IsEffectiveDark(mode);
    const QString resource_path =
        use_dark ? QStringLiteral(":/themes/dark.qss") : QStringLiteral(":/themes/light.qss");

    QFile file(resource_path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(file.readAll()));
    }
}

}  // namespace rdm::ui
