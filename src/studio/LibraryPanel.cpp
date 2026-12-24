#include "Panels.h"

#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/TimelineOps.h"

#include <QAbstractItemView>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace fbr::studio {

namespace {

class LibraryList : public QListWidget {
public:
    using QListWidget::QListWidget;

    QStringList mimeTypes() const override { return {QStringLiteral("application/x-fbr-asset")}; }

protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        for (QListWidgetItem* item : items) {
            if (item->data(Qt::UserRole).toString() == QStringLiteral("asset")) {
                auto* mime = new QMimeData();
                mime->setData("application/x-fbr-asset", item->data(Qt::UserRole + 1).toString().toUtf8());
                return mime;
            }
        }
        return nullptr;
    }
};

QIcon symbolIcon(const Symbol& symbol) {
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QColor fill = symbol.type == SymbolType::MovieClip ? QColor("#7a5cd6")
                 : (symbol.type == SymbolType::Button ? QColor("#2e9e6b") : QColor("#3d7fd1"));
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(4, 4, 40, 40), 8, 8);
    painter.setPen(QColor("#ffffff"));
    QFont font = painter.font();
    font.setBold(true);
    font.setPointSize(15);
    painter.setFont(font);
    QString letter = symbol.type == SymbolType::MovieClip ? QStringLiteral("M")
                   : (symbol.type == SymbolType::Button ? QStringLiteral("B") : QStringLiteral("G"));
    painter.drawText(QRectF(4, 4, 40, 40), Qt::AlignCenter, letter);
    return QIcon(pixmap);
}

QString symbolTypeLabel(SymbolType type) {
    switch (type) {
    case SymbolType::Graphic: return QStringLiteral("Graphic");
    case SymbolType::MovieClip: return QStringLiteral("MovieClip");
    case SymbolType::Button: return QStringLiteral("Button");
    }
    return QStringLiteral("Symbol");
}

QString assetTypeLabel(AssetType type) {
    switch (type) {
    case AssetType::Image: return QStringLiteral("Image");
    case AssetType::Audio: return QStringLiteral("Audio");
    case AssetType::Font: return QStringLiteral("Font");
    case AssetType::Other: return QStringLiteral("File");
    }
    return QStringLiteral("File");
}

} // namespace

LibraryPanel::LibraryPanel(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(5);

    auto* topRow = new QHBoxLayout();
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(QStringLiteral("Search library..."));
    search_->setClearButtonEnabled(true);
    auto* importButton = new QPushButton(QStringLiteral("Import..."), this);
    auto* newSymbolButton = new QPushButton(QStringLiteral("New Symbol"), this);
    topRow->addWidget(search_, 1);
    topRow->addWidget(importButton);
    topRow->addWidget(newSymbolButton);
    root->addLayout(topRow);

    list_ = new LibraryList(this);
    list_->setViewMode(QListView::IconMode);
    list_->setIconSize(QSize(48, 48));
    list_->setGridSize(QSize(102, 92));
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setDragEnabled(true);
    list_->setDragDropMode(QAbstractItemView::DragOnly);
    list_->setWordWrap(true);
    list_->setSpacing(4);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setUniformItemSizes(true);
    root->addWidget(list_, 1);

    preview_ = new QLabel(this);
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setMinimumHeight(88);
    preview_->setMaximumHeight(110);
    preview_->setStyleSheet(QStringLiteral("QLabel { background: palette(base); border: 1px solid palette(mid); "
                                           "border-radius: 4px; color: palette(mid); }"));
    root->addWidget(preview_);

    info_ = new QLabel(QStringLiteral("Select an item to preview it. Drag images onto the Stage."), this);
    info_->setWordWrap(true);
    info_->setStyleSheet(QStringLiteral("color: palette(mid); font-size: 11px;"));
    root->addWidget(info_);

    auto* buttonRow = new QHBoxLayout();
    replaceButton_ = new QPushButton(QStringLiteral("Replace..."), this);
    auto* editButton = new QPushButton(QStringLiteral("Edit Symbol"), this);
    deleteButton_ = new QPushButton(QStringLiteral("Delete"), this);
    buttonRow->addWidget(editButton);
    buttonRow->addWidget(replaceButton_);
    buttonRow->addWidget(deleteButton_);
    root->addLayout(buttonRow);

    rebuildTimer_ = new QTimer(this);
    rebuildTimer_->setSingleShot(true);
    rebuildTimer_->setInterval(0);
    connect(rebuildTimer_, &QTimer::timeout, this, &LibraryPanel::rebuild);

    connect(search_, &QLineEdit::textChanged, this, [this](const QString&) { rebuild(); });
    connect(importButton, &QPushButton::clicked, this, &LibraryPanel::importAssets);
    connect(newSymbolButton, &QPushButton::clicked, this, &LibraryPanel::newSymbol);
    connect(editButton, &QPushButton::clicked, this, &LibraryPanel::editSelected);
    connect(replaceButton_, &QPushButton::clicked, this, &LibraryPanel::replaceSelected);
    connect(deleteButton_, &QPushButton::clicked, this, &LibraryPanel::deleteSelected);
    connect(list_, &QListWidget::itemSelectionChanged, this, &LibraryPanel::updatePreview);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        if (item->data(Qt::UserRole).toString() == QStringLiteral("symbol")) {
            controller_->setEditSymbol(item->data(Qt::UserRole + 1).toString().toStdString());
            emit logMessage(QStringLiteral("Editing symbol: %1").arg(item->text().section('\n', 0, 0)));
        }
    });

    connect(controller_, &DocumentController::structureChanged, this, &LibraryPanel::scheduleRebuild);
    connect(controller_, &DocumentController::targetChanged, this, [this]() { updatePreview(); });
    rebuild();
}

