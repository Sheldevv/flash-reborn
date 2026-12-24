#include "Panels.h"

#include "StageView.h"

#include "flashreborn/document/TimelineOps.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFontComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace fbr::studio {

namespace {

void applyEdit(DocumentController* controller, const char* label, const char* mergeKey,
               const std::function<void()>& mutate, bool structure = false) {
    controller->beginEdit(label, mergeKey);
    mutate();
    controller->endEdit();
    if (structure) controller->notifyStructure();
}

QDoubleSpinBox* makeSpin(QWidget* parent, double value, double min, double max, double step, int decimals,
                         const QString& suffix = QString()) {
    auto* spin = new QDoubleSpinBox(parent);
    spin->setRange(min, max);
    spin->setSingleStep(step);
    spin->setDecimals(decimals);
    spin->setValue(value);
    if (!suffix.isEmpty()) spin->setSuffix(suffix);
    spin->setKeyboardTracking(false);
    spin->setMinimumWidth(74);
    return spin;
}

void styleColorButton(QPushButton* button, const Color& color) {
    QColor q = QColor::fromRgbF(static_cast<float>(clampValue(color.r, 0.0, 1.0)),
                                static_cast<float>(clampValue(color.g, 0.0, 1.0)),
                                static_cast<float>(clampValue(color.b, 0.0, 1.0)));
    int lum = (q.red() * 299 + q.green() * 587 + q.blue() * 114) / 1000;
    button->setText(QString::fromStdString(color.toHex()).toUpper());
    button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; border: 1px solid #666; "
                                         "padding: 3px 8px; border-radius: 3px; }")
                              .arg(q.name(), lum > 140 ? QStringLiteral("#111111") : QStringLiteral("#ffffff")));
}

void pickColor(QWidget* parent, const Color& current, const std::function<void(const Color&)>& onPicked) {
    QColor initial = QColor::fromRgbF(static_cast<float>(current.r), static_cast<float>(current.g),
                                      static_cast<float>(current.b));
    QColor chosen = QColorDialog::getColor(initial, parent, QStringLiteral("Choose Color"));
    if (!chosen.isValid()) return;
    onPicked(Color{chosen.redF(), chosen.greenF(), chosen.blueF(), 1.0});
}

QPushButton* makeColorButton(QWidget* parent, const Color& color, const std::function<void(const Color&)>& onPicked) {
    auto* button = new QPushButton(parent);
    styleColorButton(button, color);
    QObject::connect(button, &QPushButton::clicked, parent, [parent, color, onPicked, button]() {
        pickColor(parent, color, [onPicked, button](const Color& picked) {
            onPicked(picked);
            styleColorButton(button, picked);
        });
    });
    return button;
}

QLabel* sectionLabel(QWidget* parent, const QString& text) {
    auto* label = new QLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() - 0.5);
    label->setFont(font);
    label->setStyleSheet(QStringLiteral("color: palette(mid); padding-top: 3px;"));
    return label;
}

QFrame* separator(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    line->setStyleSheet(QStringLiteral("color: palette(mid);"));
    return line;
}

} // namespace

// ============================================================================
// ToolsPanel
// ============================================================================

