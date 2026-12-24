#include "TimelineWidget.h"

#include "flashreborn/document/TimelineOps.h"
#include "flashreborn/scripting/ScriptIr.h"

#include <QContextMenuEvent>
#include <QInputDialog>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace fbr::studio {

namespace {

constexpr int kHeaderH = 30;
constexpr int kRulerH = 22;
constexpr int kLayerH = 26;
constexpr int kLayerListW = 196;

QColor mixColor(const QColor& a, const QColor& b, double t) {
    return QColor::fromRgbF(static_cast<float>(a.redF() + (b.redF() - a.redF()) * t),
                            static_cast<float>(a.greenF() + (b.greenF() - a.greenF()) * t),
                            static_cast<float>(a.blueF() + (b.blueF() - a.blueF()) * t), 1.0f);
}

} // namespace

TimelineWidget::TimelineWidget(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setFocusPolicy(Qt::ClickFocus);
    setMouseTracking(true);
    setMinimumHeight(150);
    setAutoFillBackground(false);

    connect(controller_, &DocumentController::changed, this, qOverload<>(&QWidget::update));
    connect(controller_, &DocumentController::structureChanged, this, [this]() {
        layerScroll_ = 0;
        update();
    });
    connect(controller_, &DocumentController::targetChanged, this, [this]() {
        firstFrame_ = 0;
        layerScroll_ = 0;
        update();
    });
    connect(controller_, &DocumentController::frameChanged, this, [this](int) {
        ensurePlayheadVisible();
        update();
    });
}

int TimelineWidget::layersTop() const { return kHeaderH + kRulerH; }

int TimelineWidget::layerCount() const {
    const auto* layers = controller_->layers();
    return layers ? static_cast<int>(layers->size()) : 0;
}

int TimelineWidget::layerAtY(int y) const {
    if (y < layersTop()) return -1;
    int index = (y - layersTop() + layerScroll_) / kLayerH;
    if (index < 0 || index >= layerCount()) return -1;
    return index;
}

int TimelineWidget::visibleColumns() const {
    return std::max(1, static_cast<int>((width() - kLayerListW) / frameWidth_));
}

int TimelineWidget::frameAtX(int x) const {
    if (x < kLayerListW) return -1;
    return firstFrame_ + static_cast<int>((x - kLayerListW) / frameWidth_);
}

void TimelineWidget::ensurePlayheadVisible() {
    int cols = visibleColumns();
    int frame = controller_->frame();
    if (frame < firstFrame_) firstFrame_ = frame;
    if (frame >= firstFrame_ + cols) firstFrame_ = frame - cols + 1;
    if (firstFrame_ < 0) firstFrame_ = 0;
}

void TimelineWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    ensurePlayheadVisible();
    if (renameEdit_) commitRename();
}

// ---- Commands ------------------------------------------------------------------

void TimelineWidget::insertFrame() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Insert Frame");
    timeline::insertFrame(*layer, controller_->frame());
    controller_->endEdit();
    emit statusMessage(QStringLiteral("Frame inserted"));
}

void TimelineWidget::insertKeyframe() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Insert Keyframe");
    timeline::insertKeyframe(*layer, controller_->frame());
    controller_->endEdit();
    emit statusMessage(QStringLiteral("Keyframe inserted"));
}

void TimelineWidget::insertBlankKeyframe() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Insert Blank Keyframe");
    timeline::insertBlankKeyframe(*layer, controller_->frame());
    controller_->endEdit();
    emit statusMessage(QStringLiteral("Blank keyframe inserted"));
}

void TimelineWidget::deleteFrame() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Delete Frame");
    timeline::deleteFrame(*layer, controller_->frame());
    controller_->endEdit();
}

void TimelineWidget::clearKeyframe() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Clear Keyframe");
    timeline::clearKeyframe(*layer, controller_->frame());
    controller_->endEdit();
}

