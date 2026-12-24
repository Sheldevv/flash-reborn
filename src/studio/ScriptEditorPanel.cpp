#include "ScriptEditorPanel.h"

#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/Geometry.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTimer>
#include <QVBoxLayout>

#include <set>
#include <algorithm>

namespace fbr::studio {

namespace {

class ScriptHighlighter : public QSyntaxHighlighter {
public:
    explicit ScriptHighlighter(QTextDocument* document) : QSyntaxHighlighter(document) {
        QTextCharFormat keywordFormat;
        keywordFormat.setForeground(QColor("#c586c0"));
        keywordFormat.setFontWeight(QFont::DemiBold);
        const QStringList keywords = {
            "class", "extends", "implements", "import", "package", "function", "override", "public", "private",
            "static", "inline", "var", "final", "new", "return", "if", "else", "for", "while", "do", "switch",
            "case", "default", "break", "continue", "true", "false", "null", "this", "super", "local", "end",
            "then", "elseif", "until", "repeat", "and", "or", "not", "nil", "export", "type", "typedef", "enum"
        };
        for (const QString& keyword : keywords) {
            Rule rule;
            rule.pattern = QRegularExpression(QStringLiteral("\\b") + keyword + QStringLiteral("\\b"));
            rule.format = keywordFormat;
            rules_.push_back(rule);
        }
        QTextCharFormat numberFormat;
        numberFormat.setForeground(QColor("#b5cea8"));
        rules_.push_back({QRegularExpression(QStringLiteral("\\b\\d+(\\.\\d+)?\\b")), numberFormat});

        QTextCharFormat stringFormat;
        stringFormat.setForeground(QColor("#ce9178"));
        rules_.push_back({QRegularExpression(QStringLiteral("\"([^\"\\\\]|\\\\.)*\"")), stringFormat});
        rules_.push_back({QRegularExpression(QStringLiteral("'([^'\\\\]|\\\\.)*'")), stringFormat});

        QTextCharFormat commentFormat;
        commentFormat.setForeground(QColor("#6a9955"));
        commentFormat.setFontItalic(true);
        rules_.push_back({QRegularExpression(QStringLiteral("//[^\n]*")), commentFormat});
        rules_.push_back({QRegularExpression(QStringLiteral("--[^\n]*")), commentFormat});

        QTextCharFormat callFormat;
        callFormat.setForeground(QColor("#dcdcaa"));
        rules_.push_back({QRegularExpression(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_]*(?=\\s*\\()")), callFormat});

        multiLineCommentFormat_.setForeground(QColor("#6a9955"));
        multiLineCommentFormat_.setFontItalic(true);
        commentStart_ = QRegularExpression(QStringLiteral("/\\*"));
        commentEnd_ = QRegularExpression(QStringLiteral("\\*/"));
    }

protected:
    void highlightBlock(const QString& text) override {
        for (const Rule& rule : rules_) {
            auto it = rule.pattern.globalMatch(text);
            while (it.hasNext()) {
                auto match = it.next();
                setFormat(match.capturedStart(), match.capturedLength(), rule.format);
            }
        }
        setCurrentBlockState(0);
        int startIndex = 0;
        if (previousBlockState() != 1) startIndex = text.indexOf(commentStart_);
        while (startIndex >= 0) {
            auto endMatch = commentEnd_.match(text, startIndex);
            int endIndex = endMatch.hasMatch() ? endMatch.capturedEnd() : text.length();
            int commentLength = endIndex - startIndex;
            setFormat(startIndex, commentLength, multiLineCommentFormat_);
            if (!endMatch.hasMatch()) {
                setCurrentBlockState(1);
                break;
            }
            startIndex = text.indexOf(commentStart_, endIndex);
        }
    }

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    std::vector<Rule> rules_;
    QTextCharFormat multiLineCommentFormat_;
    QRegularExpression commentStart_;
    QRegularExpression commentEnd_;
};

std::string haxeTemplate(const std::string& className) {
    return "package project.scripts;\n\n"
           "import flashreborn.Script;\n\n"
           "// Lifecycle hooks: onStart(), onUpdate(dt), onMessage(name, payload), onDestroy().\n"
           "// Keep the class name: the exporter writes this file as " + className + ".hx.\n"
           "// See docs/SCRIPTING.md for the full API (getVar, setProp, spawn, emit, keyPressed, ...).\n"
           "class " + className + " extends Script\n"
           "{\n"
           "\toverride public function onStart():Void\n"
           "\t{\n"
           "\t\tlog(\"Hello from Haxe\");\n"
           "\t}\n\n"
           "\toverride public function onUpdate(dt:Float):Void\n"
           "\t{\n"
           "\t}\n\n"
           "\toverride public function onMessage(name:String, payload:String):Void\n"
           "\t{\n"
           "\t\tlog(\"Message: \" + name + \" \" + payload);\n"
           "\t}\n"
           "}\n";
}

std::string luauTemplate() {
    return "-- Flash: Reborn Luau script.\n"
           "-- Globals: self (target object name), runtime (Runtime API), log(msg), getVar/setVar,\n"
           "-- getProp/setProp, spawn, emit, onStart/onUpdate/onMessage/onDestroy.\n"
           "-- Luau scripts run in native (cpp) exports only. See docs/SCRIPTING.md.\n"
           "function onStart()\n"
           "    log(\"Hello from Luau\")\n"
           "end\n\n"
           "function onUpdate(dt)\n"
           "end\n\n"
           "function onMessage(name, payload)\n"
           "    log(\"Message: \" .. name)\n"
           "end\n";
}

} // namespace

ScriptEditorPanel::ScriptEditorPanel(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    auto* left = new QWidget(this);
    left->setFixedWidth(210);
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(4);
    auto* title = new QLabel(QStringLiteral("SCRIPT FILES"), left);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() - 1.0);
    title->setFont(titleFont);
    title->setStyleSheet(QStringLiteral("color: palette(mid);"));
    leftLayout->addWidget(title);
    list_ = new QListWidget(left);
    list_->setAlternatingRowColors(true);
    leftLayout->addWidget(list_, 1);
    auto* buttons = new QHBoxLayout();
    auto* newButton = new QPushButton(QStringLiteral("New Script"), left);
    auto* deleteButton = new QPushButton(QStringLiteral("Delete"), left);
    buttons->addWidget(newButton);
    buttons->addWidget(deleteButton);
    leftLayout->addLayout(buttons);
    root->addWidget(left);

    auto* right = new QWidget(this);
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(5);

    auto* formRow = new QHBoxLayout();
    formRow->addWidget(new QLabel(QStringLiteral("Name:"), right));
    nameEdit_ = new QLineEdit(right);
    nameEdit_->setMaximumWidth(170);
    formRow->addWidget(nameEdit_);
    formRow->addWidget(new QLabel(QStringLiteral("Language:"), right));
    languageCombo_ = new QComboBox(right);
    languageCombo_->addItem(QStringLiteral("Haxe"), QStringLiteral("haxe"));
    languageCombo_->addItem(QStringLiteral("Luau (native only)"), QStringLiteral("luau"));
    formRow->addWidget(languageCombo_);
    formRow->addWidget(new QLabel(QStringLiteral("Target:"), right));
    targetCombo_ = new QComboBox(right);
    targetCombo_->setMaximumWidth(150);
    targetCombo_->setToolTip(QStringLiteral("Object the script is attached to (\"self\"). Global = none."));
    formRow->addWidget(targetCombo_);
    formRow->addWidget(new QLabel(QStringLiteral("Scene:"), right));
    sceneCombo_ = new QComboBox(right);
    sceneCombo_->setMaximumWidth(130);
    formRow->addWidget(sceneCombo_);
    formRow->addStretch(1);
    rightLayout->addLayout(formRow);

    editor_ = new QPlainTextEdit(right);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(10);
    editor_->setFont(mono);
    editor_->setTabStopDistance(4 * editor_->fontMetrics().horizontalAdvance(' '));
    editor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    new ScriptHighlighter(editor_->document());
    rightLayout->addWidget(editor_, 1);

    auto* hint = new QLabel(QStringLiteral(
        "Haxe scripts are compiled into exported Haxe/HaxeFlixel players. Luau scripts require hxluau and are "
        "available in native (cpp) exports only. Keep the generated class name Script_<id> for Haxe files in the template."), right);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: palette(mid); font-size: 11px;"));
    rightLayout->addWidget(hint);
    root->addWidget(right, 1);

    refreshTimer_ = new QTimer(this);
    refreshTimer_->setSingleShot(true);
    refreshTimer_->setInterval(0);
    connect(refreshTimer_, &QTimer::timeout, this, &ScriptEditorPanel::refreshAll);

    connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (updating_) return;
        QListWidgetItem* item = list_->item(row);
        if (item) chooseScript(item->data(Qt::UserRole).toString().toStdString());
    });
    connect(newButton, &QPushButton::clicked, this, &ScriptEditorPanel::newScript);
    connect(deleteButton, &QPushButton::clicked, this, &ScriptEditorPanel::deleteScript);
    connect(nameEdit_, &QLineEdit::editingFinished, this, &ScriptEditorPanel::renameScript);
    connect(languageCombo_, &QComboBox::currentIndexChanged, this, [this](int) { languageEdited(); });
    connect(targetCombo_, &QComboBox::currentIndexChanged, this, [this](int) { targetEdited(); });
    connect(sceneCombo_, &QComboBox::currentIndexChanged, this, [this](int) { sceneEdited(); });
    connect(editor_, &QPlainTextEdit::textChanged, this, &ScriptEditorPanel::onTextChanged);
    connect(controller_, &DocumentController::structureChanged, this, [this]() { refreshTimer_->start(); });
    connect(controller_, &DocumentController::targetChanged, this, [this]() { refreshTimer_->start(); });