ToolsPanel::ToolsPanel(StageView* stage, QWidget* parent) : QWidget(parent), stage_(stage) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 6, 8, 8);
    root->setSpacing(4);

    root->addWidget(sectionLabel(this, QStringLiteral("TOOLS")));

    struct ToolEntry { StageView::Tool tool; const char* label; const char* tip; };
    const ToolEntry entries[] = {
        {StageView::Tool::Select, "Select", "Select and move objects; drag handles to resize or rotate (V)"},
        {StageView::Tool::Subselect, "Subsel", "Edit single path nodes of a shape (A)"},
        {StageView::Tool::Transform, "Transform", "Free transform: move, scale and rotate (Q)"},
        {StageView::Tool::Hand, "Hand", "Pan the Stage (H)"},
        {StageView::Tool::Zoom, "Zoom", "Click to zoom in, Alt+Click to zoom out (Z)"},
        {StageView::Tool::Rect, "Rect", "Draw a rectangle (R)"},
        {StageView::Tool::RoundRect, "Round", "Draw a rounded rectangle (O)"},
        {StageView::Tool::Ellipse, "Ellipse", "Draw an ellipse (E)"},
        {StageView::Tool::Line, "Line", "Draw a line (L)"},
        {StageView::Tool::Pencil, "Pencil", "Draw a freehand vector line (P)"},
        {StageView::Tool::Brush, "Brush", "Draw a thick freehand stroke (B)"},
        {StageView::Tool::Pen, "Pen", "Draw Bezier paths: click nodes, drag handles, click first node to close (N)"},
        {StageView::Tool::Text, "Text", "Add a text object (T)"},
        {StageView::Tool::Eyedropper, "Eyedrop", "Pick a color from the Stage (I)"},
        {StageView::Tool::Eraser, "Eraser", "Delete objects under the cursor (E)"},
    };

    auto* grid = new QGridLayout();
    grid->setSpacing(4);
    int index = 0;
    for (const auto& entry : entries) {
        auto* button = new QToolButton(this);
        button->setText(QString::fromLatin1(entry.label));
        button->setToolTip(QString::fromLatin1(entry.tip));
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setMinimumHeight(26);
        grid->addWidget(button, index / 3, index % 3);
        toolButtons_.append(button);
        StageView::Tool tool = entry.tool;
        connect(button, &QToolButton::clicked, this, [this, tool]() { stage_->setTool(tool); });
        ++index;
    }
    toolButtons_.front()->setChecked(true);
    root->addLayout(grid);

    root->addWidget(separator(this));
    root->addWidget(sectionLabel(this, QStringLiteral("DRAWING")));

    auto* drawingForm = new QFormLayout();
    drawingForm->setContentsMargins(0, 0, 0, 0);
    drawingForm->setLabelAlignment(Qt::AlignLeft);
    drawingForm->setSpacing(5);

    fillButton_ = new QPushButton(this);
    strokeButton_ = new QPushButton(this);
    fillButton_->setToolTip(QStringLiteral("Fill color for shapes and text"));
    strokeButton_->setToolTip(QStringLiteral("Stroke color for shapes and lines"));
    drawingForm->addRow(QStringLiteral("Fill"), fillButton_);
    drawingForm->addRow(QStringLiteral("Stroke"), strokeButton_);

    strokeEnabledCheck_ = new QCheckBox(QStringLiteral("Stroke enabled"), this);
    drawingForm->addRow(QString(), strokeEnabledCheck_);
    strokeWidthSpin_ = makeSpin(this, stage_->strokeWidth(), 0.5, 100.0, 0.5, 1, QStringLiteral(" px"));
    drawingForm->addRow(QStringLiteral("Stroke width"), strokeWidthSpin_);
    brushSizeSpin_ = makeSpin(this, stage_->brushSize(), 1.0, 100.0, 1.0, 1, QStringLiteral(" px"));
    drawingForm->addRow(QStringLiteral("Brush size"), brushSizeSpin_);
    cornerSpin_ = makeSpin(this, stage_->cornerRadius(), 0.0, 200.0, 1.0, 1);
    drawingForm->addRow(QStringLiteral("Corner radius"), cornerSpin_);
    root->addLayout(drawingForm);

    connect(fillButton_, &QPushButton::clicked, this, [this]() {
        pickColor(this, stage_->fillColor(), [this](const Color& c) { stage_->setFillColor(c); });
    });
    connect(strokeButton_, &QPushButton::clicked, this, [this]() {
        pickColor(this, stage_->strokeColor(), [this](const Color& c) { stage_->setStrokeColor(c); });
    });
    connect(strokeEnabledCheck_, &QCheckBox::toggled, this, [this](bool on) { stage_->setStrokeEnabled(on); });
    connect(strokeWidthSpin_, &QDoubleSpinBox::valueChanged, this, [this](double v) { stage_->setStrokeWidth(v); });
    connect(brushSizeSpin_, &QDoubleSpinBox::valueChanged, this, [this](double v) { stage_->setBrushSize(v); });
    connect(cornerSpin_, &QDoubleSpinBox::valueChanged, this, [this](double v) { stage_->setCornerRadius(v); });

    root->addWidget(separator(this));
    root->addWidget(sectionLabel(this, QStringLiteral("STAGE VIEW")));

    gridCheck_ = new QCheckBox(QStringLiteral("Show grid"), this);
    snapCheck_ = new QCheckBox(QStringLiteral("Snap grid"), this);
    guidesCheck_ = new QCheckBox(QStringLiteral("Guides"), this);
    rulersCheck_ = new QCheckBox(QStringLiteral("Rulers"), this);
    gridSizeSpin_ = makeSpin(this, 20.0, 2.0, 500.0, 1.0, 0, QStringLiteral(" px"));
    auto* viewGrid = new QGridLayout();
    viewGrid->setContentsMargins(0, 0, 0, 0);
    viewGrid->setHorizontalSpacing(8);
    viewGrid->setVerticalSpacing(4);
    viewGrid->addWidget(gridCheck_, 0, 0);
    viewGrid->addWidget(snapCheck_, 0, 1);
    viewGrid->addWidget(guidesCheck_, 1, 0);
    viewGrid->addWidget(rulersCheck_, 1, 1);
    viewGrid->addWidget(new QLabel(QStringLiteral("Grid size"), this), 2, 0);
    viewGrid->addWidget(gridSizeSpin_, 2, 1);
    root->addLayout(viewGrid);

    connect(gridCheck_, &QCheckBox::toggled, this, [this](bool on) { stage_->setGridVisible(on); });
    connect(snapCheck_, &QCheckBox::toggled, this, [this](bool on) { stage_->setSnapToGrid(on); });
    connect(guidesCheck_, &QCheckBox::toggled, this, [this](bool on) { stage_->setShowGuides(on); });
    connect(rulersCheck_, &QCheckBox::toggled, this, [this](bool on) { stage_->setShowRulers(on); });
    connect(gridSizeSpin_, &QDoubleSpinBox::valueChanged, this, [this](double v) { stage_->setGridSize(v); });

    root->addStretch(1);

    connect(stage_, &StageView::optionsChanged, this, &ToolsPanel::syncFromStage);
    syncFromStage();
}

