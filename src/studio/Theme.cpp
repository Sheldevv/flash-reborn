#include "Theme.h"

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QPalette>
#include <QStyleFactory>

namespace fbr::studio::theme {

namespace {

const char* kDarkQss = R"QSS(
QMainWindow { background: #1b1d21; }
QMainWindow::separator { background: #17191d; width: 4px; height: 4px; }
QDockWidget { color: #d7dae0; }
QDockWidget::title { background: #2e3138; padding: 5px 8px; border-bottom: 1px solid #17191d; }
QMenuBar { background: #2a2d33; }
QMenuBar::item { padding: 4px 9px; background: transparent; }
QMenuBar::item:selected { background: #3d7fd1; color: #ffffff; }
QMenu { background: #2a2d33; border: 1px solid #454a54; padding: 4px; }
QMenu::item { padding: 5px 26px 5px 22px; }
QMenu::item:selected { background: #3d7fd1; color: #ffffff; }
QMenu::item:disabled { color: #767c86; }
QMenu::separator { height: 1px; background: #454a54; margin: 4px 8px; }
QToolBar { background: #2a2d33; border: none; border-bottom: 1px solid #17191d; spacing: 3px; padding: 3px; }
QToolBar::separator { width: 1px; background: #454a54; margin: 3px 5px; }
QToolButton { padding: 4px 7px; border: 1px solid transparent; border-radius: 3px; }
QToolButton:hover { background: #3a3f48; border-color: #4a4f58; }
QToolButton:checked { background: #35506f; border-color: #3d7fd1; }
QPushButton { background: #32363e; border: 1px solid #4a4f58; border-radius: 3px; padding: 4px 10px; }
QPushButton:hover { background: #3c414b; }
QPushButton:pressed { background: #2a2e35; }
QPushButton:disabled { color: #767c86; background: #2a2d33; }
QLineEdit, QPlainTextEdit, QComboBox, QSpinBox, QDoubleSpinBox, QTableWidget, QTreeWidget, QListWidget {
    background: #1b1d21; border: 1px solid #3c4048; border-radius: 3px;
    selection-background-color: #3d7fd1; selection-color: #ffffff;
}
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { padding: 3px 5px; }
QComboBox QAbstractItemView { background: #1b1d21; border: 1px solid #4a4f58; selection-background-color: #3d7fd1; }
QHeaderView::section { background: #2a2d33; border: none; border-right: 1px solid #3c4048; border-bottom: 1px solid #3c4048; padding: 4px 6px; }
QTabBar::tab { background: #2a2d33; padding: 6px 12px; border: 1px solid #3c4048; border-bottom: none; }
QTabBar::tab:selected { background: #1b1d21; }
QScrollBar:vertical { background: #1b1d21; width: 11px; margin: 0; }
QScrollBar::handle:vertical { background: #4a4f58; border-radius: 4px; min-height: 24px; margin: 2px; }
QScrollBar:horizontal { background: #1b1d21; height: 11px; }
QScrollBar::handle:horizontal { background: #4a4f58; border-radius: 4px; min-width: 24px; margin: 2px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QStatusBar { background: #2a2d33; border-top: 1px solid #17191d; }
QStatusBar QLabel { color: #b9bec7; }
QToolTip { background: #2a2d33; color: #d7dae0; border: 1px solid #4a4f58; padding: 3px; }
QSplitter::handle { background: #17191d; }
)QSS";

const char* kLightQss = R"QSS(
QMainWindow { background: #e6e8ec; }
QMainWindow::separator { background: #c3c8d0; width: 4px; height: 4px; }
QDockWidget { color: #1f2328; }
QDockWidget::title { background: #dde0e6; padding: 5px 8px; border-bottom: 1px solid #c3c8d0; }
QMenuBar { background: #eef0f3; }
QMenuBar::item { padding: 4px 9px; background: transparent; }
QMenuBar::item:selected { background: #2f6fcc; color: #ffffff; }
QMenu { background: #ffffff; border: 1px solid #c3c8d0; padding: 4px; }
QMenu::item { padding: 5px 26px 5px 22px; }
QMenu::item:selected { background: #2f6fcc; color: #ffffff; }
QMenu::item:disabled { color: #8a919c; }
QMenu::separator { height: 1px; background: #c3c8d0; margin: 4px 8px; }
QToolBar { background: #eef0f3; border: none; border-bottom: 1px solid #c3c8d0; spacing: 3px; padding: 3px; }
QToolBar::separator { width: 1px; background: #c3c8d0; margin: 3px 5px; }
QToolButton { padding: 4px 7px; border: 1px solid transparent; border-radius: 3px; }
QToolButton:hover { background: #d8dce3; border-color: #b8bdc6; }
QToolButton:checked { background: #cfe0f7; border-color: #2f6fcc; }
QPushButton { background: #e4e6ea; border: 1px solid #b8bdc6; border-radius: 3px; padding: 4px 10px; }
QPushButton:hover { background: #d8dce3; }
QPushButton:pressed { background: #c9ced6; }
QPushButton:disabled { color: #8a919c; background: #e9ebee; }
QLineEdit, QPlainTextEdit, QComboBox, QSpinBox, QDoubleSpinBox, QTableWidget, QTreeWidget, QListWidget {
    background: #ffffff; border: 1px solid #c3c8d0; border-radius: 3px;
    selection-background-color: #2f6fcc; selection-color: #ffffff;
}
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { padding: 3px 5px; }
QComboBox QAbstractItemView { background: #ffffff; border: 1px solid #b8bdc6; selection-background-color: #2f6fcc; }
QHeaderView::section { background: #eef0f3; border: none; border-right: 1px solid #c3c8d0; border-bottom: 1px solid #c3c8d0; padding: 4px 6px; }
QTabBar::tab { background: #e4e6ea; padding: 6px 12px; border: 1px solid #c3c8d0; border-bottom: none; }
QTabBar::tab:selected { background: #ffffff; }
QScrollBar:vertical { background: #f2f3f5; width: 11px; margin: 0; }
QScrollBar::handle:vertical { background: #b8bdc6; border-radius: 4px; min-height: 24px; margin: 2px; }
QScrollBar:horizontal { background: #f2f3f5; height: 11px; }
QScrollBar::handle:horizontal { background: #b8bdc6; border-radius: 4px; min-width: 24px; margin: 2px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QStatusBar { background: #eef0f3; border-top: 1px solid #c3c8d0; }
QStatusBar QLabel { color: #3d434c; }
QToolTip { background: #fffbe6; color: #1f2328; border: 1px solid #b8bdc6; padding: 3px; }
QSplitter::handle { background: #c3c8d0; }
)QSS";

QPalette makeDarkPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor("#24262b"));
    p.setColor(QPalette::WindowText, QColor("#d7dae0"));
    p.setColor(QPalette::Base, QColor("#1b1d21"));
    p.setColor(QPalette::AlternateBase, QColor("#212329"));
    p.setColor(QPalette::ToolTipBase, QColor("#2a2d33"));
    p.setColor(QPalette::ToolTipText, QColor("#d7dae0"));
    p.setColor(QPalette::Text, QColor("#d7dae0"));
    p.setColor(QPalette::Button, QColor("#2e3138"));
    p.setColor(QPalette::ButtonText, QColor("#d7dae0"));
    p.setColor(QPalette::BrightText, QColor("#ff5d5d"));
    p.setColor(QPalette::Highlight, QColor("#3d7fd1"));
    p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    p.setColor(QPalette::Mid, QColor("#4a4e57"));
    p.setColor(QPalette::Midlight, QColor("#343840"));
    p.setColor(QPalette::Dark, QColor("#15171a"));
    p.setColor(QPalette::Light, QColor("#3c4048"));
    p.setColor(QPalette::PlaceholderText, QColor("#7a808a"));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#767c86"));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#767c86"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#767c86"));
    return p;
}

QPalette makeLightPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor("#f0f1f3"));
    p.setColor(QPalette::WindowText, QColor("#1f2328"));
    p.setColor(QPalette::Base, QColor("#ffffff"));
    p.setColor(QPalette::AlternateBase, QColor("#f5f6f8"));
    p.setColor(QPalette::ToolTipBase, QColor("#fffbe6"));
    p.setColor(QPalette::ToolTipText, QColor("#1f2328"));
    p.setColor(QPalette::Text, QColor("#1f2328"));
    p.setColor(QPalette::Button, QColor("#e4e6ea"));
    p.setColor(QPalette::ButtonText, QColor("#1f2328"));
    p.setColor(QPalette::BrightText, QColor("#cc3333"));
    p.setColor(QPalette::Highlight, QColor("#2f6fcc"));
    p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    p.setColor(QPalette::Mid, QColor("#b8bdc6"));
    p.setColor(QPalette::Midlight, QColor("#dfe2e7"));
    p.setColor(QPalette::Dark, QColor("#a0a6b0"));
    p.setColor(QPalette::Light, QColor("#ffffff"));
    p.setColor(QPalette::PlaceholderText, QColor("#7a808a"));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#8a919c"));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#8a919c"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#8a919c"));
    return p;
}

QString loadCustomStyleSheet(Mode mode) {
    const QString fileName = name(mode) + QStringLiteral(".qss");
    QStringList candidates;
    if (const QByteArray env = qgetenv("FBR_THEME_DIR"); !env.isEmpty()) {
        candidates << QDir(QString::fromLocal8Bit(env)).filePath(fileName);
    }
    candidates << QDir::current().filePath(QStringLiteral("resources/themes/") + fileName);
    candidates << QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("resources/themes/") + fileName);
    for (const QString& candidate : candidates) {
        QFile file(candidate);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) return QString::fromUtf8(file.readAll());
    }
    return QString();
}

} // namespace

QString name(Mode mode) { return mode == Mode::Dark ? QStringLiteral("dark") : QStringLiteral("light"); }

QString styleSheet(Mode mode) {
    const QString custom = loadCustomStyleSheet(mode);
    if (!custom.isEmpty()) return custom;
    return QString::fromUtf8(mode == Mode::Dark ? kDarkQss : kLightQss);
}

void apply(QApplication& app, Mode mode) {
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) app.setStyle(fusion);
    app.setPalette(mode == Mode::Dark ? makeDarkPalette() : makeLightPalette());
    app.setStyleSheet(styleSheet(mode));
}

} // namespace fbr::studio::theme
