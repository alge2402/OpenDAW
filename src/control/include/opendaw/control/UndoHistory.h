#pragma once
#include <opendaw/model/ProjectState.h>
#include <memory>
#include <vector>
#include <functional>
#include <stdexcept>

namespace opendaw::control
{
// Bounded immutable control-thread snapshots. Commit has a strong exception guarantee.
class UndoHistory final
{
public:
    static constexpr std::size_t maxEdits = 64;
    static constexpr std::size_t maxBytes = 32 * 1024 * 1024;
    explicit UndoHistory(std::shared_ptr<const model::ProjectState> initial);
    UndoHistory(const UndoHistory& other):states_(other.states_),cursor_(other.cursor_){}
    UndoHistory(UndoHistory&& other) noexcept:states_(std::move(other.states_)),cursor_(other.cursor_){}
    UndoHistory& operator=(UndoHistory other){changing(other.current());states_.swap(other.states_);cursor_=other.cursor_;return *this;}
    void setBeforeChange(std::function<bool()> callback){beforeChange_=std::move(callback);}
    void commit(std::shared_ptr<const model::ProjectState> next,std::shared_ptr<const model::ProjectState> capturedPrevious={});
    void replaceCurrent(std::shared_ptr<const model::ProjectState> state){changing(state);states_[cursor_]=std::move(state);}
    bool undo() noexcept;
    bool redo() noexcept;
    [[nodiscard]] bool canUndo() const noexcept { return cursor_ > 0; }
    [[nodiscard]] bool canRedo() const noexcept { return cursor_ + 1 < states_.size(); }
    [[nodiscard]] std::shared_ptr<const model::ProjectState> undoTarget() const noexcept {return canUndo()?states_[cursor_-1]:nullptr;}
    [[nodiscard]] std::shared_ptr<const model::ProjectState> redoTarget() const noexcept {return canRedo()?states_[cursor_+1]:nullptr;}
    [[nodiscard]] const std::shared_ptr<const model::ProjectState>& current() const noexcept { return states_[cursor_]; }
private:
    std::vector<std::shared_ptr<const model::ProjectState>> states_;
    std::size_t cursor_ {};
    std::function<bool()> beforeChange_;
    void changing(const std::shared_ptr<const model::ProjectState>& next){if(next!=current() && beforeChange_ && !beforeChange_())throw std::runtime_error("Cannot invalidate private recovery checkpoint before project mutation");}
};
}
