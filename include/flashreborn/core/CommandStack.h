#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace fbr {

struct Command {
    std::string label;
    std::string mergeKey;
    std::function<void()> undo;
    std::function<void()> redo;
};

// The single undo/redo stack shared by the whole editor.
class CommandStack {
public:
    explicit CommandStack(std::size_t limit = 200);

    void push(Command command, bool execute = true);
    bool canUndo() const { return cursor_ > 0; }
    bool canRedo() const { return cursor_ < commands_.size(); }
    bool undo();
    bool redo();
    void clear();

    std::size_t undoCount() const { return cursor_; }
    std::size_t redoCount() const { return commands_.size() - cursor_; }
    std::size_t limit() const { return limit_; }
    void setLimit(std::size_t limit);

    std::string undoLabel() const;
    std::string redoLabel() const;

    // Saved-state tracking for the dirty flag.
    void markSaved();
    bool isClean() const { return cursor_ == savedCursor_ && !historyDiverged_; }

    std::function<void()> onChange;

private:
    friend class TransactionHistory;
    bool canMergeKey(const std::string& mergeKey) const;
    void replaceTop(Command command);
    void notify();

    std::vector<Command> commands_;
    std::size_t cursor_ = 0;
    std::size_t limit_;
    std::size_t savedCursor_ = 0;
    bool historyDiverged_ = false;
    double lastPushTime_ = 0.0;
};

// Wraps document mutations in snapshots and forwards them to a CommandStack.
// Nested begin/commit blocks are grouped into one command. Consecutive commits with
// the same non-empty merge key within a short window merge into one command.
class TransactionHistory {
public:
    using Capture = std::function<std::string()>;
    using Restore = std::function<void(const std::string&)>;

    TransactionHistory(Capture capture, Restore restore, CommandStack* stack = nullptr);

    void begin(const std::string& label, const std::string& mergeKey = std::string());
    // Returns true when a new command was pushed or merged (outermost, state changed).
    bool commit();
    void rollback();
    bool inTransaction() const { return depth_ > 0; }
    int depth() const { return depth_; }
    const std::string& currentLabel() const { return label_; }

    CommandStack& stack() { return ownedStack_; }
    const CommandStack& stack() const { return ownedStack_; }

private:
    Capture capture_;
    Restore restore_;
    CommandStack ownedStack_;
    CommandStack* stack_;
    int depth_ = 0;
    std::string label_;
    std::string mergeKey_;
    std::string before_;
    bool hasBefore_ = false;

    std::string lastMergeKey_;
    std::string lastMergeBefore_;
    std::size_t lastMergeCursor_ = 0;
    double lastMergeTime_ = -1.0e9;
};

} // namespace fbr
