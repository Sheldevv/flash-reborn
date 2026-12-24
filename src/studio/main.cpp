#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>
#include <QFileInfo>
#include <QTimer>

#include <cstdio>

// Flash: Reborn Studio entry point.
// Usage: flashreborn-studio [project.fbr] [--demo] [--theme dark|light] [--screenshot out.png]
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Flash Reborn Studio"));
    app.setOrganizationName(QStringLiteral("FlashReborn"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));

    QString projectPath;
    QString screenshotPath;
    QString panelName;
    bool demo = false;
    fbr::studio::theme::Mode mode = fbr::studio::theme::Mode::Dark;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--demo")) {
            demo = true;
        } else if (arg == QStringLiteral("--theme") && i + 1 < argc) {
            const QString value = QString::fromLocal8Bit(argv[++i]);
            mode = value == QStringLiteral("light") ? fbr::studio::theme::Mode::Light : fbr::studio::theme::Mode::Dark;
        } else if (arg == QStringLiteral("--screenshot") && i + 1 < argc) {
            screenshotPath = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QStringLiteral("--panel") && i + 1 < argc) {
            panelName = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QStringLiteral("--project") && i + 1 < argc) {
            projectPath = QString::fromLocal8Bit(argv[++i]);
        } else if (!arg.startsWith(QStringLiteral("--")) && projectPath.isEmpty()) {
            projectPath = arg;
        }
    }

    fbr::studio::MainWindow window;
    window.setThemeMode(mode);
    if (!projectPath.isEmpty()) {
        window.openProjectPath(projectPath);
    } else if (demo || !screenshotPath.isEmpty()) {
        window.loadDemoProject();
    }
    window.show();
    if (!panelName.isEmpty()) {
        window.raiseDock(panelName);
    }

    if (!screenshotPath.isEmpty()) {
        // Offscreen / CI screenshot mode: render the window once and exit.
        QTimer::singleShot(500, &app, [&window, screenshotPath]() {
            const QPixmap pixmap = window.grab();
            const bool saved = pixmap.save(screenshotPath);
            std::fprintf(saved ? stderr : stderr, saved ? "screenshot saved: %s\n" : "screenshot FAILED: %s\n",
                         screenshotPath.toLocal8Bit().constData());
            QApplication::exit(saved ? 0 : 2);
        });
        return app.exec();
    }
    return app.exec();
}