void TimelineWidget::toggleTween() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    const FrameSpan* span = timeline::spanAt(*layer, controller_->frame());
    if (!span) return;
    controller_->beginEdit("Motion Tween");
    if (span->tween.type == TweenType::Motion) {
        timeline::removeTween(*layer, controller_->frame());
        emit statusMessage(QStringLiteral("Tween removed"));
    } else {
        if (timeline::createTween(*layer, controller_->frame(), TweenType::Motion)) {
            emit statusMessage(QStringLiteral("Motion tween created"));
        } else {
            emit statusMessage(QStringLiteral("A motion tween needs a following keyframe in the layer"));
        }
    }
    controller_->endEdit();
}

void TimelineWidget::removeTween() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Remove Tween");
    timeline::removeTween(*layer, controller_->frame());
    controller_->endEdit();
}

void TimelineWidget::copyFrames() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    int start = controller_->frame();
    const FrameSpan* span = timeline::spanAt(*layer, start);
    int end = span ? span->end() : start + 1;
    frameClipboard_.clip = timeline::copyFrames(*layer, start, end);
    frameClipboard_.valid = true;
    frameClipboardLength_ = frameClipboard_.clip.totalLength;
    emit statusMessage(QStringLiteral("Copied %1 frame(s)").arg(frameClipboardLength_));
}

void TimelineWidget::pasteFrames() {
    if (!frameClipboard_.valid) return;
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Paste Frames");
    timeline::pasteFrames(*layer, controller_->frame(), frameClipboard_.clip);
    controller_->endEdit();
    emit statusMessage(QStringLiteral("Frames pasted"));
}

void TimelineWidget::setFrameLabel() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    const FrameSpan* span = timeline::spanAt(*layer, controller_->frame());
    if (!span) return;
    bool ok = false;
    QString current = QString::fromStdString(span->label);
    QString text = QInputDialog::getText(this, QStringLiteral("Frame Label"), QStringLiteral("Label:"),
                                         QLineEdit::Normal, current, &ok);
    if (!ok) return;
    controller_->beginEdit("Frame Label");
    timeline::setFrameLabel(*layer, controller_->frame(), text.toStdString());
    controller_->endEdit();
}

void TimelineWidget::addLayer() {
    auto* layers = controller_->layers();
    if (!layers) return;
    controller_->beginEdit("Add Layer");
    int index = controller_->activeLayerIndex();
    Layer layer = timeline::makeLayer(timeline::uniqueLayerName(*layers, "Layer"));
    timeline::addLayer(*layers, layer, index);
    controller_->setActiveLayer(index);
    controller_->endEdit();
    controller_->notifyStructure();
    emit statusMessage(QStringLiteral("Layer added"));
}

void TimelineWidget::deleteLayer() {
    auto* layers = controller_->layers();
    if (!layers || layers->size() <= 1) {
        emit statusMessage(QStringLiteral("A scene needs at least one layer"));
        return;
    }
    int index = controller_->activeLayerIndex();
    controller_->beginEdit("Delete Layer");
    timeline::removeLayer(*layers, index);
    controller_->setActiveLayer(std::min(index, static_cast<int>(layers->size()) - 1));
    controller_->endEdit();
    controller_->notifyStructure();
}

void TimelineWidget::renameActiveLayer() {
    int index = controller_->activeLayerIndex();
    if (index >= 0) beginRename(index);
}

void TimelineWidget::beginRename(int layerIndex) {
    auto* layers = controller_->layers();
    if (!layers || layerIndex < 0 || layerIndex >= static_cast<int>(layers->size())) return;
    commitRename();
    renameLayer_ = layerIndex;
    renameEdit_ = new QLineEdit(this);
    renameEdit_->setText(QString::fromStdString((*layers)[static_cast<size_t>(layerIndex)].name));
    renameEdit_->setGeometry(44, layersTop() + layerIndex * kLayerH - layerScroll_ + 2,
                             kLayerListW - 48, kLayerH - 4);
    renameEdit_->selectAll();
    renameEdit_->show();
    renameEdit_->setFocus();
    connect(renameEdit_, &QLineEdit::editingFinished, this, [this]() { commitRename(); });
}

