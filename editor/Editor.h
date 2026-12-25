#pragma once
#include "ModelChannel.h"
#include <imgui.h>
#include <orion/Desktop.h>
#include <orion/Document.h>
#include <orion/Renderer.h>

#include <ImGuizmo.h>

namespace Studio {
namespace fs = std::filesystem;

/// @brief Coordinate authoring, Play and the desktop interface.
/// @details The editor owns the document and preview. UI dependencies stay within the editor host.
class Editor {
public:
    /// @brief Construct an empty editor.
    /// @details The graphics context must be current and outlive the editor.
    /// @param registry Populated project registry borrowed for the editor lifetime.
    /// @param samples Requested MSAA samples per pixel for the viewport and model captures.
    explicit Editor(const Orion::Registry& registry, int samples = Orion::Renderer::defaultSamples);

    /// @brief Enable standard-I/O model control.
    /// @details Binds the shared document, preview and capture callback and pins the initial save path.
    void enableModelControl();

    /// @brief Serve a hidden editor session.
    /// @details Requires an enabled model channel. Waits for requests between preview updates and returns on
    /// disconnect.
    void serveHidden();

    /// @brief Build one interactive frame.
    /// @details Handles local editing and preview on the current graphics context before the host presents
    /// the UI.
    /// @param seconds Elapsed frame time in seconds.
    /// @param desktop Host providing movement and camera input.
    void draw(double seconds, Orion::Desktop& desktop);

    /// @brief Handle a file dropped on the editor.
    /// @details Imports OBJ files or requests a guarded project open. Ignores drops during preview or another
    /// action.
    /// @param path Dropped file name.
    void drop(const fs::path& path);

    /// @brief Request an orderly shutdown.
    /// @details Stops preview and prompts for unsaved authoring changes where necessary.
    void requestClose();

    /// @brief Check whether the host accepted shutdown.
    /// @details A pending discard prompt keeps the editor open.
    /// @return True when the host can tear down the UI.
    bool closed() const;

    /// @brief Initialise the project at launch.
    /// @details Opening loads the existing file. Creating reserves a destination and rejects an existing
    /// file.
    /// @param path Initial project location.
    /// @param createFile True to start with a new destination.
    void start(const fs::path& path, bool createFile);

    /// @brief Locate the last viewport centre.
    /// @details The input replay uses this position to target the rendered scene.
    /// @return Centre in screen coordinates.
    ImVec2 viewportCenter() const;

    /// @brief Verify an automated editor frame.
    /// @details Throws std::runtime_error when interactions leave unexpected document, selection or Play
    /// state.
    /// @param frame Zero-based replay frame.
    void checkSmoke(int frame) const;

private:
    /// @brief Identify a pending file or lifecycle command.
    /// @details The editor retains the action across discard, path and overwrite prompts.
    enum class Action {
        None, ///< No pending command.
        New, ///< Start an empty document.
        Open, ///< Replace the document from a project file.
        SaveAs, ///< Choose a project destination.
        Import, ///< Link an OBJ mesh into the current document.
        Close ///< End the editor session.
    };

    /// @brief Guard an editor command.
    /// @details Destructive operations on a dirty document wait for discard confirmation.
    /// @param action Requested command.
    void request(Action action);

    /// @brief Dispatch a cleared command.
    /// @details Resets confirmation flags and either performs the operation or opens the appropriate path
    /// prompt.
    /// @param action Command authorised by the current UI flow.
    void execute(Action action);

    /// @brief Replace the document from disk.
    /// @details Loads a candidate first, then resets history, selection and view on success.
    /// @param path Project file to load.
    void open(const fs::path& path);

    /// @brief Save the current document.
    /// @details Requests a path for an unnamed document and reports write failures in the UI.
    void save();

    /// @brief Write the draft to a chosen path.
    /// @details Updates the current filename and clean point only after successful publication.
    /// @param path Project destination.
    void saveAs(const fs::path& path);

    /// @brief Link a mesh into the draft.
    /// @details Creates, selects and frames one entity after the OBJ is successfully read.
    /// @param path Source OBJ file.
    void import(const fs::path& path);

    /// @brief Apply a submitted file path.
    /// @details Keep the dialogue open for overwrite confirmation or an operation error.
    /// @param saving True for Save As.
    /// @param importing True for an OBJ link.
    void submitPath(bool saving, bool importing);

    /// @brief Check whether a modal dialogue action or error message is active.
    /// @details Returns true when an action is pending or an error string is non-empty.
    /// @return True to keep the modal dialogue open.
    bool hasDialog() const;

    /// @brief Draw the pending file operation.
    /// @details Editing the path clears prior replacement consent.
    /// @return True when the user pressed Cancel.
    bool pathPrompt();