void ToolsPanel::updateColorButtons() {
    styleColorButton(fillButton_, stage_->fillColor());
    styleColorButton(strokeButton_, stage_->strokeColor());
}

void ToolsPanel::syncFromStage() {
    updateColorButtons();
    const QSignalBlocker b1(strokeEnabledCheck_);
    const QSignalBlocker b2(strokeWidthSpin_);
    const QSignalBlocker b3(brushSizeSpin_);
    const QSignalBlocker b4(cornerSpin_);
    const QSignalBlocker b5(gridCheck_);
    const QSignalBlocker b6(snapCheck_);
    const QSignalBlocker b7(guidesCheck_);
    const QSignalBlocker b8(rulersCheck_);
    const QSignalBlocker b9(gridSizeSpin_);
    strokeEnabledCheck_->setChecked(stage_->strokeEnabled());
    strokeWidthSpin_->setValue(stage_->strokeWidth());
    brushSizeSpin_->setValue(stage_->brushSize());
    cornerSpin_->setValue(stage_->cornerRadius());
    gridCheck_->setChecked(stage_->gridVisible());
    snapCheck_->setChecked(stage_->snapToGrid());
    guidesCheck_->setChecked(stage_->showGuides());
    rulersCheck_->setChecked(stage_->showRulers());
}

// ============================================================================
// PropertiesPanel
// ============================================================================

PropertiesPanel::PropertiesPanel(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    headerLabel_ = new QLabel(QStringLiteral("Properties"), this);
    headerLabel_->setContentsMargins(10, 7, 10, 7);
    QFont headerFont = headerLabel_->font();
    headerFont.setBold(true);
    headerLabel_->setFont(headerFont);
    headerLabel_->setStyleSheet(QStringLiteral("background: palette(midlight); color: palette(text);"));
    root->addWidget(headerLabel_);

    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    root->addWidget(scroll_, 1);

    rebuildTimer_ = new QTimer(this);
    rebuildTimer_->setSingleShot(true);
    rebuildTimer_->setInterval(0);
    connect(rebuildTimer_, &QTimer::timeout, this, &PropertiesPanel::rebuild);

    connect(controller_, &DocumentController::selectionChanged, this, &PropertiesPanel::scheduleRebuild);
    connect(controller_, &DocumentController::targetChanged, this, &PropertiesPanel::scheduleRebuild);
    connect(controller_, &DocumentController::frameChanged, this, &PropertiesPanel::scheduleRebuild);
    connect(controller_, &DocumentController::structureChanged, this, &PropertiesPanel::scheduleRebuild);
    rebuild();
}

void PropertiesPanel::scheduleRebuild() { rebuildTimer_->start(); }

void PropertiesPanel::rebuild() {
    if (rebuilding_) return;
    rebuilding_ = true;
    auto* content = new QWidget();
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(10, 8, 10, 10);
    layout->setSpacing(6);

    std::vector<Object*> selected = controller_->selectedObjects();
    if (!selected.empty()) {
        headerLabel_->setText(selected.size() == 1
                                  ? QStringLiteral("Object Properties")
                                  : QStringLiteral("Object Properties (%1 selected)").arg(selected.size()));
        layout->addWidget(buildObjectForm(selected.front(), selected.size()));
    } else if (controller_->target().isSymbol) {
        if (Symbol* symbol = controller_->symbol()) {
            headerLabel_->setText(QStringLiteral("Symbol Properties"));
            layout->addWidget(buildSymbolForm(symbol));
        }
    } else if (Scene* scene = controller_->scene()) {
        headerLabel_->setText(QStringLiteral("Scene Properties"));
        layout->addWidget(buildSceneForm(scene));
        layout->addWidget(separator(content));
        layout->addWidget(buildProjectForm());
    } else {
        headerLabel_->setText(QStringLiteral("Project Properties"));
        layout->addWidget(buildProjectForm());
    }
    layout->addStretch(1);
    scroll_->setWidget(content);
    rebuilding_ = false;
}