void TimelineWidget::commitRename() {
    if (!renameEdit_) return;
    QLineEdit* edit = renameEdit_;
    renameEdit_ = nullptr;
    int index = renameLayer_;
    renameLayer_ = -1;
    QString text = edit->text().trimmed();
    edit->deleteLater();
    auto* layers = controller_->layers();
    if (layers && index >= 0 && index < static_cast<int>(layers->size()) && !text.isEmpty() &&
        (*layers)[static_cast<size_t>(index)].name != text.toStdString()) {
        controller_->beginEdit("Rename Layer");
        (*layers)[static_cast<size_t>(index)].name = text.toStdString();
        controller_->endEdit();
        controller_->notifyStructure();
    }
}

// ---- Painting --------------------------------------------------------------------

void TimelineWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const QColor window = palette().window().color();
    const QColor base = palette().base().color();
    const QColor text = palette().text().color();
    const QColor highlight = palette().highlight().color();
    const QColor textDim = mixColor(text, window, 0.45);
    const QColor border = mixColor(window, text, 0.18);
    const bool dark = window.lightness() < 128;
    const QColor headerBg = dark ? window.lighter(118) : window.darker(106);
    const QColor spanColor = dark ? QColor("#4a4f58") : QColor("#c9d3de");
    const QColor tweenColor = dark ? QColor("#3d6ea8") : QColor("#9fc0e8");

    p.fillRect(rect(), base);

    // ---- Playback header strip ----------------------------------------------
    p.fillRect(QRect(0, 0, width(), kHeaderH), headerBg);
    p.setPen(border);
    p.drawLine(0, kHeaderH - 1, width(), kHeaderH - 1);

    auto buttonRect = [](int x, int w) { return QRectF(x, 5, w, kHeaderH - 11); };
    auto drawButton = [&](const QRectF& r, bool active, const QString& label) {
        p.setPen(QPen(active ? highlight : border, 1.0));
        p.setBrush(active ? QColor(highlight.red(), highlight.green(), highlight.blue(), 60) : QColor(0, 0, 0, 0));
        p.drawRoundedRect(r, 4, 4);
        p.setPen(active ? highlight : text);
        p.drawText(r, Qt::AlignCenter, label);
    };

    // Play / stop button.
    QRectF playRect = buttonRect(6, 28);
    drawButton(playRect, controller_->playing(), QString());
    p.setPen(QPen(text, 1.5));
    p.setBrush(text);
    if (controller_->playing()) {
        p.drawRect(QRectF(playRect.center().x() - 4, playRect.center().y() - 4, 3, 8));
        p.drawRect(QRectF(playRect.center().x() + 1, playRect.center().y() - 4, 3, 8));
    } else {
        QPolygonF tri;
        tri << QPointF(playRect.center().x() - 3, playRect.center().y() - 4)
            << QPointF(playRect.center().x() + 5, playRect.center().y())
            << QPointF(playRect.center().x() - 3, playRect.center().y() + 4);
        p.drawPolygon(tri);
    }
    drawButton(buttonRect(38, 24), false, QStringLiteral("◀"));
    drawButton(buttonRect(66, 24), false, QStringLiteral("▶"));
    drawButton(buttonRect(98, 52), controller_->loop(), QStringLiteral("Loop"));
    drawButton(buttonRect(154, 58), controller_->onionSkin(), QStringLiteral("Onion"));

    p.setPen(textDim);
    p.drawText(QRect(222, 0, width() - 230, kHeaderH), Qt::AlignVCenter | Qt::AlignLeft,
               QStringLiteral("Frame %1 / %2   ·   %3 fps")
                   .arg(controller_->frame() + 1)
                   .arg(controller_->totalFrames())
                   .arg(controller_->project().frameRate, 0, 'g', 4));

    // ---- Layer list column ---------------------------------------------------
    p.fillRect(QRect(0, kHeaderH, kLayerListW, height() - kHeaderH), dark ? window.darker(104) : window.lighter(103));
    p.setPen(border);
    p.drawLine(kLayerListW - 1, kHeaderH, kLayerListW - 1, height());

    QRect layerHeader(0, kHeaderH, kLayerListW, kRulerH);
    p.fillRect(layerHeader, headerBg);
    p.setPen(textDim);
    p.drawText(QRect(8, kHeaderH, 120, kRulerH), Qt::AlignVCenter | Qt::AlignLeft,
               QStringLiteral("LAYERS (%1)").arg(layerCount()));
    // [+] and [-] buttons.
    QRectF plusRect(kLayerListW - 46, kHeaderH + 3, 18, kRulerH - 6);
    QRectF minusRect(kLayerListW - 24, kHeaderH + 3, 18, kRulerH - 6);
    p.setPen(QPen(border, 1.0));
    p.setBrush(QColor(0, 0, 0, 0));
    p.drawRoundedRect(plusRect, 3, 3);
    p.drawRoundedRect(minusRect, 3, 3);
    p.setPen(text);
    p.drawText(plusRect, Qt::AlignCenter, QStringLiteral("+"));
    p.drawText(minusRect, Qt::AlignCenter, QStringLiteral("-"));

    // ---- Frame ruler ---------------------------------------------------------
    QRect rulerRect(kLayerListW, kHeaderH, width() - kLayerListW, kRulerH);
    p.fillRect(rulerRect, headerBg);
    p.setPen(border);
    p.drawLine(kLayerListW, kHeaderH + kRulerH - 1, width(), kHeaderH + kRulerH - 1);

    int cols = visibleColumns();
    int total = controller_->totalFrames();
    int drawFrames = std::max(total + 8, firstFrame_ + cols + 1);
    QFont small = p.font();
    small.setPointSize(7);
    p.setFont(small);
    for (int f = firstFrame_; f < drawFrames; ++f) {
        double x = kLayerListW + (f - firstFrame_) * frameWidth_;
        if (x > width()) break;
        if (f % 5 == 0) {
            p.setPen(textDim);
            p.drawText(QRectF(x - 1, kHeaderH + 2, 34, kRulerH - 4), Qt::AlignVCenter | Qt::AlignLeft,
                       QString::number(f + 1));
            p.setPen(border);
            p.drawLine(QPointF(x, kHeaderH + kRulerH - 6), QPointF(x, kHeaderH + kRulerH - 1));
        } else {
            p.setPen(QPen(border, 1.0));
            p.drawLine(QPointF(x, kHeaderH + kRulerH - 4), QPointF(x, kHeaderH + kRulerH - 1));
        }
    }
    p.setFont(font());

    // ---- Layers and frames ---------------------------------------------------
    p.save();
    p.setClipRect(QRect(0, layersTop(), kLayerListW - 1, height() - layersTop()));
    const auto* layers = controller_->layers();
    if (layers) {
        for (size_t i = 0; i < layers->size(); ++i) {
            int y = layersTop() + static_cast<int>(i) * kLayerH - layerScroll_;
            if (y + kLayerH < layersTop() || y > height()) continue;
            const Layer& layer = (*layers)[i];
            bool active = static_cast<int>(i) == controller_->activeLayerIndex();
            if (active) {
                p.fillRect(QRect(0, y, kLayerListW - 1, kLayerH),
                           QColor(highlight.red(), highlight.green(), highlight.blue(), 46));
                p.fillRect(QRect(0, y, 3, kLayerH), highlight);
            }
            // Eye (visibility) toggle.
            QRectF eyeRect(8, y + 5, 16, 16);
            p.setPen(QPen(layer.visible ? text : textDim, 1.2));
            p.setBrush(Qt::NoBrush);
            QPainterPath eye;
            eye.moveTo(eyeRect.left(), eyeRect.center().y());
            eye.quadTo(eyeRect.center().x(), eyeRect.top() - 2, eyeRect.right(), eyeRect.center().y());
            eye.quadTo(eyeRect.center().x(), eyeRect.bottom() + 2, eyeRect.left(), eyeRect.center().y());
            p.drawPath(eye);
            if (layer.visible) {
                p.setBrush(text);
                p.drawEllipse(eyeRect.center(), 2.4, 2.4);
            } else {
                p.drawLine(QPointF(eyeRect.left() + 1, eyeRect.bottom() - 2),
                           QPointF(eyeRect.right() - 1, eyeRect.top() + 2));
            }
            // Lock toggle.
            QRectF lockRect(28, y + 6, 14, 14);
            p.setPen(QPen(layer.locked ? QColor("#ffb454") : textDim, 1.2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(lockRect.left() + 1, lockRect.top() + 5, 12, 9), 2, 2);
            QPainterPath shackle;
            shackle.moveTo(lockRect.left() + 4, lockRect.top() + 5);
            shackle.lineTo(lockRect.left() + 4, lockRect.top() + 3);
            shackle.quadTo(lockRect.center().x(), lockRect.top() - 2, lockRect.right() - 4, lockRect.top() + 3);
            shackle.lineTo(lockRect.right() - 4, lockRect.top() + 5);
            p.drawPath(shackle);
            // Name.
            p.setPen(active ? text : (layer.locked ? textDim : text));
            p.drawText(QRect(48, y, kLayerListW - 54, kLayerH), Qt::AlignVCenter | Qt::AlignLeft,
                       QString::fromStdString(layer.name));
            p.setPen(QPen(border, 1.0));
            p.drawLine(0, y + kLayerH - 1, kLayerListW - 1, y + kLayerH - 1);
        }
    }
    p.restore();

    // Frame grid.
    p.save();
    p.setClipRect(QRect(kLayerListW, layersTop(), width() - kLayerListW, height() - layersTop()));
    int rows = layerCount();
    int rowsBottom = layersTop() + rows * kLayerH - layerScroll_;
    for (int f = firstFrame_; f < drawFrames; ++f) {
        double x = kLayerListW + (f - firstFrame_) * frameWidth_;
        if (x > width()) break;
        p.setPen(QPen(border, 1.0, Qt::SolidLine));
        if (f % 5 == 0) p.setPen(QPen(mixColor(border, text, 0.18), 1.0));
        p.drawLine(QPointF(x, layersTop()), QPointF(x, std::max(height(), rowsBottom)));
    }

    if (layers) {
        for (size_t i = 0; i < layers->size(); ++i) {
            int y = layersTop() + static_cast<int>(i) * kLayerH - layerScroll_;
            if (y + kLayerH < layersTop() || y > height()) continue;
            const Layer& layer = (*layers)[i];
            bool activeLayer = static_cast<int>(i) == controller_->activeLayerIndex();
            if (activeLayer) {
                p.fillRect(QRect(kLayerListW, y, width() - kLayerListW, kLayerH),
                           QColor(highlight.red(), highlight.green(), highlight.blue(), 22));
            }
            p.setPen(QPen(border, 1.0));
            p.drawLine(kLayerListW, y + kLayerH - 1, width(), y + kLayerH - 1);

            for (const FrameSpan& span : layer.spans) {
                if (span.end() <= firstFrame_ || span.start >= firstFrame_ + cols + 2) continue;
                double x0 = kLayerListW + (span.start - firstFrame_) * frameWidth_;
                double x1 = kLayerListW + (span.end() - firstFrame_) * frameWidth_;
                QRectF spanRect(x0, y + 3, x1 - x0, kLayerH - 6);
                bool tween = span.tween.type == TweenType::Motion && span.length > 1;
                p.setPen(Qt::NoPen);
                p.setBrush(tween ? tweenColor : spanColor);
                p.setOpacity(layer.visible ? 1.0 : 0.45);
                p.drawRect(spanRect);
                p.setOpacity(1.0);

                if (tween) {
                    p.setPen(QPen(mixColor(tweenColor, text, 0.6), 1.2));
                    double cy = spanRect.center().y();
                    p.drawLine(QPointF(x0 + 7, cy), QPointF(x1 - 4, cy));
                    QPolygonF arrow;
                    arrow << QPointF(x1 - 6, cy - 4) << QPointF(x1 - 1, cy) << QPointF(x1 - 6, cy + 4);
                    p.setBrush(mixColor(tweenColor, text, 0.6));
                    p.drawPolygon(arrow);
                }

                // Keyframe marker at the span start.
                double cx = x0 + frameWidth_ * 0.5;
                double cy = y + kLayerH * 0.5;
                p.setPen(QPen(mixColor(spanColor, text, 0.7), 1.2));
                p.setBrush(span.objects.empty() ? QBrush(base) : QBrush(mixColor(spanColor, text, 0.85)));
                if (span.start >= firstFrame_ && span.start < firstFrame_ + cols + 1) {
                    p.drawEllipse(QPointF(cx, cy), 4.0, 4.0);
                }
                // End-of-span marker.
                if (span.length > 1 && span.end() - 1 >= firstFrame_ && span.end() - 1 < firstFrame_ + cols + 1) {
                    double ex = kLayerListW + (span.end() - 1 - firstFrame_) * frameWidth_ + frameWidth_ * 0.5;
                    p.setPen(QPen(mixColor(spanColor, text, 0.55), 1.0));
                    p.setBrush(Qt::NoBrush);
                    p.drawRect(QRectF(ex - 3, cy - 3, 6, 6));
                }
                // Frame label marker.
                if (!span.label.empty()) {
                    double fx = x0 + 2;
                    QPolygonF flag;
                    flag << QPointF(fx, y + 4) << QPointF(fx + 6, y + 7) << QPointF(fx, y + 10);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor("#ffd166"));
                    p.drawPolygon(flag);
                }
            }
        }
    }
    p.restore();

    // Playhead line across layers and ruler.
    {
        int f = controller_->frame();
        double x = kLayerListW + (f - firstFrame_) * frameWidth_ + frameWidth_ * 0.5;
        if (x >= kLayerListW && x <= width()) {
            p.setPen(QPen(QColor("#ff5d5d"), 1.6));
            p.drawLine(QPointF(x, kHeaderH + 2), QPointF(x, height()));
            QPolygonF marker;
            marker << QPointF(x - 5, kHeaderH + 2) << QPointF(x + 5, kHeaderH + 2) << QPointF(x, kHeaderH + 10);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#ff5d5d"));
            p.drawPolygon(marker);
        }
    }

    // Layer reorder indicator.
    if (reorderingLayer_ && dragLayerTo_ >= 0) {
        int y = layersTop() + dragLayerTo_ * kLayerH - layerScroll_;
        p.setPen(QPen(highlight, 2.0));
        p.drawLine(kLayerListW, y, 0, y);
    }
}

