package EngineDesign {

    item def Transform {
        doc /* Right handed, +Y up, camera down -Z. Local T * Rz * Ry * Rx * S.
               Angles are in degrees. Scale components are strictly positive. */
        attribute translation : ScalarValues::Real[3];
        attribute rotation : ScalarValues::Real[3];
        attribute scale : ScalarValues::Real[3];
    }
    item def Surface {
        attribute geometry : ScalarValues::String;
        attribute baseColor : ScalarValues::Real[3];
        attribute metallic : ScalarValues::Real;
        attribute roughness : ScalarValues::Real;
    }
    item def Lens { attribute verticalFov : ScalarValues::Real; }
    item def Light { attribute color : ScalarValues::Real[3]; attribute intensity : ScalarValues::Real; }
    item def Parameter { attribute key : ScalarValues::String; attribute value : ScalarValues::Real; }
    item def Behaviour {
        attribute typeName : ScalarValues::String;
        item parameters : Parameter[0..*];
    }
    item def Entity {
        attribute identifier : ScalarValues::Integer;
        attribute label : ScalarValues::String;
        attribute enabled : ScalarValues::Boolean;
        ref item parentEntity : Entity[0..1];
        item localPose : Transform;
        item surface : Surface[0..1];
        item camera : Lens[0..1];
        item lamp : Light[0..1];
        item scripts : Behaviour[0..*];
    }
    item def World { item entities : Entity[0..*]; }
    item def InputSample { attribute movement : ScalarValues::Real[3]; }
    item def Frame {
        doc /* Visible surfaces, model matrices, pick identifiers, lights and view. */
    }
    part def Registry {
        doc /* Capitalised names are not reserved. Registrations precede loading. */
        action registerMesh;
        action registerBehaviour;
        action registerWorldSystem;
    }
    part def Document {
        item authored : World;
        item undoHistory : World[0..64];
        item redoHistory : World[0..64];
        action commitEdit;
        action undoEdit;
        action redoEdit;
    }
    part def ProjectStore {
        action saveProject { in item data : World; }
        action loadProject { out item validated : World; }
    }
    part def Simulation {
        item playingCopy : World[0..1];
        attribute stepsPerSecond : ScalarValues::Integer = 60;
        attribute maxStepsPerFrame : ScalarValues::Integer = 8;
        action advance {
            in item sampled : InputSample;
            action updateSystems;
            action bindAttachments;
            action tickEntities;
            first updateSystems then bindAttachments;
            first bindAttachments then tickEntities;
        }
        state lifecycle {
            entry; then editing;
            state editing;
            transition first editing accept Play then running;
            state running;
            transition first running accept Pause then paused;
            transition first running accept Stop then editing;
            state paused;
            transition first paused accept Play then running;
            transition first paused accept Stop then editing;
        }
    }
    item def Play;
    item def Pause;
    item def Stop;
    part def Renderer {
        action extractFrame { in item data : World; out item renderData : Frame; }
        action draw { in item renderData : Frame; }
        action pick { out attribute identifier : ScalarValues::Integer; }
    }
    part def Host {
        action poll { out item sampled : InputSample; }
        action present;
    }
    item def ToolRequest {
        attribute toolName : ScalarValues::String;
        attribute arguments : ScalarValues::String;
    }
    item def ToolResult {
        attribute success : ScalarValues::Boolean;
        attribute revision : ScalarValues::Integer;
        attribute content : ScalarValues::String;
    }
    part def ModelControl {
        doc /* Opt-in MCP over standard I/O. The client owns inference and the
               host owns all document, preview and graphics state. */
        ref part document : Document;
        ref part session : Simulation;
        ref part renderer : Renderer;
        action edit {
            in item request : ToolRequest;
            action checkRevision;
            action stageChanges;
            action validateCandidate;
            action publishOrDiscard;
            first checkRevision then stageChanges;
            first stageChanges then validateCandidate;
            first validateCandidate then publishOrDiscard;
            out item response : ToolResult;
        }
        action inspectWorld;
        action controlPreview;
        action captureView;
    }
    part def Engine {
        part catalog : Registry;
        part files : ProjectStore;
        part workspace : Document[0..1];
        part runtime : Simulation;
        part graphics : Renderer;
        part desktop : Host;
        part control : ModelControl[0..1];
    }
    part editor : Engine;
    part player : Engine;

    requirement <R01> hierarchy {
        subject system : Engine;
        doc /* An empty world shall support stable nonzero IDs, acyclic local-space
               parenting, inherited visibility, subtree removal and independent duplication. */
    }
    requirement <R02> edits {
        subject system : Engine;
        doc /* A gesture shall create at most one undo record. A new change after
               undo shall clear redo. Retain up to 64 changes and track saved state. */
    }
    requirement <R03> modules {
        subject system : Engine;
        doc /* External C++ modules shall register named meshes and parameterised
               behaviours without editing engine code. Reject duplicate keys. */
    }
    requirement <R04> simulation {
        subject system : Engine;
        doc /* Play shall isolate authoring data, evaluate inputs at 60 Hz with at most
               eight ticks per frame, support pause and single step and discard on stop. */
    }
    requirement <R05> assets {
        subject system : Engine;
        doc /* Import finite OBJ positions and convex faces with valid positive or
               relative indices. Reject malformed geometry before GPU allocation. */
    }
    requirement <R06> persistence {
        subject system : Engine;
        doc /* Versioned project files shall preserve hierarchy, components and mesh
               references. Load into a candidate. Failed validation shall leave the
               active world intact. Publish saves by same-directory rename. */
    }
    requirement <R07> extraction {
        subject system : Engine;
        doc /* Extract visible model matrices, camera, surfaces and point lights
               independently of the graphics API. Supply a fallback view. */
    }
    requirement <R08> raster {
        subject system : Engine;
        doc /* The desktop OpenGL backend shall resize its target, shade triangles,
               depth test and return the nearest visible entity ID or zero at a pixel. */
    }
    requirement <R09> interaction {
        subject system : Engine;
        doc /* Start empty. Support create, select, transform, configure components,
               navigate, undo, save and preview from an interactive desktop editor. */
    }
    requirement <R10> standalone {
        subject system : Engine;
        doc /* A player shall open an authored file and use the same modules,
               fixed-step simulation and renderer without loading editor UI. */
    }

    requirement <R11> worldSystems {
        subject system : Engine;
        doc /* Each play session shall own its system state. World systems may create and
               erase entities before each fixed tick. New behaviours shall run that tick.
               Removed entities shall receive no subsequent updates. */
    }

    requirement <R12> modelProtocol {
        subject system : Engine;
        doc /* Opt-in stdio JSON-RPC shall negotiate MCP, advertise schemas, ignore
               notifications and recover after bad input. Only known tools may execute. */
    }
    requirement <R13> modelEditing {
        subject system : Engine;
        doc /* Inspect the current document and registered components. Stage up to 64
               edits as one undoable transaction. Dry runs, invalid, busy and stale
               requests shall leave authoring data and history unchanged. */
    }
    requirement <R14> modelPreview {
        subject system : Engine;
        doc /* The model may select and frame a view, drive the same preview with bounded
               fixed steps and input, inspect runtime state and stop without altering
               the draft. Edits during preview shall fail. */
    }
    requirement <R15> modelHost {
        subject system : Engine;
        doc /* Serve calls on the host thread. Return a rendered PNG via MCP and
               restrict persistence to an explicit launch project. No model-supplied
               file path, command or executable code shall be accepted as an operation. */
    }
    requirement <R16> clientLaunch {
        subject system : Engine;
        doc /* The optional local launcher shall supply a client with a session-only
               stdio configuration for its sibling editor and at most one .world path.
               It shall not install a global server configuration. */
    }
    satisfy clientLaunch by editor;
    satisfy modelProtocol by editor;
    satisfy modelEditing by editor;
    satisfy modelPreview by editor;
    satisfy modelHost by editor;
    satisfy worldSystems by player;
    satisfy hierarchy by editor;
    satisfy edits by editor;
    satisfy modules by editor;
    satisfy simulation by editor;
    satisfy assets by editor;
    satisfy persistence by editor;
    satisfy extraction by player;
    satisfy raster by player;
    satisfy interaction by editor;
    satisfy standalone by player;

    verification def ModelLaunch { subject sut : Engine; objective { verify clientLaunch; } }
    verification def ModelProtocol { subject sut : Engine; objective { verify modelProtocol; } }
    verification def ModelEditing { subject sut : Engine; objective { verify modelEditing; } }
    verification def ModelPreview { subject sut : Engine; objective { verify modelPreview; } }
    verification def ModelHost { subject sut : Engine; objective { verify modelHost; } }
    verification def WorldSystems { subject sut : Engine; objective { verify worldSystems; } }
    verification def Hierarchy { subject sut : Engine; objective { verify hierarchy; } }
    verification def Edits { subject sut : Engine; objective { verify edits; } }
    verification def Modules { subject sut : Engine; objective { verify modules; } }
    verification def SimulationChecks { subject sut : Engine; objective { verify simulation; } }
    verification def Assets { subject sut : Engine; objective { verify assets; } }
    verification def Persistence { subject sut : Engine; objective { verify persistence; } }
    verification def Extraction { subject sut : Engine; objective { verify extraction; } }
    verification def Raster { subject sut : Engine; objective { verify raster; } }
    verification def Interaction { subject sut : Engine; objective { verify interaction; } }
    verification def Standalone { subject sut : Engine; objective { verify standalone; } }
}