void LibraryPanel::scheduleRebuild() { rebuildTimer_->start(); }

std::string LibraryPanel::selectedKind() const {
    QListWidgetItem* item = list_->currentItem();
    return item ? item->data(Qt::UserRole).toString().toStdString() : std::string();
}

std::string LibraryPanel::selectedId() const {
    QListWidgetItem* item = list_->currentItem();
    return item ? item->data(Qt::UserRole + 1).toString().toStdString() : std::string();
}

void LibraryPanel::rebuild() {
    const QString filter = search_->text().trimmed();
    const std::string keepKind = selectedKind();
    const std::string keepId = selectedId();

    list_->clear();
    const Project& project = controller_->project();
    QIcon warningIcon = style()->standardIcon(QStyle::SP_MessageBoxWarning);

    auto matches = [&](const QString& name) {
        return filter.isEmpty() || name.contains(filter, Qt::CaseInsensitive);
    };

    for (const Symbol& symbol : project.symbols) {
        QString name = QString::fromStdString(symbol.name);
        if (!matches(name)) continue;
        auto* item = new QListWidgetItem(symbolIcon(symbol), name + QStringLiteral("\nSymbol · ") + symbolTypeLabel(symbol.type));
        item->setData(Qt::UserRole, QStringLiteral("symbol"));
        item->setData(Qt::UserRole + 1, QString::fromStdString(symbol.id));
        item->setToolTip(QStringLiteral("%1\nType: %2\n%3 layer(s), %4 frame(s)\nDouble-click to edit the symbol")
                             .arg(name, symbolTypeLabel(symbol.type))
                             .arg(symbol.layers.size())
                             .arg(timeline::totalFrames(symbol.layers)));
        list_->addItem(item);
    }

    for (const Asset& asset : project.assets) {
        QString name = QString::fromStdString(asset.name);
        if (!matches(name)) continue;
        QImage* image = asset.type == AssetType::Image ? controller_->assetImage(asset.id) : nullptr;
        bool missing = asset.type == AssetType::Image && image == nullptr;
        QIcon icon;
        QString typeText = assetTypeLabel(asset.type);
        if (image && !image->isNull()) {
            QPixmap thumb = QPixmap::fromImage(image->scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            icon = QIcon(thumb);
            typeText += QStringLiteral(" · %1×%2").arg(image->width()).arg(image->height());
        } else if (missing) {
            icon = warningIcon;
            typeText += QStringLiteral(" · MISSING");
        } else {
            icon = style()->standardIcon(QStyle::SP_FileIcon);
        }
        QString label = name + QStringLiteral("\n") + typeText;
        if (missing) label = QStringLiteral("⚠ ") + label;
        auto* item = new QListWidgetItem(icon, label);
        item->setData(Qt::UserRole, QStringLiteral("asset"));
        item->setData(Qt::UserRole + 1, QString::fromStdString(asset.id));
        QString tip = QStringLiteral("%1\nType: %2\nPath: %3").arg(name, assetTypeLabel(asset.type), QString::fromStdString(asset.path));
        if (missing) tip += QStringLiteral("\nWARNING: the asset file is missing on disk.");
        if (asset.type == AssetType::Image) tip += QStringLiteral("\nDrag onto the Stage to place it.");
        item->setToolTip(tip);
        list_->addItem(item);
    }

    // Restore the previous selection when the item still exists.
    for (int i = 0; i < list_->count(); ++i) {
        QListWidgetItem* item = list_->item(i);
        if (item->data(Qt::UserRole).toString().toStdString() == keepKind &&
            item->data(Qt::UserRole + 1).toString().toStdString() == keepId) {
            list_->setCurrentRow(i);
            break;
        }
    }
    updatePreview();
}

void LibraryPanel::updatePreview() {
    QListWidgetItem* item = list_->currentItem();
    const std::string kind = selectedKind();
    const std::string id = selectedId();
    if (!item) {
        preview_->setPixmap(QPixmap());
        preview_->setText(QStringLiteral("No selection"));
        info_->setText(QStringLiteral("Import images, sounds and fonts with Import. New symbols appear here and in the Scenes/Library list."));
        replaceButton_->setEnabled(false);
        deleteButton_->setEnabled(false);
        return;
    }
    deleteButton_->setEnabled(true);
    replaceButton_->setEnabled(false);
    if (kind == "symbol") {
        const Symbol* symbol = findSymbol(controller_->project(), id);
        if (!symbol) return;
        QPixmap big(96, 64);
        big.fill(Qt::transparent);
        QPainter painter(&big);
        painter.drawPixmap(24, 8, symbolIcon(*symbol).pixmap(48, 48));
        preview_->setPixmap(big);
        info_->setText(QStringLiteral("%1 — %2 symbol, %3 layer(s), %4 frame(s). Double-click or press Edit Symbol to open it.")
                           .arg(QString::fromStdString(symbol->name), symbolTypeLabel(symbol->type))
                           .arg(symbol->layers.size())
                           .arg(timeline::totalFrames(symbol->layers)));
        return;
    }
    const Asset* asset = findAsset(controller_->project(), id);
    if (!asset) return;
    if (asset->type == AssetType::Image) {
        replaceButton_->setEnabled(true);
        QImage* image = controller_->assetImage(asset->id);
        if (image && !image->isNull()) {
            QPixmap pixmap = QPixmap::fromImage(image->scaled(140, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            preview_->setPixmap(pixmap);
            info_->setText(QStringLiteral("%1 — Image %2×%3 px, path %4. Drag onto the Stage to place it.")
                               .arg(QString::fromStdString(asset->name))
                               .arg(image->width())
                               .arg(image->height())
                               .arg(QString::fromStdString(asset->path)));
        } else {
            preview_->setPixmap(QPixmap());
            preview_->setText(QStringLiteral("⚠ Missing asset file"));
            QFont f = preview_->font();
            f.setBold(true);
            preview_->setFont(f);
            info_->setText(QStringLiteral("The file for '%1' is missing: %2. Use Replace to choose a file.")
                               .arg(QString::fromStdString(asset->name), QString::fromStdString(asset->path)));
        }
    } else {
        preview_->setPixmap(QPixmap());
        preview_->setText(assetTypeLabel(asset->type));
        info_->setText(QStringLiteral("%1 — %2, path %3").arg(QString::fromStdString(asset->name), assetTypeLabel(asset->type),
                                                               QString::fromStdString(asset->path)));
    }
}

void LibraryPanel::importAssets() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Import Assets"), QString(),
        QStringLiteral("Assets (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.svg *.wav *.mp3 *.ogg *.ttf *.otf);;"
                       "Images (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.svg);;All files (*)"));
    if (files.isEmpty()) return;
    int imported = 0;
    controller_->beginEdit("Import Assets");
    for (const QString& file : files) {
        std::string error;
        std::string id = controller_->importAsset(file, &error);
        if (id.empty()) {
            emit logMessage(QStringLiteral("Import failed for %1: %2").arg(QFileInfo(file).fileName(), QString::fromStdString(error)));
        } else {
            ++imported;
        }
    }
    controller_->endEdit();
    controller_->notifyStructure();
    if (imported > 0) {
        emit logMessage(QStringLiteral("Imported %1 asset(s).").arg(imported));
        rebuild();
    }
}

void LibraryPanel::replaceSelected() {
    if (selectedKind() != "asset") return;
    const std::string id = selectedId();
    const Asset* asset = findAsset(controller_->project(), id);
    if (!asset) return;
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Replace Asset"), QString(),
        QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.svg);;All files (*)"));
    if (file.isEmpty()) return;
    std::filesystem::path target = controller_->assetRoot() / std::filesystem::path(asset->path);
    std::error_code ec;
    std::filesystem::create_directories(target.parent_path(), ec);
    std::filesystem::remove(target, ec);
    if (!std::filesystem::copy_file(std::filesystem::path(file.toStdString()), target,
                                    std::filesystem::copy_options::overwrite_existing, ec)) {
        emit logMessage(QStringLiteral("Replace failed: %1").arg(QString::fromStdString(ec.message())));
        return;
    }
    controller_->beginEdit("Replace Asset", "");
    if (Asset* editable = findAsset(controller_->project(), id)) {
        QImage image(file);
        if (!image.isNull()) {
            editable->width = image.width();
            editable->height = image.height();
        }
    }
    controller_->endEdit();
    controller_->invalidateAssetCache();
    controller_->notifyStructure();
    emit logMessage(QStringLiteral("Replaced asset file: %1").arg(QString::fromStdString(asset->path)));
    rebuild();
}

