#pragma once

#include "flashreborn/plugins/PluginManager.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QTableWidget;

namespace fbr::studio {

// Shows discovered plugins with version, status and declared permissions.
// Loads/unloads native libraries and runs commands registered by plugins.
class PluginDialog : public QDialog {
    Q_OBJECT
public:
    explicit PluginDialog(plugins::PluginManager* manager, QWidget* parent = nullptr);

private:
    plugins::PluginManager* manager_;
    QTableWidget* table_ = nullptr;
    QComboBox* commandCombo_ = nullptr;
    QLabel* resultLabel_ = nullptr;
    QLabel* pathsLabel_ = nullptr;

    void refresh();
    QString selectedPluginId() const;
    void syncCommandCombo();
    void loadSelected();
    void unloadSelected();
    void rescan();
    void runCommand();
};

} // namespace fbr::studio
