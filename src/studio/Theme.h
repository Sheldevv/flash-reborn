#pragma once

#include <QString>

class QApplication;

namespace fbr::studio::theme {

enum class Mode { Dark, Light };

QString name(Mode mode);
QString styleSheet(Mode mode);
// Applies the Fusion style, color palette and stylesheet to the application.
// A custom stylesheet is loaded from $FBR_THEME_DIR/<mode>.qss, ./resources/themes/<mode>.qss
// or <appDir>/resources/themes/<mode>.qss when present; otherwise the built-in one is used.
void apply(QApplication& app, Mode mode);

} // namespace fbr::studio::theme