    /// @brief Dispatch Control key combinations.
    /// @details Apply file, history and creation commands only while editing.
    void controlShortcuts();

    /// @brief Dispatch selection and transform commands.
    /// @details Called only when the right mouse button is free and Play is stopped.
    void selectionShortcuts();

    /// @brief Draw file actions.
    /// @details Process menu choices in the current main menu bar.
    /// @param active Whether the simulation was active at the start of the frame.
    void fileMenu(bool active);

    /// @brief Draw editing actions.
    /// @details Process menu choices in the current main menu bar.
    /// @param active Whether the simulation was active at the start of the frame.
    void editMenu(bool active);

    /// @brief Draw camera and sampling options.
    /// @details Process menu choices in the current main menu bar.
    void viewMenu();

    /// @brief Draw simulation controls.
    /// @details Process menu choices in the current main menu bar.
    /// @param active Whether the simulation was active at the start of the frame.
    void playControls(bool active);

    /// @brief Show session and scene statistics.
    /// @details Pair the viewport sidebar with End even when its menu is collapsed.
    void statusBar();

    /// @brief Service the optional model channel.
    /// @details Defer edits during interactive operations and request closure on disconnect.
    void pumpChannel();

    /// @brief Select the parent of the current entity.
    /// @details Reject cyclic hierarchy edits and report them in the status bar.
    void parentSelector();

    /// @brief Edit mesh, light and camera components.
    /// @details Allow removal without retaining references to removed components.
    /// @param entity Selected draft entity for this frame.
    void visualComponents(Orion::Entity& entity) const;

    /// @brief Draw viewport controls or runtime hints.
    /// @details Only the authoring view allows transform mode changes.
    /// @param playing Whether the preview is active.
    void viewportToolbar(bool playing);

    /// @brief Resolve a click in framebuffer coordinates.
    /// @details Ignore camera gestures and active gizmo handles. Focus on a double click.
    /// @param origin Screen position of the viewport.
    /// @param size Dimensions in ImGui units.
    /// @param pixels Framebuffer dimensions in pixels.
    /// @param handles Whether the transform handles are visible.
    void pickSelection(ImVec2 origin, ImVec2 size, glm::ivec2 pixels, bool handles);

    /// @brief Draw editor overlays in the viewport clip rectangle.
    /// @details Display the gizmo only for a visible selection outside camera gestures.
    /// @param frame Extracted scene for this draw.
    /// @param origin Top left in screen coordinates.
    /// @param size Available dimensions in ImGui units.
    /// @return Whether the gizmo is visible.
    bool drawHandles(const Orion::Frame& frame, ImVec2 origin, ImVec2 size);

    /// @brief Verify creation, picking and focus.
    /// @details Throw on unexpected draft size or a missed selection or focus target.
    /// @param frame Zero-based replay frame.
    /// @param hasCube Whether to require a cube.
    void checkSmokeSelection(int frame, bool hasCube) const;

    /// @brief Verify preview and history state.
    /// @details Throw on unexpected dirty, play or pause state outside the drag gesture.
    /// @param frame Zero-based replay frame.
    /// @param hasCube Whether the draft must contain a cube.
    void checkSmokeState(int frame, bool hasCube) const;

    /// @brief Draw and process modal prompts.
    /// @details Maintains pending file actions across frames and displays operation failures.
    void dialogs();

    /// @brief Dispatch keyboard shortcuts.
    /// @details Suppresses commands during text input and popups and limits commands during Play.
    void shortcuts();

    /// @brief Draw the editor menu bar.
    /// @details Routes file, editing and simulation commands through the shared action handlers.
    void menu();

    /// @brief Initialise the dock layout.
    /// @details Builds the default dock tree on request and preserves manual arrangements on later frames.
    void layout();

    /// @brief Draw the hierarchy panel.
    /// @details Indexes children by parent for the current frame and exposes subtree actions.
    void hierarchy();

    /// @brief Draw a hierarchy node and its expanded descendants.
    /// @details Uses entity IDs to distinguish duplicate labels and supports double-click focus.
    /// @param id Entity represented by this row.
    /// @param children Parent-to-child lookup borrowed during traversal.
    void row(Orion::Id id, const std::multimap<Orion::Id, Orion::Id>& children);

    /// @brief Inspect the current selection.
    /// @details Edits the draft’s transform, hierarchy and optional components through the property panel.
    void inspector();

    /// @brief Offer components for attachment.
    /// @details Populates the menu from built-in components and registered behaviours.
    /// @param entity Selected draft entity to modify.
    void componentMenu(Orion::Entity& entity) const;