// ---- Mouse -----------------------------------------------------------------------

void TimelineWidget::mousePressEvent(QMouseEvent* event) {
    QPointF pos = event->position();
    int x = static_cast<int>(pos.x());
    int y = static_cast<int>(pos.y());
    setFocus();

    if (event->button() == Qt::LeftButton && y < kHeaderH) {
        bool hit = false;
        if (x >= 6 && x <= 34) {
            controller_->setPlaying(!controller_->playing());
            hit = true;
        } else if (x >= 38 && x <= 62) {
            controller_->setFrame(controller_->frame() - 1);
            hit = true;
        } else if (x >= 66 && x <= 90) {
            controller_->setFrame(controller_->frame() + 1);
            hit = true;
        } else if (x >= 98 && x <= 150) {
            controller_->setLoop(!controller_->loop());
            hit = true;
        } else if (x >= 154 && x <= 212) {
            controller_->setOnionSkin(!controller_->onionSkin());
            hit = true;
        }
        if (hit) {
            update();
            return;
        }
    }

    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    // Layer header buttons.
    if (y >= kHeaderH && y < kHeaderH + kRulerH && x < kLayerListW) {
        if (x >= kLayerListW - 46 && x <= kLayerListW - 28) {
            addLayer();
            return;
        }
        if (x >= kLayerListW - 24 && x <= kLayerListW - 6) {
            deleteLayer();
            return;
        }
        return;
    }

    // Ruler: scrub the playhead.
    if (y >= kHeaderH && y < layersTop() && x >= kLayerListW) {
        draggingPlayhead_ = true;
        int frame = frameAtX(x);
        if (frame >= 0) controller_->setFrame(frame);
        return;
    }

    int row = layerAtY(y);
    if (x < kLayerListW) {
        if (row < 0) return;
        auto* layers = controller_->layers();
        if (!layers) return;
        Layer& layer = (*layers)[static_cast<size_t>(row)];
        if (x >= 4 && x <= 25) {
            controller_->beginEdit("Toggle Layer Visibility");
            layer.visible = !layer.visible;
            controller_->endEdit();
            update();
            return;
        }
        if (x >= 26 && x <= 44) {
            controller_->beginEdit("Toggle Layer Lock");
            layer.locked = !layer.locked;
            controller_->endEdit();
            update();
            return;
        }
        controller_->setActiveLayer(row);
        dragLayerFrom_ = row;
        dragLayerTo_ = row;
        reorderingLayer_ = false;
        return;
    }

    // Frame grid.
    int frame = frameAtX(x);
    if (frame >= 0) {
        if (row >= 0) controller_->setActiveLayer(row);
        controller_->setFrame(frame);
        draggingPlayhead_ = true;
    }
}