    refreshAll();
}

ScriptFile* ScriptEditorPanel::currentScript() {
    if (currentId_.empty()) return nullptr;
    return findScript(controller_->project(), currentId_);
}

void ScriptEditorPanel::refreshAll() {
    refreshList();
    refreshCurrent();
}

void ScriptEditorPanel::refreshList() {
    updating_ = true;
    list_->clear();
    const Project& project = controller_->project();
    int selectRow = -1;
    for (size_t i = 0; i < project.scripts.size(); ++i) {
        const ScriptFile& script = project.scripts[i];
        auto* item = new QListWidgetItem(QString::fromStdString(script.name) + QStringLiteral("  ·  ") +
                                             (script.language == ScriptLanguage::Luau ? QStringLiteral("Luau") : QStringLiteral("Haxe")),
                                         list_);
        item->setData(Qt::UserRole, QString::fromStdString(script.id));
        if (script.id == currentId_) selectRow = static_cast<int>(i);
    }
    if (selectRow < 0 && list_->count() > 0) selectRow = 0;
    if (selectRow >= 0) {
        list_->setCurrentRow(selectRow);
        currentId_ = list_->item(selectRow)->data(Qt::UserRole).toString().toStdString();
    } else {
        currentId_.clear();
    }
    updating_ = false;
    refreshCurrent();
}

void ScriptEditorPanel::chooseScript(const std::string& id) {
    currentId_ = id;
    refreshCurrent();
}

void ScriptEditorPanel::refreshCurrent() {
    updating_ = true;
    ScriptFile* script = currentScript();

    // Rebuild object and scene choices.
    targetCombo_->clear();
    targetCombo_->addItem(QStringLiteral("Global"), QString());
    std::set<std::pair<std::string, std::string>> objects; // name, id
    auto collectLayers = [&](const std::vector<Layer>& layers) {
        for (const auto& layer : layers) {
            for (const auto& span : layer.spans) {
                geometry::forEachObjectConst(span.objects, [&](const Object& object) {
                    if (!object.name.empty()) objects.insert({object.name, object.id});
                });
            }
        }
    };
    for (const auto& scene : controller_->project().scenes) collectLayers(scene.layers);
    for (const auto& symbol : controller_->project().symbols) collectLayers(symbol.layers);
    for (const auto& [name, id] : objects) targetCombo_->addItem(QString::fromStdString(name), QString::fromStdString(id));

    sceneCombo_->clear();
    sceneCombo_->addItem(QStringLiteral("All scenes"), QString());
    for (const auto& scene : controller_->project().scenes) {
        sceneCombo_->addItem(QString::fromStdString(scene.name), QString::fromStdString(scene.id));
    }

    if (script) {
        nameEdit_->setEnabled(true);
        nameEdit_->setText(QString::fromStdString(script->name));
        languageCombo_->setEnabled(true);
        languageCombo_->setCurrentIndex(script->language == ScriptLanguage::Luau ? 1 : 0);
        targetCombo_->setEnabled(true);
        int targetIndex = targetCombo_->findData(QString::fromStdString(script->targetObjectId));
        targetCombo_->setCurrentIndex(targetIndex >= 0 ? targetIndex : 0);
        sceneCombo_->setEnabled(true);
        int sceneIndex = sceneCombo_->findData(QString::fromStdString(script->sceneId));
        sceneCombo_->setCurrentIndex(sceneIndex >= 0 ? sceneIndex : 0);
        editor_->setEnabled(true);
        if (editor_->toPlainText().toStdString() != script->source) {
            editor_->setPlainText(QString::fromStdString(script->source));
        }
    } else {
        nameEdit_->setEnabled(false);
        nameEdit_->clear();
        languageCombo_->setEnabled(false);
        targetCombo_->setEnabled(false);
        sceneCombo_->setEnabled(false);
        editor_->setEnabled(false);
        editor_->clear();
    }
    updating_ = false;
}

void ScriptEditorPanel::newScript() {
    bool ok = false;
    const QString language = QInputDialog::getItem(this, QStringLiteral("New Script"), QStringLiteral("Language:"),
                                                   {QStringLiteral("Haxe (HaxeFlixel runtime)"),
                                                    QStringLiteral("Luau (native cpp exports only)")},
                                                   0, false, &ok);
    if (!ok) return;
    Project& project = controller_->project();
    ScriptFile script;
    script.id = ids::generate("script");
    std::vector<std::string> names;
    for (const auto& s : project.scripts) names.push_back(s.name);
    const bool luau = language.startsWith(QStringLiteral("Luau"));
    script.language = luau ? ScriptLanguage::Luau : ScriptLanguage::Haxe;
    script.name = uniqueName(names, luau ? "Script.luau" : "Script.hx");
    script.source = luau ? luauTemplate() : haxeTemplate("Script_" + script.id);
    std::string newId = script.id;

    controller_->beginEdit("New Script");
    project.scripts.push_back(std::move(script));
    controller_->endEdit();
    controller_->notifyStructure();
    currentId_ = newId;
    refreshList();
    emit logMessage(QStringLiteral("Created %1 script: %2").arg(luau ? QStringLiteral("Luau") : QStringLiteral("Haxe"),
                                                              QString::fromStdString(currentScript() ? currentScript()->name : std::string())));
}

void ScriptEditorPanel::deleteScript() {
    ScriptFile* script = currentScript();
    if (!script) return;
    const QString name = QString::fromStdString(script->name);
    if (QMessageBox::question(this, QStringLiteral("Delete Script"), QStringLiteral("Delete script '%1'?").arg(name)) !=
        QMessageBox::Yes) {
        return;
    }
    const std::string id = currentId_;
    auto& scripts = controller_->project().scripts;
    controller_->beginEdit("Delete Script");
    scripts.erase(std::remove_if(scripts.begin(), scripts.end(), [&](const ScriptFile& s) { return s.id == id; }), scripts.end());
    controller_->endEdit();
    currentId_.clear();
    controller_->notifyStructure();
    refreshList();
    emit logMessage(QStringLiteral("Deleted script: %1").arg(name));
}

void ScriptEditorPanel::renameScript() {
    if (updating_) return;
    ScriptFile* script = currentScript();
    if (!script) return;
    const std::string name = nameEdit_->text().trimmed().toStdString();
    if (name.empty() || name == script->name) {
        nameEdit_->setText(QString::fromStdString(script->name));
        return;
    }
    controller_->beginEdit("Rename Script", "script.rename");
    script->name = name;
    controller_->endEdit();
    refreshTimer_->start();
}

void ScriptEditorPanel::languageEdited() {
    if (updating_) return;
    ScriptFile* script = currentScript();
    if (!script) return;
    ScriptLanguage language = languageCombo_->currentIndex() == 1 ? ScriptLanguage::Luau : ScriptLanguage::Haxe;
    if (language == script->language) return;
    controller_->beginEdit("Change Script Language", "script.language");
    script->language = language;
    controller_->endEdit();
    emit logMessage(QStringLiteral("Script language changed. Existing source code was kept."));
    refreshTimer_->start();
}

void ScriptEditorPanel::targetEdited() {
    if (updating_) return;
    ScriptFile* script = currentScript();
    if (!script) return;
    const std::string id = targetCombo_->currentData().toString().toStdString();
    if (id == script->targetObjectId) return;
    controller_->beginEdit("Change Script Target", "script.target");
    script->targetObjectId = id;
    controller_->endEdit();
}

void ScriptEditorPanel::sceneEdited() {
    if (updating_) return;
    ScriptFile* script = currentScript();
    if (!script) return;
    const std::string id = sceneCombo_->currentData().toString().toStdString();
    if (id == script->sceneId) return;
    controller_->beginEdit("Change Script Scene", "script.scene");
    script->sceneId = id;
    controller_->endEdit();
}

void ScriptEditorPanel::onTextChanged() {
    if (updating_) return;
    ScriptFile* script = currentScript();
    if (!script) return;
    const std::string source = editor_->toPlainText().toStdString();
    if (source == script->source) return;
    controller_->beginEdit("Edit Script", "script.text");
    script->source = source;
    controller_->endEdit();
}

} // namespace fbr::studio