QWidget* PropertiesPanel::buildObjectForm(Object* object, size_t selectionCount) {
    auto* content = new QWidget();
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    if (selectionCount > 1) {
        auto* note = new QLabel(QStringLiteral("Editing the first of %1 selected objects.").arg(selectionCount), content);
        note->setWordWrap(true);
        note->setStyleSheet(QStringLiteral("color: palette(mid);"));
        layout->addWidget(note);
    }

    // ---- General ----
    auto* form = new QFormLayout();
    form->setSpacing(5);
    form->setLabelAlignment(Qt::AlignLeft);
    auto* nameEdit = new QLineEdit(QString::fromStdString(object->name), content);
    form->addRow(QStringLiteral("Name"), nameEdit);
    connect(nameEdit, &QLineEdit::editingFinished, content, [this, nameEdit, object]() {
        const std::string newName = nameEdit->text().trimmed().toStdString();
        if (newName.empty() || newName == object->name) return;
        applyEdit(controller_, "Rename Object", "", [object, newName]() { object->name = newName; }, true);
    });
    auto* lockedCheck = new QCheckBox(QStringLiteral("Object locked"), content);
    lockedCheck->setChecked(object->locked);
    form->addRow(QString(), lockedCheck);
    connect(lockedCheck, &QCheckBox::toggled, content, [this, object](bool on) {
        applyEdit(controller_, "Lock Object", "", [object, on]() { object->locked = on; }, true);
    });
    layout->addLayout(form);

    // ---- Transform ----
    layout->addWidget(separator(content));
    layout->addWidget(sectionLabel(content, QStringLiteral("TRANSFORM")));
    auto* transformForm = new QFormLayout();
    transformForm->setSpacing(5);
    transformForm->setLabelAlignment(Qt::AlignLeft);

    auto* xSpin = makeSpin(content, object->transform.x, -100000.0, 100000.0, 1.0, 2);
    auto* ySpin = makeSpin(content, object->transform.y, -100000.0, 100000.0, 1.0, 2);
    auto* rotSpin = makeSpin(content, object->transform.rotation, -3600.0, 3600.0, 1.0, 2, QStringLiteral("°"));
    auto* sxSpin = makeSpin(content, object->transform.scaleX, -100.0, 100.0, 0.05, 3);
    auto* sySpin = makeSpin(content, object->transform.scaleY, -100.0, 100.0, 0.05, 3);
    auto* alphaSpin = makeSpin(content, object->transform.alpha, 0.0, 1.0, 0.05, 2);
    transformForm->addRow(QStringLiteral("X"), xSpin);
    transformForm->addRow(QStringLiteral("Y"), ySpin);
    transformForm->addRow(QStringLiteral("Rotation"), rotSpin);
    transformForm->addRow(QStringLiteral("Scale X"), sxSpin);
    transformForm->addRow(QStringLiteral("Scale Y"), sySpin);
    transformForm->addRow(QStringLiteral("Alpha"), alphaSpin);
    layout->addLayout(transformForm);

    connect(xSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
        applyEdit(controller_, "Move", "prop.x", [object, v]() { object->transform.x = v; });
    });
    connect(ySpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
        applyEdit(controller_, "Move", "prop.y", [object, v]() { object->transform.y = v; });
    });
    connect(rotSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
        applyEdit(controller_, "Rotate", "prop.rotation", [object, v]() { object->transform.rotation = v; }, true);
    });
    connect(sxSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
        applyEdit(controller_, "Resize", "prop.scalex", [object, v]() { object->transform.scaleX = v; }, true);
    });
    connect(sySpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
        applyEdit(controller_, "Resize", "prop.scaley", [object, v]() { object->transform.scaleY = v; }, true);
    });
    connect(alphaSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
        applyEdit(controller_, "Change Opacity", "prop.alpha", [object, v]() { object->transform.alpha = v; }, true);
    });

    // ---- Type specific ----
    layout->addWidget(separator(content));

    switch (object->type) {
    case ObjectType::Shape: {
        layout->addWidget(sectionLabel(content, QStringLiteral("FILL & STROKE")));
        auto* fillForm = new QFormLayout();
        fillForm->setSpacing(5);
        fillForm->setLabelAlignment(Qt::AlignLeft);

        auto* fillTypeCombo = new QComboBox(content);
        fillTypeCombo->addItems({QStringLiteral("None"), QStringLiteral("Solid"), QStringLiteral("Linear Gradient"),
                                 QStringLiteral("Radial Gradient")});
        fillTypeCombo->setCurrentIndex(static_cast<int>(object->fill.type));
        fillForm->addRow(QStringLiteral("Fill type"), fillTypeCombo);
        connect(fillTypeCombo, &QComboBox::currentIndexChanged, content, [this, object](int index) {
            FillType type = static_cast<FillType>(std::clamp(index, 0, 3));
            applyEdit(controller_, "Fill Type", "prop.filltype", [object, type]() { object->fill.type = type; }, true);
        });
        fillForm->addRow(QStringLiteral("Fill color"),
                         makeColorButton(content, object->fill.color, [this, object](const Color& c) {
                             applyEdit(controller_, "Fill Color", "prop.fill", [object, c]() { object->fill.color = c; }, true);
                         }));
        fillForm->addRow(QStringLiteral("Gradient end"),
                         makeColorButton(content, object->fill.color2, [this, object](const Color& c) {
                             applyEdit(controller_, "Gradient Color", "prop.fill2", [object, c]() { object->fill.color2 = c; }, true);
                         }));
        auto* angleSpin = makeSpin(content, object->fill.angle, 0.0, 360.0, 5.0, 1, QStringLiteral("°"));
        fillForm->addRow(QStringLiteral("Gradient angle"), angleSpin);
        connect(angleSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Gradient Angle", "prop.fillangle", [object, v]() { object->fill.angle = v; }, true);
        });

        auto* strokeCheck = new QCheckBox(QStringLiteral("Stroke enabled"), content);
        strokeCheck->setChecked(object->stroke.enabled);
        fillForm->addRow(QString(), strokeCheck);
        connect(strokeCheck, &QCheckBox::toggled, content, [this, object](bool on) {
            applyEdit(controller_, "Stroke", "prop.stroke", [object, on]() { object->stroke.enabled = on; }, true);
        });
        fillForm->addRow(QStringLiteral("Stroke color"),
                         makeColorButton(content, object->stroke.color, [this, object](const Color& c) {
                             applyEdit(controller_, "Stroke Color", "prop.strokecolor", [object, c]() { object->stroke.color = c; }, true);
                         }));
        auto* widthSpin = makeSpin(content, object->stroke.width, 0.0, 200.0, 0.5, 2, QStringLiteral(" px"));
        fillForm->addRow(QStringLiteral("Stroke width"), widthSpin);
        connect(widthSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Stroke Width", "prop.strokewidth", [object, v]() { object->stroke.width = v; }, true);
        });
        auto* capCombo = new QComboBox(content);
        capCombo->addItems({QStringLiteral("Butt"), QStringLiteral("Round"), QStringLiteral("Square")});
        capCombo->setCurrentIndex(static_cast<int>(object->stroke.cap));
        fillForm->addRow(QStringLiteral("Cap"), capCombo);
        connect(capCombo, &QComboBox::currentIndexChanged, content, [this, object](int index) {
            StrokeCap cap = static_cast<StrokeCap>(std::clamp(index, 0, 2));
            applyEdit(controller_, "Stroke Cap", "prop.strokecap", [object, cap]() { object->stroke.cap = cap; }, true);
        });
        auto* joinCombo = new QComboBox(content);
        joinCombo->addItems({QStringLiteral("Miter"), QStringLiteral("Round"), QStringLiteral("Bevel")});
        joinCombo->setCurrentIndex(static_cast<int>(object->stroke.join));
        fillForm->addRow(QStringLiteral("Join"), joinCombo);
        connect(joinCombo, &QComboBox::currentIndexChanged, content, [this, object](int index) {
            StrokeJoin join = static_cast<StrokeJoin>(std::clamp(index, 0, 2));
            applyEdit(controller_, "Stroke Join", "prop.strokejoin", [object, join]() { object->stroke.join = join; }, true);
        });
        layout->addLayout(fillForm);

        size_t nodes = 0;
        size_t subpaths = 0;
        for (const auto& path : object->paths) {
            for (const auto& sub : path.subpaths) {
                ++subpaths;
                nodes += sub.nodes.size();
            }
        }
        auto* info = new QLabel(QStringLiteral("Vector path: %1 subpath(s), %2 node(s). Use Subselect to edit nodes.")
                                    .arg(subpaths).arg(nodes), content);
        info->setWordWrap(true);
        info->setStyleSheet(QStringLiteral("color: palette(mid);"));
        layout->addWidget(info);
        break;
    }
    case ObjectType::Text: {
        layout->addWidget(sectionLabel(content, QStringLiteral("TEXT")));
        auto* textEdit = new QPlainTextEdit(content);
        textEdit->setPlainText(QString::fromStdString(object->text.content));
        textEdit->setFixedHeight(64);
        layout->addWidget(textEdit);
        connect(textEdit, &QPlainTextEdit::textChanged, content, [this, object, textEdit]() {
            std::string value = textEdit->toPlainText().toStdString();
            applyEdit(controller_, "Edit Text", "prop.text", [object, value]() { object->text.content = value; }, true);
        });

        auto* textForm = new QFormLayout();
        textForm->setSpacing(5);
        textForm->setLabelAlignment(Qt::AlignLeft);
        auto* fontCombo = new QFontComboBox(content);
        fontCombo->setCurrentFont(QFont(QString::fromStdString(object->text.fontFamily)));
        textForm->addRow(QStringLiteral("Font"), fontCombo);
        connect(fontCombo, &QFontComboBox::currentFontChanged, content, [this, object](const QFont& font) {
            std::string family = font.family().toStdString();
            applyEdit(controller_, "Font Family", "prop.font", [object, family]() { object->text.fontFamily = family; }, true);
        });
        auto* sizeSpin = makeSpin(content, object->text.fontSize, 4.0, 500.0, 1.0, 1);
        textForm->addRow(QStringLiteral("Size"), sizeSpin);
        connect(sizeSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Font Size", "prop.fontsize", [object, v]() { object->text.fontSize = v; }, true);
        });
        auto* boldCheck = new QCheckBox(QStringLiteral("Bold"), content);
        boldCheck->setChecked(object->text.bold);
        textForm->addRow(boldCheck);
        connect(boldCheck, &QCheckBox::toggled, content, [this, object](bool on) {
            applyEdit(controller_, "Bold", "prop.bold", [object, on]() { object->text.bold = on; }, true);
        });
        auto* italicCheck = new QCheckBox(QStringLiteral("Italic"), content);
        italicCheck->setChecked(object->text.italic);
        textForm->addRow(italicCheck);
        connect(italicCheck, &QCheckBox::toggled, content, [this, object](bool on) {
            applyEdit(controller_, "Italic", "prop.italic", [object, on]() { object->text.italic = on; }, true);
        });
        auto* alignCombo = new QComboBox(content);
        alignCombo->addItems({QStringLiteral("Left"), QStringLiteral("Center"), QStringLiteral("Right")});
        alignCombo->setCurrentIndex(static_cast<int>(object->text.align));
        textForm->addRow(QStringLiteral("Align"), alignCombo);
        connect(alignCombo, &QComboBox::currentIndexChanged, content, [this, object](int index) {
            TextAlign align = static_cast<TextAlign>(std::clamp(index, 0, 2));
            applyEdit(controller_, "Text Align", "prop.align", [object, align]() { object->text.align = align; }, true);
        });
        textForm->addRow(QStringLiteral("Color"), makeColorButton(content, object->text.color, [this, object](const Color& c) {
            applyEdit(controller_, "Text Color", "prop.textcolor", [object, c]() { object->text.color = c; }, true);
        }));
        auto* spacingSpin = makeSpin(content, object->text.letterSpacing, -20.0, 100.0, 0.5, 2);
        textForm->addRow(QStringLiteral("Letter spacing"), spacingSpin);
        connect(spacingSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Letter Spacing", "prop.spacing", [object, v]() { object->text.letterSpacing = v; }, true);
        });
        auto* boxWSpin = makeSpin(content, object->text.boxWidth, 10.0, 20000.0, 5.0, 1);
        auto* boxHSpin = makeSpin(content, object->text.boxHeight, 10.0, 20000.0, 5.0, 1);
        textForm->addRow(QStringLiteral("Box width"), boxWSpin);
        textForm->addRow(QStringLiteral("Box height"), boxHSpin);
        connect(boxWSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Text Box Width", "prop.boxw", [object, v]() { object->text.boxWidth = v; }, true);
        });
        connect(boxHSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Text Box Height", "prop.boxh", [object, v]() { object->text.boxHeight = v; }, true);
        });
        layout->addLayout(textForm);
        break;
    }
    case ObjectType::Bitmap: {
        layout->addWidget(sectionLabel(content, QStringLiteral("IMAGE")));
        auto* imageForm = new QFormLayout();
        imageForm->setSpacing(5);
        imageForm->setLabelAlignment(Qt::AlignLeft);
        const Asset* asset = findAsset(controller_->project(), object->assetId);
        QString infoText = asset ? QString::fromStdString(asset->name + "  (" + asset->path + ")")
                                 : QStringLiteral("Missing asset (%1)").arg(QString::fromStdString(object->assetId));
        auto* assetLabel = new QLabel(infoText, content);
        assetLabel->setWordWrap(true);
        if (!asset || controller_->isAssetMissing(object->assetId)) assetLabel->setStyleSheet(QStringLiteral("color: #e0a030;"));
        imageForm->addRow(QStringLiteral("Asset"), assetLabel);

        auto* assetCombo = new QComboBox(content);
        assetCombo->addItem(QStringLiteral("(choose image)"), QString());
        for (const auto& a : controller_->project().assets) {
            if (a.type != AssetType::Image) continue;
            assetCombo->addItem(QString::fromStdString(a.name), QString::fromStdString(a.id));
        }
        int current = assetCombo->findData(QString::fromStdString(object->assetId));
        if (current >= 0) assetCombo->setCurrentIndex(current);
        imageForm->addRow(QStringLiteral("Replace"), assetCombo);
        connect(assetCombo, &QComboBox::currentIndexChanged, content, [this, object, assetCombo](int) {
            const std::string newId = assetCombo->currentData().toString().toStdString();
            if (newId.empty() || newId == object->assetId) return;
            const Asset* newAsset = findAsset(controller_->project(), newId);
            applyEdit(controller_, "Replace Image", "", [object, newAsset]() {
                object->assetId = newAsset->id;
                if (newAsset->width > 0.0) object->width = newAsset->width;
                if (newAsset->height > 0.0) object->height = newAsset->height;
            }, true);
        });
        auto* wSpin = makeSpin(content, object->width > 0.0 ? object->width : 100.0, 1.0, 20000.0, 5.0, 1);
        auto* hSpin = makeSpin(content, object->height > 0.0 ? object->height : 100.0, 1.0, 20000.0, 5.0, 1);
        imageForm->addRow(QStringLiteral("Width"), wSpin);
        imageForm->addRow(QStringLiteral("Height"), hSpin);
        connect(wSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Image Width", "prop.bmpw", [object, v]() { object->width = v; }, true);
        });
        connect(hSpin, &QDoubleSpinBox::valueChanged, content, [this, object](double v) {
            applyEdit(controller_, "Image Height", "prop.bmph", [object, v]() { object->height = v; }, true);
        });
        layout->addLayout(imageForm);
        break;
    }
    case ObjectType::Instance: {
        layout->addWidget(sectionLabel(content, QStringLiteral("SYMBOL INSTANCE")));
        auto* instForm = new QFormLayout();
        instForm->setSpacing(5);
        instForm->setLabelAlignment(Qt::AlignLeft);
        const Symbol* symbol = findSymbol(controller_->project(), object->symbolId);
        auto* symLabel = new QLabel(symbol ? QString::fromStdString(symbol->name) : QStringLiteral("(missing symbol)"), content);
        if (!symbol) symLabel->setStyleSheet(QStringLiteral("color: #e0a030;"));
        instForm->addRow(QStringLiteral("Symbol"), symLabel);
        auto* instanceNameEdit = new QLineEdit(QString::fromStdString(object->instanceName), content);
        instanceNameEdit->setPlaceholderText(QStringLiteral("Optional runtime name"));
        instForm->addRow(QStringLiteral("Instance name"), instanceNameEdit);
        connect(instanceNameEdit, &QLineEdit::editingFinished, content, [this, object, instanceNameEdit]() {
            const std::string value = instanceNameEdit->text().trimmed().toStdString();
            if (value == object->instanceName) return;
            applyEdit(controller_, "Instance Name", "", [object, value]() { object->instanceName = value; }, true);
        });
        layout->addLayout(instForm);
        if (symbol) {
            auto* editButton = new QPushButton(QStringLiteral("Edit Symbol"), content);
            std::string symbolId = object->symbolId;
            connect(editButton, &QPushButton::clicked, content, [this, symbolId]() { controller_->setEditSymbol(symbolId); });
            layout->addWidget(editButton);
        }
        break;
    }
    case ObjectType::Group: {
        layout->addWidget(sectionLabel(content, QStringLiteral("GROUP")));
        auto* info = new QLabel(QStringLiteral("Group with %1 child object(s).").arg(object->children.size()), content);
        info->setStyleSheet(QStringLiteral("color: palette(mid);"));
        layout->addWidget(info);
        break;
    }
    }
    return content;
}