void TimelineWidget::mouseMoveEvent(QMouseEvent* event) {
    QPointF pos = event->position();
    int x = static_cast<int>(pos.x());
    int y = static_cast<int>(pos.y());

    if (draggingPlayhead_ && x >= kLayerListW) {
        int frame = frameAtX(x);
        if (frame >= 0) controller_->setFrame(frame);
        return;
    }
    if (dragLayerFrom_ >= 0) {
        if (!reorderingLayer_ && std::abs(y - (layersTop() + dragLayerFrom_ * kLayerH - layerScroll_ + kLayerH / 2)) > 5) {
            reorderingLayer_ = true;
        }
        if (reorderingLayer_) {
            int target = (y - layersTop() + layerScroll_ + kLayerH / 2) / kLayerH;
            target = std::clamp(target, 0, std::max(0, layerCount() - 1));
            dragLayerTo_ = target;
            update();
        }
    }
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (draggingPlayhead_) {
        draggingPlayhead_ = false;
        return;
    }
    if (dragLayerFrom_ >= 0) {
        int from = dragLayerFrom_;
        int to = dragLayerTo_;
        bool reorder = reorderingLayer_ && to >= 0 && to != from;
        dragLayerFrom_ = -1;
        dragLayerTo_ = -1;
        reorderingLayer_ = false;
        if (reorder) {
            auto* layers = controller_->layers();
            if (layers) {
                controller_->beginEdit("Reorder Layers");
                timeline::moveLayer(*layers, from, to);
                controller_->setActiveLayer(to);
                controller_->endEdit();
                controller_->notifyStructure();
            }
        }
        update();
    }
}

void TimelineWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    QPointF pos = event->position();
    int x = static_cast<int>(pos.x());
    int y = static_cast<int>(pos.y());
    int row = layerAtY(y);
    if (x < 44 && row >= 0) {
        // Double-click on the eye/lock area toggles visibility.
        applyLayerToggle(row, false);
        return;
    }
    if (x < kLayerListW && row >= 0) {
        beginRename(row);
        return;
    }
    if (y >= layersTop() && x >= kLayerListW && row >= 0) {
        int frame = frameAtX(x);
        if (frame >= 0) {
            controller_->setActiveLayer(row);
            controller_->setFrame(frame);
            setFrameLabel();
        }
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TimelineWidget::applyLayerToggle(int layerIndex, bool visibility) {
    auto* layers = controller_->layers();
    if (!layers || layerIndex < 0 || layerIndex >= static_cast<int>(layers->size())) return;
    Layer& layer = (*layers)[static_cast<size_t>(layerIndex)];
    controller_->beginEdit("Toggle Layer Visibility");
    layer.visible = visibility ? true : !layer.visible;
    controller_->endEdit();
    update();
}

void TimelineWidget::applyLayerLock(int layerIndex) {
    auto* layers = controller_->layers();
    if (!layers || layerIndex < 0 || layerIndex >= static_cast<int>(layers->size())) return;
    Layer& layer = (*layers)[static_cast<size_t>(layerIndex)];
    controller_->beginEdit("Toggle Layer Lock");
    layer.locked = !layer.locked;
    controller_->endEdit();
    update();
}

void TimelineWidget::wheelEvent(QWheelEvent* event) {
    int delta = event->angleDelta().y();
    if (delta == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    if (event->modifiers() & Qt::ControlModifier) {
        double oldWidth = frameWidth_;
        frameWidth_ = std::clamp(frameWidth_ * (delta > 0 ? 1.15 : 1.0 / 1.15), 8.0, 40.0);
        if (frameWidth_ != oldWidth) {
            int anchorFrame = frameAtX(std::max(kLayerListW, static_cast<int>(event->position().x())));
            if (anchorFrame >= 0) {
                int colsBefore = std::max(1, static_cast<int>((event->position().x() - kLayerListW) / oldWidth));
                firstFrame_ = std::max(0, anchorFrame - std::max(0, static_cast<int>((event->position().x() - kLayerListW) / frameWidth_)));
                (void)colsBefore;
            }
            ensurePlayheadVisible();
            update();
        }
        return;
    }
    if ((event->modifiers() & Qt::ShiftModifier) || event->position().x() >= kLayerListW) {
        if (event->modifiers() & Qt::ShiftModifier) {
            firstFrame_ = std::max(0, firstFrame_ - (delta > 0 ? 3 : -3));
        } else {
            int maxScroll = std::max(0, layerCount() * kLayerH - (height() - layersTop()));
            layerScroll_ = std::clamp(layerScroll_ - delta / 2, 0, maxScroll);
        }
        update();
        return;
    }
    int maxScroll = std::max(0, layerCount() * kLayerH - (height() - layersTop()));
    layerScroll_ = std::clamp(layerScroll_ - delta / 2, 0, maxScroll);
    update();
}

void TimelineWidget::contextMenuEvent(QContextMenuEvent* event) {
    QPoint pos = event->pos();
    int row = layerAtY(pos.y());
    if (pos.x() >= kLayerListW && row >= 0) {
        int frame = frameAtX(pos.x());
        if (frame >= 0) {
            controller_->setActiveLayer(row);
            controller_->setFrame(frame);
        }
    } else if (row >= 0) {
        controller_->setActiveLayer(row);
    }
    if (renameEdit_) commitRename();

    QMenu menu(this);
    const Layer* layer = controller_->activeLayer();
    const FrameSpan* span = layer ? timeline::spanAt(*layer, controller_->frame()) : nullptr;
    bool hasSpan = span != nullptr;
    bool hasTween = span && span->tween.type == TweenType::Motion;

    menu.addAction(QStringLiteral("Insert Frame\tF5"), this, &TimelineWidget::insertFrame);
    menu.addAction(QStringLiteral("Insert Keyframe\tF6"), this, &TimelineWidget::insertKeyframe);
    menu.addAction(QStringLiteral("Insert Blank Keyframe\tF7"), this, &TimelineWidget::insertBlankKeyframe);
    menu.addAction(QStringLiteral("Delete Frame\tShift+F5"), this, &TimelineWidget::deleteFrame);
    menu.addSeparator();
    QAction* clearAct = menu.addAction(QStringLiteral("Clear Keyframe\tShift+F6"), this, &TimelineWidget::clearKeyframe);
    clearAct->setEnabled(hasSpan && span->length > 0);
    QAction* tweenAct = menu.addAction(hasTween ? QStringLiteral("Remove Motion Tween") : QStringLiteral("Create Motion Tween"),
                                       this, [this, hasTween]() {
                                           if (hasTween) removeTween();
                                           else toggleTween();
                                       });
    tweenAct->setEnabled(hasSpan);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Copy Frames\tCtrl+Alt+C"), this, &TimelineWidget::copyFrames);
    QAction* pasteAct = menu.addAction(QStringLiteral("Paste Frames\tCtrl+Alt+V"), this, &TimelineWidget::pasteFrames);
    pasteAct->setEnabled(frameClipboard_.valid);
    menu.addAction(QStringLiteral("Frame Label..."), this, &TimelineWidget::setFrameLabel)->setEnabled(hasSpan);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Insert Layer"), this, &TimelineWidget::addLayer);
    QAction* delLayer = menu.addAction(QStringLiteral("Delete Layer"), this, &TimelineWidget::deleteLayer);
    delLayer->setEnabled(layerCount() > 1);
    menu.addAction(QStringLiteral("Rename Layer..."), this, &TimelineWidget::renameActiveLayer);
    menu.exec(event->globalPos());
}

} // namespace fbr::studio