void LibraryPanel::deleteSelected() {
    const std::string kind = selectedKind();
    const std::string id = selectedId();
    if (id.empty()) return;
    if (kind == "symbol") {
        const Symbol* symbol = findSymbol(controller_->project(), id);
        if (!symbol) return;
        QString name = QString::fromStdString(symbol->name);
        if (QMessageBox::question(this, QStringLiteral("Delete Symbol"),
                                  QStringLiteral("Delete symbol '%1'? Instances of it will show a placeholder.").arg(name)) !=
            QMessageBox::Yes) {
            return;
        }
        controller_->beginEdit("Delete Symbol");
        auto& symbols = controller_->project().symbols;
        symbols.erase(std::remove_if(symbols.begin(), symbols.end(), [&](const Symbol& s) { return s.id == id; }), symbols.end());
        controller_->endEdit();
        controller_->notifyStructure();
        emit logMessage(QStringLiteral("Deleted symbol: %1").arg(name));
    } else if (kind == "asset") {
        const Asset* asset = findAsset(controller_->project(), id);
        if (!asset) return;
        QString name = QString::fromStdString(asset->name);
        controller_->beginEdit("Delete Asset");
        controller_->removeAsset(id);
        controller_->endEdit();
        controller_->notifyStructure();
        emit logMessage(QStringLiteral("Removed asset from project: %1").arg(name));
    }
}

void LibraryPanel::newSymbol() {
    Project& project = controller_->project();
    std::vector<std::string> names;
    for (const auto& s : project.symbols) names.push_back(s.name);
    Symbol symbol;
    symbol.id = ids::generate("sym");
    symbol.name = uniqueName(names, "Symbol");
    symbol.type = SymbolType::Graphic;
    const Scene* scene = controller_->scene();
    if (!scene && !project.scenes.empty()) scene = &project.scenes.front();
    if (scene) {
        symbol.width = 120.0;
        symbol.height = 120.0;
    }
    Layer layer = timeline::makeLayer("Layer 1");
    layer.spans.push_back(timeline::makeSpan(0, 1));
    symbol.layers.push_back(layer);

    controller_->beginEdit("New Symbol");
    project.symbols.push_back(symbol);
    controller_->endEdit();
    controller_->notifyStructure();
    emit logMessage(QStringLiteral("Created symbol: %1. Double-click it in the Library to edit.").arg(QString::fromStdString(symbol.name)));
    rebuild();
}

void LibraryPanel::editSelected() {
    if (selectedKind() != "symbol") return;
    controller_->setEditSymbol(selectedId());
}

} // namespace fbr::studio
