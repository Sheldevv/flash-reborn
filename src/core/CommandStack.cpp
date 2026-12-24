#include "flashreborn/core/CommandStack.h"

#include <chrono>
#include <utility>

namespace fbr {

namespace {
double nowSeconds() {
    using namespace std::chrono;
    return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
}
constexpr double kMergeWindowSeconds = 1.5;
} // namespace

CommandStack::CommandStack(std::size_t limit) : limit_(limit == 0 ? 1 : limit) {}

void CommandStack::push(Command command, bool execute) {
    if (execute && command.redo) {
        command.redo();
    }
    if (cursor_ < commands_.size()) {
        commands_.erase(commands_.begin() + static_cast<std::ptrdiff_t>(cursor_), commands_.end());
        historyDiverged_ = true;
        if (savedCursor_ >= cursor_) {
            // The saved state is no longer reachable.
            savedCursor_ = static_cast<std::size_t>(-1);
        }
    }
    commands_.push_back(std::move(command));
    cursor_ = commands_.size();
    lastPushTime_ = nowSeconds();
    if (commands_.size() > limit_) {
        std::size_t drop = commands_.size() - limit_;
        commands_.erase(commands_.begin(), commands_.begin() + static_cast<std::ptrdiff_t>(drop));
        cursor_ -= drop;
        if (savedCursor_ != static_cast<std::size_t>(-1)) {
            savedCursor_ = savedCursor_ > drop ? savedCursor_ - drop : static_cast<std::size_t>(-1);
        }
    }
    notify();
}

bool CommandStack::undo() {
    if (!canUndo()) return false;
    Command& cmd = commands_[cursor_ - 1];
    if (cmd.undo) cmd.undo();
    --cursor_;
    notify();
    return true;
}

bool CommandStack::redo() {
    if (!canRedo()) return false;
    Command& cmd = commands_[cursor_];
    if (cmd.redo) cmd.redo();
    ++cursor_;
    notify();
    return true;
}

void CommandStack::clear() {
    commands_.clear();
    cursor_ = 0;
    savedCursor_ = 0;
    historyDiverged_ = false;
    notify();
}

void CommandStack::setLimit(std::size_t limit) {
    limit_ = limit == 0 ? 1 : limit;
    if (commands_.size() > limit_) {
        std::size_t drop = commands_.size() - limit_;
        commands_.erase(commands_.begin(), commands_.begin() + static_cast<std::ptrdiff_t>(drop));
        cursor_ = cursor_ > drop ? cursor_ - drop : 0;
        if (savedCursor_ != static_cast<std::size_t>(-1)) {
            savedCursor_ = savedCursor_ > drop ? savedCursor_ - drop : static_cast<std::size_t>(-1);
        }
    }
}

std::string CommandStack::undoLabel() const {
    return canUndo() ? commands_[cursor_ - 1].label : std::string();
}

std::string CommandStack::redoLabel() const {
    return canRedo() ? commands_[cursor_].label : std::string();
}

void CommandStack::markSaved() {
    savedCursor_ = cursor_;
    historyDiverged_ = false;
    notify();
}

bool CommandStack::canMergeKey(const std::string& mergeKey) const {
    return canUndo() && !mergeKey.empty() && commands_[cursor_ - 1].mergeKey == mergeKey;
}

void CommandStack::replaceTop(Command command) {
    if (!canUndo()) {
        push(std::move(command), false);
        return;
    }
    commands_[cursor_ - 1] = std::move(command);
    lastPushTime_ = nowSeconds();
    if (savedCursor_ == cursor_) {
        savedCursor_ = static_cast<std::size_t>(-1);
        historyDiverged_ = true;
    }
    notify();
}

void CommandStack::notify() {
    if (onChange) onChange();
}

TransactionHistory::TransactionHistory(Capture capture, Restore restore, CommandStack* stack)
    : capture_(std::move(capture)), restore_(std::move(restore)), stack_(stack ? stack : &ownedStack_) {}

void TransactionHistory::begin(const std::string& label, const std::string& mergeKey) {
    if (depth_ == 0) {
        label_ = label;
        mergeKey_ = mergeKey;
        before_ = capture_ ? capture_() : std::string();
        hasBefore_ = true;
    }
    ++depth_;
}

bool TransactionHistory::commit() {
    if (depth_ == 0) return false;
    --depth_;
    if (depth_ > 0) return false;

    std::string after = capture_ ? capture_() : std::string();
    std::string before = std::exchange(before_, std::string());
    hasBefore_ = false;
    if (after == before) return false;

    auto restore = restore_;
    double now = nowSeconds();
    if (stack_->canMergeKey(mergeKey_)) {
        // Merge into the previous command when nothing else happened in between.
        bool mergeable = stack_->undoCount() == lastMergeCursor_ && lastMergeKey_ == mergeKey_ &&
                         (now - lastMergeTime_) < kMergeWindowSeconds && lastMergeCursor_ == stack_->undoCount();
        if (mergeable) {
            Command merged;
            merged.label = label_;
            merged.mergeKey = mergeKey_;
            std::string mergedBefore = lastMergeBefore_;
            merged.undo = [restore, mergedBefore]() {
                if (restore) restore(mergedBefore);
            };
            merged.redo = [restore, after]() {
                if (restore) restore(after);
            };
            stack_->replaceTop(std::move(merged));
            lastMergeTime_ = now;
            return true;
        }
    }

    Command cmd;
    cmd.label = label_;
    cmd.mergeKey = mergeKey_;
    std::string beforeCopy = before;
    cmd.undo = [restore, beforeCopy]() {
        if (restore) restore(beforeCopy);
    };
    cmd.redo = [restore, after]() {
        if (restore) restore(after);
    };
    // The document already holds the "after" state, so do not run redo again.
    stack_->push(std::move(cmd), false);
    lastMergeKey_ = mergeKey_;
    lastMergeBefore_ = before;
    lastMergeCursor_ = stack_->undoCount();
    lastMergeTime_ = now;
    return true;
}

void TransactionHistory::rollback() {
    if (depth_ == 0) return;
    depth_ = 0;
    if (hasBefore_) {
        if (restore_) restore_(before_);
        before_.clear();
        hasBefore_ = false;
    }
}

} // namespace fbr
