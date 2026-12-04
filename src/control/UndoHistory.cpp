#include <opendaw/control/UndoHistory.h>

namespace opendaw::control
{
UndoHistory::UndoHistory(std::shared_ptr<const model::ProjectState> initial) : states_ { std::move(initial) } {}
void UndoHistory::commit(std::shared_ptr<const model::ProjectState> next,std::shared_ptr<const model::ProjectState> capturedPrevious)
{
    auto replacement = std::vector(states_.begin(), states_.begin() + static_cast<std::ptrdiff_t>(cursor_ + 1));
    if(capturedPrevious)replacement.back()=std::move(capturedPrevious);
    replacement.push_back(std::move(next));
    std::size_t bytes = 0;
    for (const auto& state : replacement) bytes += model::estimatedBytes(*state);
    std::size_t discard = 0;
    while (replacement.size() - discard > 1
           && (replacement.size() - discard > maxEdits + 1 || bytes > maxBytes))
        bytes -= model::estimatedBytes(*replacement[discard++]);
    replacement.erase(replacement.begin(), replacement.begin() + static_cast<std::ptrdiff_t>(discard));
    changing(replacement.back());states_.swap(replacement);
    cursor_ = states_.size() - 1;
}
bool UndoHistory::undo() noexcept { if (!canUndo()) return false;try{changing(states_[cursor_-1]);}catch(...){return false;} --cursor_; return true; }
bool UndoHistory::redo() noexcept { if (!canRedo()) return false;try{changing(states_[cursor_+1]);}catch(...){return false;} ++cursor_; return true; }
}