QWidget* PropertiesPanel::buildSceneForm(Scene* scene) {
    auto* content = new QWidget();
    auto* form = new QFormLayout(content);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(5);
    form->setLabelAlignment(Qt::AlignLeft);

    auto* nameEdit = new QLineEdit(QString::fromStdString(scene->name), content);
    form->addRow(QStringLiteral("Name"), nameEdit);
    connect(nameEdit, &QLineEdit::editingFinished, content, [this, scene, nameEdit]() {
        const std::string value = nameEdit->text().trimmed().toStdString();
        if (value.empty() || value == scene->name) return;
        applyEdit(controller_, "Rename Scene", "", [scene, value]() { scene->name = value; }, true);
    });
    auto* widthSpin = makeSpin(content, scene->width, 64.0, 8192.0, 10.0, 0);
    auto* heightSpin = makeSpin(content, scene->height, 64.0, 8192.0, 10.0, 0);
    form->addRow(QStringLiteral("Width"), widthSpin);
    form->addRow(QStringLiteral("Height"), heightSpin);
    connect(widthSpin, &QDoubleSpinBox::valueChanged, content, [this, scene](double v) {
        applyEdit(controller_, "Scene Width", "prop.scenew", [scene, v]() { scene->width = v; });
    });
    connect(heightSpin, &QDoubleSpinBox::valueChanged, content, [this, scene](double v) {
        applyEdit(controller_, "Scene Height", "prop.sceneh", [scene, v]() { scene->height = v; });
    });
    form->addRow(QStringLiteral("Background"), makeColorButton(content, scene->background, [this, scene](const Color& c) {
        applyEdit(controller_, "Scene Background", "prop.scenebg", [scene, c]() { scene->background = c; }, true);
    }));

    bool isEntry = controller_->project().runtime.entrySceneId == scene->id;
    auto* entryButton = new QPushButton(isEntry ? QStringLiteral("Entry scene") : QStringLiteral("Set as Entry Scene"), content);
    entryButton->setEnabled(!isEntry);
    std::string sceneId = scene->id;
    connect(entryButton, &QPushButton::clicked, content, [this, sceneId]() {
        applyEdit(controller_, "Set Entry Scene", "", [this, sceneId]() {
            controller_->project().runtime.entrySceneId = sceneId;
        }, true);
    });
    form->addRow(QString(), entryButton);

    auto* info = new QLabel(QStringLiteral("%1 layer(s), %2 frame(s).").arg(scene->layers.size()).arg(timeline::totalFrames(scene->layers)),
                            content);
    info->setStyleSheet(QStringLiteral("color: palette(mid);"));
    form->addRow(info);
    return content;
}

