#pragma once
#include <deque>
#include <engine/World.h>

namespace Engine {
/// Gesture-level history. Keep draft changes across frames until commit().
class Document {
public:
    /// Begin with a clean snapshot and no prior edits.
    explicit Document(World = { });
    /// Mutable authoring state, independent of preview.
    World& draft() { return m_draft; }
    /// Inspect the authored world without editing it.
    const World& draft() const { return m_draft; }
    /// Compare against the last successfully loaded or written snapshot.
    bool dirty() const { return m_saved != m_draft; }
    /// Establish a clean point after a successful save.
    void markSaved();
    /// Record a nonempty gesture and discard any abandoned future.
    void commit();
    /// Return false without changes if no older snapshot exists.
    bool undo();
    /// Restore the last undone snapshot if available.
    bool redo();

private:
    World m_draft;
    World m_committed;
    World m_saved;
    std::deque<World> m_past;
    std::deque<World> m_future;
};
}
