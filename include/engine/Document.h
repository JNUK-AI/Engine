#pragma once
#include <deque>
#include <engine/World.h>

namespace Engine {
/// @brief Track undoable edits to an authored world.
/// @details A gesture can span several frames before commit() records its result.
class Document {
public:
    /// @brief Start a clean history.
    /// @details The initial world serves as both the saved and committed snapshot.
    /// @param world Initial authoring state, empty by default.
    explicit Document(World world = { });

    /// @brief Access the editable world.
    /// @details Changes take effect immediately and can be grouped by commit().
    /// @return Mutable reference to the current draft.
    World& draft() { return m_draft; }

    /// @brief Inspect the authored state.
    /// @details The draft includes pending edits and remains independent of Play.
    /// @return Read-only reference to the current draft.
    const World& draft() const { return m_draft; }

    /// @brief Check for unsaved work.
    /// @details The comparison includes edits made since the last commit.
    /// @return True when the draft differs from the saved snapshot.
    bool dirty() const { return m_saved != m_draft; }

    /// @brief Record a successful save.
    /// @details Commits pending changes and makes the resulting draft the clean point.
    void markSaved();

    /// @brief Finish an editing gesture.
    /// @details A changed draft clears redo history and retains up to 64 prior snapshots. An unchanged draft
    /// does nothing.
    void commit();

    /// @brief Restore the preceding snapshot.
    /// @details Commits pending changes first and keeps the displaced state for redo.
    /// @return True if an older snapshot was restored.
    bool undo();

    /// @brief Reapply the last undone edit.
    /// @details Committing a new change first discards the abandoned redo history.
    /// @return True if a later snapshot was restored.
    bool redo();

private:
    World m_draft; ///< Current editable state.
    World m_committed; ///< Last completed gesture.
    World m_saved; ///< Snapshot used for the dirty check.
    std::deque<World> m_past; ///< Undo history, oldest first.
    std::deque<World> m_future; ///< Redo stack, most recent undo last.
};
}