QWidget* PropertiesPanel::buildSymbolForm(Symbol* symbol) {
    auto* content = new QWidget();
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    auto* form = new QFormLayout();
    form->setSpacing(5);
    form->setLabelAlignment(Qt::AlignLeft);

    auto* nameEdit = new QLineEdit(QString::fromStdString(symbol->name), content);
    form->addRow(QStringLiteral("Name"), nameEdit);
    connect(nameEdit, &QLineEdit::editingFinished, content, [this, symbol, nameEdit]() {
        const std::string value = nameEdit->text().trimmed().toStdString();
        if (value.empty() || value == symbol->name) return;
        applyEdit(controller_, "Rename Symbol", "", [symbol, value]() { symbol->name = value; }, true);
    });
    auto* typeCombo = new QComboBox(content);
    typeCombo->addItems({QStringLiteral("Graphic"), QStringLiteral("Movie Clip"), QStringLiteral("Button")});
    typeCombo->setCurrentIndex(static_cast<int>(symbol->type));
    form->addRow(QStringLiteral("Type"), typeCombo);
    connect(typeCombo, &QComboBox::currentIndexChanged, content, [this, symbol](int index) {
        SymbolType type = static_cast<SymbolType>(std::clamp(index, 0, 2));
        applyEdit(controller_, "Change Symbol Type", "prop.symtype", [symbol, type]() { symbol->type = type; }, true);
    });
    auto* widthSpin = makeSpin(content, symbol->width, 1.0, 8192.0, 5.0, 1);
    auto* heightSpin = makeSpin(content, symbol->height, 1.0, 8192.0, 5.0, 1);
    form->addRow(QStringLiteral("Width"), widthSpin);
    form->addRow(QStringLiteral("Height"), heightSpin);
    connect(widthSpin, &QDoubleSpinBox::valueChanged, content, [this, symbol](double v) {
        applyEdit(controller_, "Symbol Width", "prop.symw", [symbol, v]() { symbol->width = v; });
    });
    connect(heightSpin, &QDoubleSpinBox::valueChanged, content, [this, symbol](double v) {
        applyEdit(controller_, "Symbol Height", "prop.symh", [symbol, v]() { symbol->height = v; });
    });
    layout->addLayout(form);

    auto* info = new QLabel(QStringLiteral("%1 layer(s), %2 frame(s).").arg(symbol->layers.size()).arg(timeline::totalFrames(symbol->layers)),
                            content);
    info->setStyleSheet(QStringLiteral("color: palette(mid);"));
    layout->addWidget(info);

    auto* back = new QPushButton(QStringLiteral("Back to Scene"), content);
    connect(back, &QPushButton::clicked, content, [this]() { controller_->exitSymbolEdit(); });
    layout->addWidget(back);
    return content;
}