    /// @brief Edit a renderable surface.
    /// @details Exposes material controls and registered geometry in the inspector.
    /// @param surface Draft material and mesh binding to edit.
    void material(Orion::Surface& surface) const;

    /// @brief Edit behaviour attachments.
    /// @details Presents named numeric fields for each slot and supports removing attachments.
    /// @param entity Selected entity whose ordered scripts are shown.
    static void scripts(Orion::Entity& entity);

    /// @brief Draw the scene viewport.
    /// @details Chooses the editing or runtime view and handles interaction with the rendered scene.
    /// @param seconds Elapsed frame time in seconds.
    /// @param movement Movement axes sampled from the host.
    void viewport(double seconds, glm::vec3 movement);

    /// @brief Move the authoring camera.
    /// @details Scales pan speed by orbit distance and keeps a stable up direction near vertical views.
    /// @param seconds Elapsed frame time in seconds.
    /// @param movement Keyboard movement axes.
    void navigate(double seconds, glm::vec3 movement);

    /// @brief Apply the transform gizmo.
    /// @details Converts the manipulated world transform back into the selected entity’s parent space.
    /// @param origin Top-left viewport position in screen coordinates.
    /// @param size Viewport width and height in screen units.
    void manipulate(ImVec2 origin, ImVec2 size);

    /// @brief Overlay component markers.
    /// @details Projects editor indicators without adding geometry to the authored world.
    /// @param frame Rendered view used for projection.
    /// @param origin Top-left viewport position in screen coordinates.
    /// @param size Viewport width and height in screen units.
    void markers(const Orion::Frame& frame, ImVec2 origin, ImVec2 size);

    /// @brief Draw the creation palette.
    /// @details Combines the registered mesh library with built-in entity kinds.
    void palette();

    /// @brief Toggle runtime preview.
    /// @details Commits the current gesture before starting and discards runtime state when stopping.
    void play();

    /// @brief Frame the selected entity.
    /// @details Computes bounds in world space to account for off-centre linked meshes.
    void focus();

    /// @brief Create and select an entity.
    /// @details Places the new component relative to the editor camera and commits one gesture.
    /// @param kind Built-in creation label or registered mesh key.
    void create(const std::string& kind);

    /// @brief Clone the selected subtree.
    /// @details Selects the new root and commits the operation when a selection exists.
    void duplicate();

    /// @brief Delete the selected subtree.
    /// @details Clears the selection and commits the removal as a single gesture.
    void erase();

    /// @brief Set the editor selection.
    /// @details Stale identities clear the selection to prevent dereferencing a deleted node.
    /// @param id Draft entity ID or zero to deselect.
    void select(Orion::Id id);

    /// @brief Navigate document history.
    /// @details Revalidates the current selection after restoring a snapshot.
    /// @param redo True for redo, false for undo.
    void history(bool redo);

    /// @brief Access the authoring world.
    /// @details Editor commands always address the document even when a preview exists.
    /// @return Borrowed mutable draft.
    Orion::World& world();
    const Orion::Registry& m_registry; ///< Shared definitions provided by the host.
    Orion::Renderer m_renderer; ///< Viewport and capture renderer.
    Orion::Document m_document; ///< Authored state and undo history.
    Orion::Simulation m_simulation; ///< Disposable Play session.
    Orion::Id m_selected { 0 }; ///< Selected draft entity or zero.
    Orion::View m_view; ///< Authoring camera.
    ImVec2 m_center; ///< Last viewport centre in screen coordinates.
    ImGuizmo::OPERATION m_tool { ImGuizmo::TRANSLATE }; ///< Active transform operation.
    bool m_grid { true }; ///< Show the ground grid.
    bool m_local { false }; ///< Use local gizmo axes.
    bool m_snap { false }; ///< Apply snapping during manipulation.
    bool m_resetLayout { true }; ///< Rebuild the default dock tree on the next layout.
    bool m_singleStep { false }; ///< Consume one paused simulation tick.
    bool m_closed { false }; ///< Host may stop its event loop.
    bool m_confirmDiscard { false }; ///< Awaiting permission to discard unsaved edits.
    bool m_confirmReplace { false }; ///< Awaiting overwrite confirmation.
    Action m_action { Action::None }; ///< Command associated with the active dialog.
    fs::path m_file; ///< Current project destination.
    fs::path m_drop; ///< Pending dropped project path.
    std::string m_path; ///< Editable path text.
    std::string m_status { "Ready" }; ///< Latest operation feedback.
    std::string m_error; ///< Pending error dialog text.
    unsigned m_triangles { 0 }; ///< Triangle count displayed in the viewport.
    std::unique_ptr<ModelChannel> m_channel; ///< Optional standard-I/O control session.
};
}