QWidget* PropertiesPanel::buildProjectForm() {
    auto* content = new QWidget();
    auto* form = new QFormLayout(content);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(5);
    form->setLabelAlignment(Qt::AlignLeft);

    auto* nameEdit = new QLineEdit(QString::fromStdString(controller_->project().meta.name), content);
    form->addRow(QStringLiteral("Project name"), nameEdit);
    connect(nameEdit, &QLineEdit::editingFinished, content, [this, nameEdit]() {
        const std::string value = nameEdit->text().trimmed().toStdString();
        if (value.empty() || value == controller_->project().meta.name) return;
        applyEdit(controller_, "Rename Project", "", [this, value]() { controller_->project().meta.name = value; }, true);
    });
    auto* fpsSpin = makeSpin(content, controller_->project().frameRate, 1.0, 240.0, 1.0, 2, QStringLiteral(" fps"));
    form->addRow(QStringLiteral("Frame rate"), fpsSpin);
    connect(fpsSpin, &QDoubleSpinBox::valueChanged, content, [this](double v) {
        applyEdit(controller_, "Frame Rate", "prop.fps", [this, v]() { controller_->project().frameRate = v; });
    });
    auto* authorEdit = new QLineEdit(QString::fromStdString(controller_->project().meta.author), content);
    form->addRow(QStringLiteral("Author"), authorEdit);
    connect(authorEdit, &QLineEdit::editingFinished, content, [this, authorEdit]() {
        const std::string value = authorEdit->text().toStdString();
        if (value == controller_->project().meta.author) return;
        applyEdit(controller_, "Project Author", "", [this, value]() { controller_->project().meta.author = value; });
    });
    auto* descEdit = new QLineEdit(QString::fromStdString(controller_->project().meta.description), content);
    form->addRow(QStringLiteral("Description"), descEdit);
    connect(descEdit, &QLineEdit::editingFinished, content, [this, descEdit]() {
        const std::string value = descEdit->text().toStdString();
        if (value == controller_->project().meta.description) return;
        applyEdit(controller_, "Project Description", "", [this, value]() { controller_->project().meta.description = value; });
    });
    auto* pathLabel = new QLabel(controller_->filePath().isEmpty() ? QStringLiteral("(not saved yet)")
                                                                    : controller_->filePath(), content);
    pathLabel->setWordWrap(true);
    pathLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));
    form->addRow(QStringLiteral("File"), pathLabel);
    auto* assetsLabel = new QLabel(QString::fromStdString(controller_->assetRoot().generic_string()), content);
    assetsLabel->setWordWrap(true);
    assetsLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));
    form->addRow(QStringLiteral("Assets"), assetsLabel);
    return content;
}

// ============================================================================
// ConsolePanel
// ============================================================================

ConsolePanel::ConsolePanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(4);
    auto* bar = new QHBoxLayout();
    auto* clearButton = new QPushButton(QStringLiteral("Clear"), this);
    clearButton->setAutoDefault(false);
    bar->addWidget(clearButton);
    bar->addStretch(1);
    root->addLayout(bar);

    text_ = new QPlainTextEdit(this);
    text_->setReadOnly(true);
    text_->setMaximumBlockCount(2000);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    text_->setFont(mono);
    root->addWidget(text_, 1);
    connect(clearButton, &QPushButton::clicked, this, &ConsolePanel::clear);
}

void ConsolePanel::appendLine(const QString& line) {
    text_->appendPlainText(line);
    text_->verticalScrollBar()->setValue(text_->verticalScrollBar()->maximum());
}

void ConsolePanel::clear() { text_->clear(); }

} // namespace fbr::studio
