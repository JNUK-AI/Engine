package OrionDesign {
    private import VanguardNormative::*;
    doc /* Orion engine, host contracts and behavioural verification objectives.
           R68–R87 define optional utility networks in shared simulation and rendering.
           Phase 6 U01–U05 maps to R88–R96. Phase 7 U06–U10 maps to R97–R106.
           Phase 8 U11–U16 maps to R107–R118. Phase 9 U17–U21 maps to R119–R128.
           Phase 10 U22–U26 maps to R129–R138.
           Phase 11 U27–U32 maps to R139–R150.
           Phase 12 U33–U38 maps to R151–R162.
           Phase 13 U39–U43 maps to R163–R172.
           Phase 14 U44–U48 maps to R173–R182.
           Phase 15 U49–U53 maps to R183–R192.
           Phase 16 U54–U58 maps to R193–R202.
           Phase 17 U59–U63 maps to R203–R212.
           Phase 18 U64–U68 maps to R213–R222.
           Phase 19 U69–U73 maps to R223–R232.
           Phase 20 U74–U78 maps to R233–R242.
           Phase 21 U79–U83 maps to R243–R252.
           Phase 22 U84–U88 maps to R253–R262.
           Phase 23 U89–U93 maps to R263–R272.
           Phase 24 U94–U98 and U109–U114 map to R273–R282 and R303–R314.
           Phase 25 U99–U103 and U115–U116 map to R283–R292 and R315–R318.
           Phase 25 uses R311–R312 for regional transfers.
           Phase 26 U104–U108 maps to R293–R302 and uses R313–R314 for regional transfers. Commissioning checks
           do not certify any project or survey. */

    attribute def Unitless :> MeasurementReferences::DimensionOneValue {
        doc /* Dimensionless scalar expressed in units of one. Each use defines
               its own range, so a scale factor can exceed one. */
        attribute :>> mRef = MeasurementReferences::one;
    }

    item def Transform {
        doc /* Right-handed coordinates with +Y up and cameras looking along -Z.
               Each triple follows X, Y, Z order. Translation is in parent-space
               metres, Euler angles in degrees and scale factors strictly positive.
               The local transform composes as T * Rz * Ry * Rx * S. */
        attribute translation : ISQ::LengthValue[3] ordered nonunique {
            attribute :>> mRef = SI::metre;
        }
        attribute rotation : ISQ::AngularMeasureValue[3] ordered nonunique {
            attribute :>> mRef = SI::degree;
        }
        attribute scale : Unitless[3] ordered nonunique;
    }
    item def Surface {
        doc /* A registry key or linked OBJ file supplies the mesh. The material
               uses display-encoded RGB, metallic and roughness values from 0 to 1.
               A registered mesh may supply shared detail maps indexed per triangle
               with repeating texture coordinates at each corner. */
        attribute geometry : ScalarValues::String;
        attribute baseColor : Unitless[3] ordered nonunique;
        attribute metallic : Unitless;
        attribute roughness : Unitless;
    }
    item def Lens {
        doc /* Perspective camera looking along the entity's local -Z axis.
               The vertical field of view ranges from 5 to 150 degrees. */
        attribute verticalFov : ISQ::AngularMeasureValue {
            attribute :>> mRef = SI::degree;
        }
    }
    item def Light {
        doc /* Point source at the entity's transformed origin. Linear RGB weights
               range from 0 to 1. Intensity is a relative brightness multiplier
               applied before inverse-square falloff. */
        attribute color : Unitless[3] ordered nonunique;
        attribute intensity : Unitless;
    }
    item def Parameter {
        doc /* The registered behaviour supplies the key and default value.
               The unit is implicit in the behaviour and key. Spin uses degrees
               per second and Move uses metres per second. Bob uses metres for
               Height and hertz for Frequency. */
        attribute key : ScalarValues::String;
        attribute value : Quantities::ScalarQuantityValue;
    }
    item def Behaviour {
        doc /* An attachment identifies a registered update by name. Each attachment
               gets its own callback state when the simulation binds it. */
        attribute typeName : ScalarValues::String;
        item parameters : Parameter[0..*];
    }
    item def Entity {
        doc /* A stable ID distinguishes entities even when labels repeat. Disabling
               an entity suppresses rendering and behaviour updates for its subtree. */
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
    item def World {
        doc /* Owns an acyclic hierarchy of entities. IDs are unique within this
               world. Each root measures its local pose from the world origin. */
        item entities : Entity[0..*];
    }
    item def InputSample {
        doc /* Movement axes of length at most one. Move uses world axes.
               A first-person controller may interpret X and Z relative to heading.
               Look is angular displacement to the right and up, in that order.
               Fast requests accelerated travel from supporting controllers. */
        attribute movement : Unitless[3] ordered nonunique;
        attribute look : ISQ::AngularMeasureValue[2] ordered nonunique {
            attribute :>> mRef = SI::degree;
        }
        attribute fast : ScalarValues::Boolean;
    }
    item def UtilityPoint {
        doc /* World coordinates of a port or intermediate bend, with Y up. */
        attribute position : ISQ::LengthValue[3] ordered nonunique {
            attribute :>> mRef = SI::metre;
        }
    }
    item def UtilityNode :> UtilityPoint {
        doc /* One store. Initial stock and capacity use integer microlitres.
               An omitted fluid class inherits the service key. */
        attribute identifier : ScalarValues::Integer;
        attribute service : ScalarValues::String;
        attribute fluid : ScalarValues::String[0..1];
        attribute initial : ScalarValues::Integer;
        attribute capacity : ScalarValues::Integer;
    }
    item def UtilityLink {
        doc /* A path references existing nodes by ID. Coincident points do
               not create references. The two endpoints bound the bend list. */
        attribute identifier : ScalarValues::Integer;
        ref item upstream : UtilityNode;
        ref item downstream : UtilityNode;
        item bends : UtilityPoint[0..*] ordered;
        attribute reversible : ScalarValues::Boolean;
    }
    item def UtilityGraph {
        doc /* Validated project topology supplied to a registered system. */
        item nodes : UtilityNode[0..*];
        item links : UtilityLink[0..*];
    }
    item def HydraulicDiagnostics {
        doc /* Immutable R86 readings indexed separately by node, link and outlet.
               The first completed dispatch has step number one. Volumes use
               litres, pressure heads use metres and blocks use UtilityBlockCodes. */
        attribute completedStep : ScalarValues::Integer;
    }
    part def UtilitySession {
        doc /* A registered utility system owns its Play copy of topology and
               stock. Manual systems apply a project batch. Hydraulic systems
               plan an R71 batch and can expose diagnostics after commit. */
        item topology : UtilityGraph;
        action dispatch;
        action snapshot [0..1] { out item readings : HydraulicDiagnostics; }
    }
    item def InspectionLayer {
        doc /* Immutable draws supplied by the host. Each pick key is nonzero
               and distinct from the other keys and visible scene IDs. */
        attribute pickKeys : ScalarValues::Integer[0..*] ordered;
    }
    item def Frame {
        doc /* Snapshot of the view, visible surfaces, model matrices, picking IDs
               and point lights. Shared mesh references keep the geometry alive
               even if the world changes before drawing. */
        item inspection : InspectionLayer[0..1];
    }
    part def Registry {
        doc /* Project modules register meshes, behaviour defaults and callbacks
               before loading a world. Modules may use capitalised names.
               World systems run in registration order. */
        action registerMesh;
        action registerBehaviour;
        action registerWorldSystem;
    }
    part def Document {
        doc /* Owns the editor draft and its history. Committing a changed gesture
               records one undo entry. The last saved snapshot determines dirty state. */
        item authored : World;
        item undoHistory : World[0..64];
        item redoHistory : World[0..64];
        action commitEdit;
        action undoEdit;
        action redoEdit;
    }
    part def ProjectStore {
        doc /* Resolves registered components and linked meshes in a candidate world
               before replacing the live project. Saves replace the destination
               by renaming a temporary file in the same directory. */
        action saveProject { in item data : World; }
        action loadProject { out item validated : World; }
    }
    part def Simulation {
        doc /* Owns the runtime world, clock and callbacks for one Play session.
               The clock runs at 60 Hz with at most eight ticks per real-time
               advance. Each tick runs world systems before binding attachments
               so newly created entities can receive updates in that tick. */
        item playingCopy : World[0..1];
        part utilities : UtilitySession[0..*];
        attribute stepsPerSecond : ISQ::FrequencyValue = 60 [SI::hertz];
        attribute maxStepsPerFrame : MeasurementReferences::CountValue = 8 [MeasurementReferences::one];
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
    item def Play {
        doc /* Start a session from a copy of the authored world or resume the
               existing session from its paused state. Reject Play while running
               to preserve the current session. */
    }
    item def Pause {
        doc /* Suspend automatic ticks while keeping the runtime world available
               for inspection and single stepping. */
    }
    item def Stop {
        doc /* Discard the runtime world and callback state and return to editing
               with the authored world unchanged. */
    }
    part def Renderer {
        doc /* Resolves visible components into a frame and draws colour and entity
               IDs with shared multisample depth. Cache depth independently for
               each directional cascade and point-light face. Blend translucent
               triangles after opaque surfaces. Resolve colour and picking
               together. R85 inspection uses a nearer depth range and shares
               the picking attachment. Picking returns zero for a miss. */
        attribute samplesPerPixel : MeasurementReferences::CountValue = 4 [MeasurementReferences::one];
        action extractFrame { in item data : World; out item renderData : Frame; }
        action draw { in item renderData : Frame; }
        action pick { out attribute identifier : ScalarValues::Integer; }
    }
    part def Host {
        doc /* Owns the desktop window and graphics context, samples movement
               input and presents completed frames by swapping buffers. A camera
               behaviour may request relative mouse input during Play. */
        action poll { out item sampled : InputSample; }
        action present;
    }
    item def ToolRequest {
        doc /* An MCP client selects an advertised tool by name and supplies
               JSON arguments that the editor validates against its schema. */
        attribute toolName : ScalarValues::String;
        attribute arguments : ScalarValues::String;
    }
    item def ToolResult {
        doc /* Reports the tool outcome and the document revision observed in
               this session. Clients can use that revision to guard later edits. */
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
    enum def EvidenceClass {
        doc /* Classification describes support for this individual value. */
        enum surveyedValue;
        enum derivedValue;
        enum inferredValue;
        enum assumedValue;
    }
    item def FieldValue {
        doc /* Exactly one finite scalar, nonempty label or nonempty ordered path.
               A point is a path with one sample. Omit the item for an unknown. */
        attribute numericValue : ScalarValues::Real[0..1];
        attribute labelValue : ScalarValues::String[0..1];
        item geometrySamples : UtilityPoint[0..*] ordered nonunique;
    }
    item def AttributeEvidence {
        doc /* An absent value has no class. Parent keys identify input attributes,
               including estimates, across the full derivation chain.
               Source keys come from observations grouped by asset and field.
               The method string holds either a profile key or a rule name
               and version separated at the final slash. */
        item chosenValue : FieldValue[0..1];
        attribute assetKey : ScalarValues::String;
        attribute fieldKey : ScalarValues::String;
        attribute profileKey : ScalarValues::String[0..1];
        attribute basis : EvidenceClass[0..1];
        derived attribute sourceKeys : ScalarValues::String[0..*];
        attribute parentKeys : ScalarValues::String[0..*];
        attribute ruleName : ScalarValues::String[0..1];
        attribute ruleVersion : ScalarValues::String[0..1];
        attribute units : ScalarValues::String[0..1];
    }
    item def SourceObservation {
        doc /* Original source feature, field and value. Retain each competing source. */
        item originalValue : FieldValue;
        attribute datasetKey : ScalarValues::String;
        attribute featureKey : ScalarValues::String;
        attribute assetKey : ScalarValues::String;
        attribute fieldKey : ScalarValues::String;
        attribute units : ScalarValues::String;
    }
    enum def FieldKind {
        doc /* Representation required for each populated value and observation. */
        enum numberValue;
        enum textValue;
        enum geometryValue;
    }
    item def FieldRule {
        doc /* Each field name has one declaration across all assets. Bounds
               are finite and ordered. Numeric values include both endpoints. */
        attribute fieldKey : ScalarValues::String;
        attribute kind : FieldKind;
        attribute units : ScalarValues::String;
        attribute minimumValue : ScalarValues::Real;
        attribute maximumValue : ScalarValues::Real;
    }
    item def GenerationInput {
        doc /* A dataset name is unique within a manifest. Different datasets
               may have the same SHA-256 digest. */
        attribute datasetKey : ScalarValues::String;
        attribute inputDigest : ScalarValues::String;
    }
    item def GeneratedIdentity {
        doc /* One shared namespace for semantic port and pipe names. */
        attribute assetKey : ScalarValues::String;
        attribute graphId : ScalarValues::Integer;
    }
    item def GenerationPolicy {
        doc /* Project expectations independent of the optional candidate. Bind
               input digests to named datasets and constrain every populated field. */
        attribute expectedSchema : ScalarValues::Integer;
        attribute expectedVersion : ScalarValues::String;
        attribute expectedSeed : ScalarValues::Integer;
        item expectedInputs : GenerationInput[1..*];
        attribute expectedProfile : ScalarValues::String;
        item declaredFields : FieldRule[0..*];
        attribute reservedIds : ScalarValues::Integer[0..*];
    }
    item def GenerationRun {
        doc /* Immutable reproducibility inputs and validation results. */
        item graph : UtilityGraph;
        attribute schemaVersion : ScalarValues::Integer;
        attribute generatorVersion : ScalarValues::String;
        attribute seed : ScalarValues::Integer;
        item inputDigests : GenerationInput[1..*];
        item identities : GeneratedIdentity[0..*];
        attribute profileDigest : ScalarValues::String;
        attribute outputDigest : ScalarValues::String;
        item fields : AttributeEvidence[0..*];
        item observations : SourceObservation[0..*];
        attribute reviewKeys : ScalarValues::String[0..*];
    }
    item def ConsumerLoad {
        doc /* One input row per alias. Rows with the same canonical key repeat the
               full request. An absent access key means disconnected. */
        attribute consumerKey : ScalarValues::String;
        attribute aliasKey : ScalarValues::String;
        attribute accessKey : ScalarValues::String[0..1];
        attribute microlitres : ScalarValues::Integer;
    }
    item def ConsumerInventory {
        doc /* Resolve each input alias and each canonical key to one owner.
               Retain the least supplied alias as each owner's representative.
               Both totals count each owner once in microlitres per cycle. */
        ref item inputRows : ConsumerLoad[0..*];
        ref item representatives : ConsumerLoad[0..*];
        attribute totalVolume : ScalarValues::Integer;
        attribute disconnectedVolume : ScalarValues::Integer;
    }
    item def DemandBand {
        doc /* Inclusive daily quantities in whole microlitres. */
        attribute low : ScalarValues::Integer;
        attribute central : ScalarValues::Integer;
        attribute high : ScalarValues::Integer;
    }
    item def DemandSource {
        doc /* Datum and scope apply to one pinned dataset. Original field and feature
               identities remain on each observation in the retained generation run. */
        attribute datasetKey : ScalarValues::String;
        attribute datum : ScalarValues::String;
        attribute scope : ScalarValues::String;
    }
    item def DemandAlternatives {
        doc /* One entry per inferred field, including an explicitly empty choice set. */
        ref item inferredField : AttributeEvidence;
        attribute choices : ScalarValues::String[0..*];
    }
    item def DemandProfile {
        doc /* A proposed daily estimate is retained even when ineligible. */
        attribute revision : ScalarValues::String;
        attribute category : ScalarValues::String;
        attribute units : ScalarValues::String;
        item volume : DemandBand;
    }
    item def ServiceDemand {
        doc /* A direct measurement takes precedence over an eligible assumed profile.
               Conflicting measurements prevent fallback. Missing and zero differ. */
        attribute consumerKey : ScalarValues::String;
        attribute serviceKey : ScalarValues::String;
        ref item classification : AttributeEvidence[0..1];
        attribute measured : ScalarValues::Integer[0..1];
        item proposedProfile : DemandProfile[0..1];
        item selected : DemandBand[0..1];
    }
    item def DemandTotal {
        doc /* One total per service with at least one known daily quantity. */
        attribute serviceKey : ScalarValues::String;
        item volume : DemandBand;
    }
    item def DemandRegister {
        doc /* Retain all consumer and service keys. Counts partition the central scenario. */
        ref item evidence : GenerationRun;
        item requests : ServiceDemand[0..*];
        item contexts : DemandSource[0..*];
        item alternatives : DemandAlternatives[0..*];
        item totals : DemandTotal[0..*];
        attribute positiveCount : ScalarValues::Integer;
        attribute zeroCount : ScalarValues::Integer;
        attribute unknownCount : ScalarValues::Integer;
    }
    item def LoadWeights {
        doc /* Each weight spans the same positive number of consecutive 60 Hz ticks.
               One tick per weight preserves the original playback convention. */
        attribute ticksPerWeight : ScalarValues::Integer = 1;
        attribute weights : ScalarValues::Integer[1..*] ordered nonunique;
    }
    item def LoadCycle {
        doc /* Disposable playback state with integer remainder in weight units. */
        attribute budget : ScalarValues::Integer;
        ref item curve : LoadWeights;
        attribute slot : ScalarValues::Integer;
        attribute carry : ScalarValues::Integer;
    }
    item def CorridorJunction {
        doc /* Generated junctions require project validation. Position alone never joins paths. */
        attribute junctionKey : ScalarValues::String;
        item locationPoint : UtilityPoint;
        attribute corridorLevel : ScalarValues::Integer;
        attribute generated : ScalarValues::Boolean;
    }
    item def CorridorSegment {
        doc /* A level mismatch or any prohibition removes this edge from traversal. */
        attribute segmentKey : ScalarValues::String;
        attribute endpointKeys : ScalarValues::String[2] ordered;
        attribute corridorLevel : ScalarValues::Integer;
        attribute penaltyMetres : ScalarValues::Real;
        attribute barrier : ScalarValues::Boolean;
        attribute forbiddenFootprint : ScalarValues::Boolean;
        attribute prohibitedCrossing : ScalarValues::Boolean;
    }
    item def RoutePolicy {
        doc /* Project grade cost and inclusive absolute rise over horizontal run. */
        attribute gradeWeight : ScalarValues::Real;
        attribute maximumGrade : ScalarValues::Real;
    }
    item def CatchmentDestination {
        doc /* Capacity in microlitres per cycle. With restricted eligibility,
               only listed canonical consumer keys can use this destination. */
        attribute destinationKey : ScalarValues::String;
        attribute junctionKey : ScalarValues::String;
        attribute capacityVolume : ScalarValues::Integer;
        attribute restrictedEligibility : ScalarValues::Boolean;
        attribute eligibleKeys : ScalarValues::String[0..*];
    }
    item def CorridorPath {
        doc /* A path includes both endpoints. A zero-cost path to the start
               contains one junction and no segments. Cost uses equivalent metres. */
        attribute junctionKeys : ScalarValues::String[1..*] ordered;
        attribute segmentKeys : ScalarValues::String[0..*] ordered;
        attribute costMetres : ScalarValues::Real;
    }
    enum def Unmatched {
        doc /* First failed test in order of access, eligibility, reachability and capacity. */
        enum disconnected;
        enum ineligible;
        enum unreachable;
        enum capacity;
    }
    item def CatchmentDecision {
        doc /* One entry per canonical key. A match has an inferred basis,
               destination and path. An unmatched request has only a reason. */
        attribute consumerKey : ScalarValues::String;
        attribute destinationKey : ScalarValues::String[0..1];
        item selectedPath : CorridorPath[0..1];
        attribute assignmentBasis : EvidenceClass[0..1];
        attribute unmatchedReason : Unmatched[0..1];
    }
    item def DestinationTotal {
        doc /* Assigned microlitres per cycle, including zero for unused sinks. */
        attribute destinationKey : ScalarValues::String;
        attribute assignedVolume : ScalarValues::Integer;
    }
    item def CatchmentReport {
        doc /* A separate partition per service and common cycle. Destination
               totals plus unmatched volume reconcile to the inventory total. */
        item decisions : CatchmentDecision[0..*];
        item assigned : DestinationTotal[0..*];
        attribute totalVolume : ScalarValues::Integer;
        attribute unmatchedVolume : ScalarValues::Integer;
    }
    enum def SupplyKind {
        doc /* Authorisation and availability are independent of origin. */
        enum importedSupply;
        enum abstraction;
    }
    item def SupplyOffer {
        doc /* One optional typed offer per node for one committed tick in microlitres. */
        attribute receiverId : ScalarValues::Integer;
        attribute originKind : SupplyKind;
        attribute fluid : ScalarValues::String;
        attribute offered : ScalarValues::Integer;
        attribute stepLimit : ScalarValues::Integer;
        attribute authorised : ScalarValues::Boolean;
        attribute available : ScalarValues::Boolean;
    }
    item def SupplyAdmissionRecord {
        doc /* Combine the submitted offer with the input grant for the same tick
               and receiver. The result retains the origin and grant. Rejected
               microlitres remain external and are never diverted. */
        ref item declaration : SupplyOffer;
        attribute accepted : ScalarValues::Integer;
        attribute rejected : ScalarValues::Integer;
    }
    item def SupplyRoute {
        doc /* Project-declared whole route loss in metres from a source node. */
        attribute sourceId : ScalarValues::Integer;
        attribute lossMetres : ScalarValues::Real;
    }
    item def PressureSite {
        doc /* Service limits and optional elevation in metres on the source datum. */
        attribute consumerId : ScalarValues::Integer;
        attribute elevationMetres : ScalarValues::Real[0..1];
        attribute minimumHead : ScalarValues::Real;
        attribute maximumHead : ScalarValues::Real;
        item alternatives : SupplyRoute[0..*];
    }
    enum def PressureBand {
        doc /* Missing elevation and isolation have no calculated head. */
        enum unknownElevation;
        enum isolated;
        enum belowBand;
        enum withinBand;
        enum aboveBand;
    }
    item def DistrictReading {
        doc /* Selected route and pressure head in metres for a single consumer. */
        attribute consumerId : ScalarValues::Integer;
        attribute band : PressureBand;
        attribute residualHead : ScalarValues::Real[0..1];
        item selectedRoute : SupplyRoute[0..1];
        attribute minimumHead : ScalarValues::Real;
        attribute maximumHead : ScalarValues::Real;
    }
    item def StorageSeries {
        doc /* Matching nonempty series of whole microlitres at a common interval. */
        attribute withdrawals : ScalarValues::Integer[1..*] ordered nonunique;
        attribute refills : ScalarValues::Integer[1..*] ordered nonunique;
        attribute reserveVolume : ScalarValues::Integer;
    }
    item def StorageDesign {
        doc /* Whole microlitres including reserve. No repeated size for net shortage. */
        attribute intervalCapacity : ScalarValues::Integer;
        attribute repeatedCapacity : ScalarValues::Integer[0..1];
    }
    item def PipeOption {
        doc /* Internal diameter in metres, rating in litres per second and
               linear resistance in metres per litre per second for the entire run. */
        attribute diameterMetres : ScalarValues::Real;
        attribute resistance : ScalarValues::Real;
        attribute ratedFlow : ScalarValues::Real;
        attribute permitted : ScalarValues::Boolean;
    }
    item def BoreLimits {
        doc /* Inclusive design bounds in litres per second, metres per second
               and metres of whole-pipe head loss respectively. */
        attribute designFlow : ScalarValues::Real;
        attribute maximumVelocity : ScalarValues::Real;
        attribute maximumLoss : ScalarValues::Real;
    }
    item def BoreStudy {
        doc /* Distinct catalogue diameters compete only when there is no fixed
               observation. Its supplied resistance and rating remain independent
               of the evidence for the measured diameter. */
        item limits : BoreLimits;
        item options : PipeOption[0..*];
        item observedOption : PipeOption[0..1];
    }
    item def BoreDesign {
        doc /* A retained observation or calculated choice. No option means exhaustion. */
        item selectedOption : PipeOption[0..1];
        attribute diameterBasis : EvidenceClass[0..1];
        attribute adequate : ScalarValues::Boolean;
        attribute velocity : ScalarValues::Real[0..1];
        attribute lossMetres : ScalarValues::Real[0..1];
    }
    item def BoostStudy {
        doc /* The project supplies the proposed upstream-to-downstream link and
               readings for all branches sharing that site. Nonnegative gain
               bounds in metres apply only when a booster is required. */
        item candidateLink : UtilityLink;
        ref item downstreamReadings : DistrictReading[1..*];
        attribute minimumGainMetres : ScalarValues::Real;
        attribute maximumGainMetres : ScalarValues::Real;
    }
    item def BoostDesign {
        doc /* Only an inferred directed proposal has a link and positive gain.
               With no link, feasible means passive service suffices and infeasible
               means the pressure constraints remain unresolved. */
        attribute feasible : ScalarValues::Boolean;
        item proposedLink : UtilityLink[0..1];
        attribute gainMetres : ScalarValues::Real[0..1];
        attribute linkBasis : EvidenceClass[0..1];
    }
    item def OutageImpact {
        doc /* Newly disconnected marked consumers for one independent closure. */
        attribute linkId : ScalarValues::Integer;
        attribute affectedIds : ScalarValues::Integer[0..*];
    }
    item def IsolationReport {
        doc /* Initial isolation is separate from the effect of any link outage. */
        attribute initialIsolation : ScalarValues::Integer[0..*];
        item outages : OutageImpact[0..*];
    }
    item def InvertSample {
        doc /* Ground XYZ in metres, with optional measured invert and local bounds. */
        item terrainPoint : UtilityPoint;
        attribute observedInvert : ScalarValues::Real[0..1];
        attribute minimumInvert : ScalarValues::Real[0..1];
        attribute maximumInvert : ScalarValues::Real[0..1];
    }
    item def GravityDesign {
        doc /* Ordered samples, constant bore, crown cover in metres and fall per
               horizontal metre. A conflict identifies a zero-based sample or span. */
        item samples : InvertSample[2..*] ordered;
        attribute diameterMetres : ScalarValues::Real;
        attribute minimumCover : ScalarValues::Real;
        attribute maximumCover : ScalarValues::Real;
        attribute minimumGrade : ScalarValues::Real;
        attribute invertLevels : ScalarValues::Real[0..*] ordered nonunique;
        attribute bases : EvidenceClass[0..*] ordered nonunique;
        item centreline : UtilityPoint[0..*] ordered nonunique;
        attribute failedSample : ScalarValues::Integer[0..1];
        attribute failedSpan : ScalarValues::Integer[0..1];
    }
    item def CollectorService {
        doc /* A canonical service has one design load. Omit access for disconnected sites. */
        attribute serviceKey : ScalarValues::String;
        attribute accessKey : ScalarValues::String[0..1];
        attribute litresPerSecond : ScalarValues::Real;
    }
    item def CollectorReach {
        doc /* Directed design rates in litres per second. Peak precedes all
               capacity limits. Excess is local to this link. */
        attribute linkKey : ScalarValues::String;
        attribute upstreamKey : ScalarValues::String;
        attribute downstreamKey : ScalarValues::String;
        attribute capacityRate : ScalarValues::Real;
        attribute peakRate : ScalarValues::Real;
        attribute acceptedRate : ScalarValues::Real;
        attribute excessRate : ScalarValues::Real;
    }
    item def CollectorReceipt {
        doc /* Admitted design litres per second at one declared destination. */
        attribute worksKey : ScalarValues::String;
        attribute receivedRate : ScalarValues::Real;
    }
    item def CollectorStudy {
        doc /* Declared works are terminal keys. Unmatched includes overloaded
               and disconnected flows, each accounted once. */
        item services : CollectorService[0..*];
        item reaches : CollectorReach[0..*];
        item receipts : CollectorReceipt[0..*];
        attribute disconnectedRate : ScalarValues::Real;
        attribute totalRate : ScalarValues::Real;
        attribute unmatchedRate : ScalarValues::Real;
    }
    item def SewerClasses {
        doc /* Distinct effective fluid keys supplied by the project. */
        attribute foulKey : ScalarValues::String;
        attribute combinedKey : ScalarValues::String;
        attribute surfaceKey : ScalarValues::String;
    }
    item def RisingMain {
        doc /* Optional pumped profile on a directed pipe. Opening volumes
               use whole microlitres. Gains and pressure rating use metres. */
        ref item pipe : UtilityLink;
        item classes : SewerClasses;
        attribute stopVolume : ScalarValues::Integer;
        attribute startVolume : ScalarValues::Integer;
        attribute designFlow : ScalarValues::Real;
        attribute maximumGain : ScalarValues::Real;
        attribute running : ScalarValues::Boolean;
    }
    item def SewerWall {
        doc /* Outside diameter determines clearance independently of invert fitting. */
        attribute linkId : ScalarValues::Integer;
        attribute outsideDiameter : ScalarValues::Real;
    }
    item def ClearanceConflict {
        doc /* A pair of pipe IDs and corresponding zero-based span indices.
               Negative wall clearance means overlap. */
        attribute linkIds : ScalarValues::Integer[2] ordered;
        attribute spanIndices : ScalarValues::Integer[2] ordered nonunique;
        attribute gapMetres : ScalarValues::Real;
    }
    item def ClearanceStudy {
        doc /* Project wall gap in metres for the supplied sewer-only graph. */
        ref item networkGraph : UtilityGraph;
        item classes : SewerClasses;
        item walls : SewerWall[0..*];
        attribute minimumGap : ScalarValues::Real;
        item conflicts : ClearanceConflict[0..*];
    }
    item def DrainageCell {
        doc /* Stable contributing cell. Only declared edges permit passage. */
        attribute cellId : ScalarValues::Integer;
        attribute elevationMetres : ScalarValues::Real;
        attribute areaSquareMillimetres : ScalarValues::Integer;
        attribute infiltrationBasisPoints : ScalarValues::Integer;
        attribute retentionBasisPoints : ScalarValues::Integer;
        attribute terminalKind : ScalarValues::String;
        attribute destinationId : ScalarValues::Integer[0..1];
        attribute returnLimit : ScalarValues::Integer;
    }
    item def FloodStock {
        doc /* Mobile microlitres stay segregated by class across tile changes. */
        ref item cell : DrainageCell;
        attribute fluidKey : ScalarValues::String;
        attribute mobileVolume : ScalarValues::Integer;
    }
    item def RunoffBalance {
        doc /* Source-local storage and exact fractional remainders. */
        ref item contributingCell : DrainageCell;
        attribute heldVolume : ScalarValues::Integer;
        attribute depthMillionths : ScalarValues::Integer;
        attribute infiltrationTenThousandths : ScalarValues::Integer;
        attribute retentionTenThousandths : ScalarValues::Integer;
    }
    item def FloodField {
        doc /* Active cells are a window on persistent session state. */
        item cells : DrainageCell[0..*];
        item runoffBalances : RunoffBalance[0..*];
        item stocks : FloodStock[0..*];
        attribute activeIds : ScalarValues::Integer[0..*];
    }
    item def SurfaceReturn {
        doc /* Explicit one-way transfer after inlet allocation. */
        ref item sourceNode : UtilityNode;
        ref item receiverCell : DrainageCell;
        attribute fluidKey : ScalarValues::String;
        attribute requestedVolume : ScalarValues::Integer;
        attribute acceptedVolume : ScalarValues::Integer;
    }
    item def DutyCycle {
        doc /* Repeating permission sampled at the opening successful tick count. */
        attribute deviceId : ScalarValues::Integer;
        attribute slots : ScalarValues::Boolean[1..*] ordered nonunique;
    }
    item def ReturnQueue {
        doc /* Delivery-specific one-tick queue. Fractional carry is in ten-thousandths. */
        ref item deliveryNode : UtilityNode;
        ref item returnNode : UtilityNode;
        attribute returnClass : ScalarValues::String;
        attribute basisPoints : ScalarValues::Integer;
        attribute pendingVolume : ScalarValues::Integer;
        attribute offeredVolume : ScalarValues::Integer;
        attribute acceptedVolume : ScalarValues::Integer;
        attribute fractionCarry : ScalarValues::Integer;
    }
    item def ReceivingBudget {
        doc /* One limit shared by ordinary and overflow outlets per tick. */
        attribute boundaryId : ScalarValues::Integer;
        attribute outletIds : ScalarValues::Integer[0..*];
        attribute volumeLimit : ScalarValues::Integer;
    }
    item def OperationLedger {
        doc /* Opening and closing stocks include stores, floodwater and pending returns. */
        attribute openingVolume : ScalarValues::Integer;
        attribute closingVolume : ScalarValues::Integer;
        attribute importedVolume : ScalarValues::Integer;
        attribute rainfallVolume : ScalarValues::Integer;
        attribute capturedExternalVolume : ScalarValues::Integer;
        attribute consumedVolume : ScalarValues::Integer;
        attribute disconnectedVolume : ScalarValues::Integer;
        attribute leakedVolume : ScalarValues::Integer;
        attribute infiltratedVolume : ScalarValues::Integer;
        attribute exportedVolume : ScalarValues::Integer;
        attribute releasedVolume : ScalarValues::Integer;
        attribute rejectedReturnVolume : ScalarValues::Integer;
    }
    item def BoundaryReceipt {
        doc /* Sum of actual outlet releases for one boundary and fluid this tick. */
        attribute boundaryId : ScalarValues::Integer;
        attribute fluidKey : ScalarValues::String;
        attribute releasedVolume : ScalarValues::Integer;
    }
    item def TreatmentStage {
        doc /* A directed hydraulic conversion between distinct stores. The feed and
               product keys match the effective classes at the respective ports.
               Commissioning checks the recipe and repeating duty by stage ID. */
        attribute stageId : ScalarValues::Integer;
        ref item feedStore : UtilityNode;
        ref item productStore : UtilityNode;
        attribute feedClass : ScalarValues::String;
        attribute productClass : ScalarValues::String;
        attribute ratedLitresPerSecond : ScalarValues::Real;
        attribute manualEnabled : ScalarValues::Boolean;
        attribute powerId : ScalarValues::Integer[0..1];
    }
    item def DischargeOutlet {
        doc /* Ordinary outlets draw from opening stock. Overflow outlets divert eligible
               excess inflow. Each outlet ID belongs to one receiving budget. */
        attribute outletId : ScalarValues::Integer;
        ref item sourceNode : UtilityNode;
        attribute fluidClass : ScalarValues::String;
        attribute ratedLitresPerSecond : ScalarValues::Real;
        attribute overflowRoute : ScalarValues::Boolean;
        attribute manualEnabled : ScalarValues::Boolean;
        attribute powerId : ScalarValues::Integer[0..1];
    }
    item def WorksRecipe {
        doc /* Explicit operating policy for a stage, independent of mapped features. */
        attribute stageId : ScalarValues::Integer;
        attribute feedClass : ScalarValues::String;
        attribute productClass : ScalarValues::String;
        attribute enabled : ScalarValues::Boolean;
    }
    item def DisconnectedService {
        doc /* Declared return share without a connected receiving port. */
        attribute nodeId : ScalarValues::Integer;
        attribute basisPoints : ScalarValues::Integer;
    }
    item def WorksPolicy {
        doc /* An absent policy preserves manual operation. A present policy requires
               matching recipes and duties and permits only listed simulated outlets. */
        item recipes : WorksRecipe[0..*];
        item disconnected : DisconnectedService[0..*];
        attribute authorisedOutletIds : ScalarValues::Integer[0..*];
    }
    item def StageSettlement {
        doc /* Snapshots of shared stores in microlitres. Only processed volume is a stage flux. */
        attribute stageId : ScalarValues::Integer;
        attribute openingFeed : ScalarValues::Integer;
        attribute closingFeed : ScalarValues::Integer;
        attribute openingProduct : ScalarValues::Integer;
        attribute closingProduct : ScalarValues::Integer;
        attribute processed : ScalarValues::Integer;
        attribute onDuty : ScalarValues::Boolean;
        attribute powered : ScalarValues::Boolean;
        attribute manualEnabled : ScalarValues::Boolean;
        attribute recipeEnabled : ScalarValues::Boolean;
    }
    item def ServiceSettlement {
        doc /* Delivery and previous queue settlement in whole microlitres by node.
               The carry is in ten-thousandths of one microlitre, from zero to 9999. */
        attribute nodeId : ScalarValues::Integer;
        attribute delivered : ScalarValues::Integer;
        attribute consumed : ScalarValues::Integer;
        attribute disconnected : ScalarValues::Integer;
        attribute queued : ScalarValues::Integer;
        attribute offered : ScalarValues::Integer;
        attribute accepted : ScalarValues::Integer;
        attribute rejected : ScalarValues::Integer;
        attribute fractionCarry : ScalarValues::Integer;
    }
    item def ReleaseSettlement {
        doc /* A simulated ordinary release or overflow. Permission conveys no legal authority. */
        attribute outletId : ScalarValues::Integer;
        attribute boundaryId : ScalarValues::Integer;
        attribute fluidClass : ScalarValues::String;
        attribute overflowRoute : ScalarValues::Boolean;
        attribute authorised : ScalarValues::Boolean;
        attribute volume : ScalarValues::Integer;
    }
    item def WorksReport {
        doc /* Latest committed tick. Remaining limits are per boundary in microlitres. */
        item stages : StageSettlement[0..*];
        item services : ServiceSettlement[0..*];
        item releases : ReleaseSettlement[0..*];
        item remainingLimits : CollectionAmount[0..*];
    }
    item def WaterOperation {
        doc /* Disposable session, advancing only after reconciliation. */
        attribute successfulTicks : ScalarValues::Integer;
        attribute periodTicks : ScalarValues::Integer;
        item sourceDuties : DutyCycle[0..*];
        item treatmentStages : TreatmentStage[0..*];
        item dischargeOutlets : DischargeOutlet[0..*];
        item stageDuties : DutyCycle[0..*];
        item works : WorksPolicy[0..1];
        item settlements : WorksReport[0..1];
        item pumpDuties : DutyCycle[0..*];
        item queues : ReturnQueue[0..*];
        item boundaries : ReceivingBudget[0..*];
        item receipts : BoundaryReceipt[0..*];
        item surfaceField : FloodField[0..1];
        item tickLedger : OperationLedger;
        item periodLedger : OperationLedger;
        item sessionLedger : OperationLedger;
    }
    item def BalanceProfile {
        doc /* Unlisted nodes prescribe heads. Each free junction has a signed storage target. */
        attribute freeNodes : ScalarValues::Integer[1..*] ordered;
        attribute storageChanges : ScalarValues::Integer[1..*] ordered nonunique;
        attribute headToleranceMetres : ScalarValues::Real;
        attribute volumeToleranceMicrolitres : ScalarValues::Real;
        attribute iterationLimit : ScalarValues::Integer;
    }
    item def BalanceReport {
        doc /* Residuals are keyed separately by junction and link. */
        attribute outcome : ScalarValues::String;
        attribute trials : ScalarValues::Integer;
        attribute affectedNodes : ScalarValues::Integer[0..*];
        attribute affectedLinks : ScalarValues::Integer[0..*];
        attribute volumeResiduals : ScalarValues::Real[0..*] nonunique;
        attribute headResiduals : ScalarValues::Real[0..*] nonunique;
    }
    item def ScenarioReport {
        doc /* Inclusive limits with separate failed and unmeasured checks. */
        attribute scenarioName : ScalarValues::String;
        attribute siteIds : ScalarValues::Integer[0..*];
        attribute unreachableIds : ScalarValues::Integer[0..*];
        attribute unservedVolume : ScalarValues::Integer;
        attribute lowPressure : ScalarValues::Real[0..1];
        attribute highPressure : ScalarValues::Real[0..1];
        attribute outcome : ScalarValues::String;
    }
    item def WorkloadReport {
        doc /* Elapsed nanoseconds and Linux process peak resident bytes. */
        attribute workloadVersion : ScalarValues::String;
        attribute hardwareName : ScalarValues::String;
        attribute generationTime : ScalarValues::Integer[0..1];
        attribute peakBytes : ScalarValues::Integer[0..1];
        attribute stepTimes : ScalarValues::Integer[0..*] ordered nonunique;
    }
    item def FieldInspection {
        doc /* Immutable source evidence and optional session reading remain distinct. */
        ref item run : GenerationRun;
        attribute pickId : ScalarValues::Integer;
        attribute assetKey : ScalarValues::String;
        attribute fieldName : ScalarValues::String;
        attribute reviewRequired : ScalarValues::Boolean;
        attribute sessionKey : ScalarValues::String[0..1];
        attribute completedTick : ScalarValues::Integer[0..1];
        attribute signedLitres : ScalarValues::Real[0..1];
    }
    item def StudyInput {
        doc /* One pinned input and the identities of its direct dependencies. */
        attribute studyKey : ScalarValues::String;
        attribute schemaVersion : ScalarValues::String;
        attribute contentDigest : ScalarValues::String;
        attribute parentDigests : ScalarValues::String[0..*];
        attribute coordinateFrame : ScalarValues::String;
        attribute units : ScalarValues::String;
        attribute surveySource : ScalarValues::Boolean;
        attribute privateInput : ScalarValues::Boolean;
    }
    item def AssetBinding {
        doc /* Multiple assets can reference one survey observation.
               Field lineage remains in the generation run. */
        attribute serviceKey : ScalarValues::String;
        attribute semanticKey : ScalarValues::String;
        attribute targetKind : ScalarValues::String;
        attribute targetId : ScalarValues::Integer;
        attribute ownerStudy : ScalarValues::String;
    }
    item def AssemblyPort {
        doc /* Named interface on a generation node. An empty fluid declaration
               inherits the service. At least one direction must be enabled. */
        attribute portKey : ScalarValues::String;
        attribute serviceKey : ScalarValues::String;
        attribute fluidClass : ScalarValues::String[0..1];
        attribute inlet : ScalarValues::Boolean;
        attribute outlet : ScalarValues::Boolean;
    }
    item def AssemblyTotals {
        doc /* One subtotal per service and disposition. The request count includes
               known zero and unknown volumes. Only known amounts contribute to the sum. */
        attribute serviceKey : ScalarValues::String;
        attribute disposition : ScalarValues::String;
        attribute requestCount : ScalarValues::Integer;
        attribute unknownCount : ScalarValues::Integer;
        attribute knownMicrolitres : ScalarValues::Integer;
    }
    item def AssemblyDecision {
        doc /* One service outcome with optional known volume per common interval.
               Commissioned requests have a port. Unresolved and excluded requests
               have a reason. No outcome establishes measured delivery. */
        attribute consumerKey : ScalarValues::String;
        attribute serviceKey : ScalarValues::String;
        attribute requestedMicrolitres : ScalarValues::Integer[0..1];
        attribute disposition : ScalarValues::String;
        attribute reason : ScalarValues::String[0..1];
        attribute portKey : ScalarValues::String[0..1];
    }
    item def AssemblyJoin {
        doc /* Explicit transport or conversion between two distinct ports. */
        attribute joinKey : ScalarValues::String;
        attribute feedPort : ScalarValues::String;
        attribute productPort : ScalarValues::String;
        attribute reversible : ScalarValues::Boolean;
        attribute conversionRecipe : ScalarValues::String[0..1];
    }
    item def OperatingCandidate {
        doc /* Staged topology only. No device starts operating by assembly alone.
               Study units specify the common request interval independently of the
               simulation clock. Any restricted ancestor marks this candidate private. */
        attribute privateInput : ScalarValues::Boolean;
        item ports : AssemblyPort[0..*];
        item totals : AssemblyTotals[0..*];
        item decisions : AssemblyDecision[0..*];
        item interfaces : AssemblyJoin[0..*];
        item inputs : StudyInput[1..*];
        item bindings : AssetBinding[0..*];
        ref item evidence : GenerationRun;
        attribute policyVersion : ScalarValues::String;
        attribute bundleDigest : ScalarValues::String;
    }
    item def MainSizing {
        doc /* One physical edge with a compatible pressure zone and service.
               Loads are whole microlitres per common slot. */
        attribute edgeKey : ScalarValues::String;
        attribute serviceKey : ScalarValues::String;
        attribute zone : ScalarValues::String;
        attribute consumers : ScalarValues::String[1..*];
        attribute volumes : ScalarValues::Integer[1..*] ordered nonunique;
        attribute peakLitresPerSecond : ScalarValues::Real;
        item bore : BoreDesign;
    }
    item def ReserveDemand {
        doc /* Nonnegative microlitres for one slot. The protected reserve may
               vary across a cycle. */
        attribute demand : ScalarValues::Integer;
        attribute refill : ScalarValues::Integer;
        attribute reserve : ScalarValues::Integer;
    }
    item def ReserveSlot {
        doc /* Ordered store ledger in microlitres. Refill cannot serve this slot. */
        attribute opening : ScalarValues::Integer;
        attribute admitted : ScalarValues::Integer;
        attribute delivered : ScalarValues::Integer;
        attribute shortfall : ScalarValues::Integer;
        attribute closing : ScalarValues::Integer;
        attribute reserveMet : ScalarValues::Boolean;
    }
    item def DistributionOutage {
        doc /* Temporary overrides for a single replay. Empty sets select baseline controls. */
        attribute closedLinkIds : ScalarValues::Integer[0..*];
        attribute disabledSourceIds : ScalarValues::Integer[0..*];
        attribute unavailablePumpLinkIds : ScalarValues::Integer[0..*];
    }
    item def DistributionVolume {
        doc /* One indexed amount in microlitres. The containing collection determines
               whether the key identifies a port, treatment stage or link. */
        attribute assetId : ScalarValues::Integer;
        attribute microlitres : ScalarValues::Integer;
    }
    item def DistributionFailure {
        doc /* Each node in a failed component retains its solver status. */
        attribute portId : ScalarValues::Integer;
        attribute solveStatus : ScalarValues::String;
    }
    item def DistributionReading {
        doc /* One consumer in a distribution trial. Unsolved measurements and
               unquantified demand remain absent. */
        attribute portId : ScalarValues::Integer;
        attribute reachable : ScalarValues::Boolean;
        attribute pressureMetres : ScalarValues::Real[0..1];
        attribute requestedMicrolitres : ScalarValues::Integer[0..1];
        attribute deliveredMicrolitres : ScalarValues::Integer[0..1];
        attribute shortfallMicrolitres : ScalarValues::Integer[0..1];
        attribute pressureBand : PressureBand[0..1];
    }
    item def DistributionTrial {
        doc /* Final tick of one independent trial. Retain directed reachability for
               failed components. Solved nodes report closing balances and consumers
               report their pressure band independently of source connectivity. */
        item readings : DistributionReading[0..*];
        item failures : DistributionFailure[0..*];
        item admissions : SupplyAdmissionRecord[0..*];
        item treatedByStage : DistributionVolume[0..*];
        item spareByLink : DistributionVolume[0..*];
        item closingStockByPort : DistributionVolume[0..*];
        attribute disconnected : ScalarValues::Integer[0..*];
        attribute partial : ScalarValues::Integer[0..*];
        attribute unserved : ScalarValues::Integer[0..*];
    }
    item def CollectorArc {
        doc /* Directed alternative with a finite nonnegative cost in common project units. */
        attribute linkId : ScalarValues::Integer;
        attribute upstreamId : ScalarValues::Integer;
        attribute downstreamId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute cost : ScalarValues::Real;
        attribute permitted : ScalarValues::Boolean;
    }
    item def CollectorTerminal {
        doc /* One admitted receiver with a single accepted fluid class. */
        attribute junctionId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
    }
    item def CollectorMap {
        doc /* Alternatives and receiving permissions supplied independently of slot limits. */
        item classes : SewerClasses;
        item arcs : CollectorArc[0..*];
        item terminals : CollectorTerminal[0..*];
    }
    item def CollectorExtension {
        doc /* Search context and result for one sanitary branch. Complete paths include a
               terminal and cost. Exhausted and unreachable searches return no path. */
        ref item networkMap : CollectorMap;
        attribute excludedUpstreamIds : ScalarValues::Integer[0..*];
        attribute settlementLimit : ScalarValues::Integer;
        attribute startId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute pathIds : ScalarValues::Integer[0..*] ordered;
        attribute terminalId : ScalarValues::Integer[0..1];
        attribute totalCost : ScalarValues::Real[0..1];
        attribute outcome : ScalarValues::String;
        attribute settled : ScalarValues::Integer;
    }
    item def GravityReach {
        doc /* One directed design reach. An absent bore prevents fitting. An absent
               outside diameter leaves clearance unresolved. All dimensions use metres. */
        attribute linkId : ScalarValues::Integer;
        attribute upstreamId : ScalarValues::Integer;
        attribute downstreamId : ScalarValues::Integer;
        item samples : InvertSample[2..*] ordered;
        attribute boreMetres : ScalarValues::Real[0..1];
        attribute outsideMetres : ScalarValues::Real[0..1];
    }
    item def WallTrace {
        doc /* Independent neighbouring wall. An empty centreline indicates unknown depth
               or location. A known trace contains at least two points. */
        attribute linkId : ScalarValues::Integer;
        item centreline : UtilityPoint[0..*] ordered nonunique;
        attribute outsideMetres : ScalarValues::Real[0..1];
    }
    item def GravityReview {
        doc /* Ordered gravity reaches with independent evidence and wall observations.
               Unknown clearances and known conflicts both prevent acceptance. */
        item chain : GravityReach[1..*] ordered;
        item nearby : WallTrace[0..*];
        attribute minimumBoreMetres : ScalarValues::Real;
        attribute minimumGapMetres : ScalarValues::Real;
        item profiles : GravityDesign[0..*] ordered;
        attribute jointConflicts : ScalarValues::Integer[0..*];
        attribute undersized : ScalarValues::Integer[0..*];
        attribute unknownClearance : ScalarValues::Integer[0..*];
        item crossings : ClearanceConflict[0..*];
        attribute accepted : ScalarValues::Boolean;
    }
    item def TransferStation {
        doc /* Exclusive directed first reach. Receiving elevation supplies the free
               outlet head. The rising main carries level thresholds and design flow. */
        item outletPosition : UtilityPoint;
        item lift : RisingMain;
        attribute eligibleSite : ScalarValues::Boolean;
        attribute admittedReceiver : ScalarValues::Boolean;
        attribute installedGainMetres : ScalarValues::Real;
        attribute powerId : ScalarValues::Integer;
    }
    item def CollectionOrigin {
        doc /* The allocation key identifies the origin independently of its starting
               junction. Gravity offers all opening stock when no lift is present. */
        attribute originId : ScalarValues::Integer;
        item store : UtilityNode;
        attribute pathIds : ScalarValues::Integer[0..*] ordered;
        item station : TransferStation[0..1];
        attribute reliefId : ScalarValues::Integer[0..1];
    }
    item def CollectionVolume {
        doc /* Typed incoming volume by origin or shared ceiling by surcharge device. */
        attribute assetId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute microlitres : ScalarValues::Integer;
    }
    item def CollectionPlan {
        doc /* Initial stores, complete paths and explicit compatible surcharge devices. */
        item networkMap : CollectorMap;
        item origins : CollectionOrigin[0..*];
        item outlets : CollectionVolume[0..*];
    }
    item def CollectionBalance {
        doc /* One origin and class per slot. Blocked and excess stock remain pending.
               Surcharge and rejected arrivals are separate from terminal receipts. */
        attribute originId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute terminalId : ScalarValues::Integer;
        attribute opening : ScalarValues::Integer;
        attribute admitted : ScalarValues::Integer;
        attribute blocked : ScalarValues::Integer;
        attribute excess : ScalarValues::Integer;
        attribute incoming : ScalarValues::Integer;
        attribute surcharged : ScalarValues::Integer;
        attribute rejected : ScalarValues::Integer;
        attribute closing : ScalarValues::Integer;
        attribute levelCall : ScalarValues::Boolean[0..1];
    }
    item def CollectionAmount {
        doc /* A named device, link or terminal and its volume for the reported period. */
        attribute assetId : ScalarValues::Integer;
        attribute microlitres : ScalarValues::Integer;
    }
    item def CollectionInput {
        doc /* Current 60 Hz limits and controls. Every used link and terminal requires
               a limit even when closed. Absent power signals are off. */
        item linkLimits : CollectionAmount[0..*];
        item terminalLimits : CollectionAmount[0..*];
        item arrivals : CollectionVolume[0..*];
        attribute poweredIds : ScalarValues::Integer[0..*];
        attribute offDutyOrigins : ScalarValues::Integer[0..*];
        item outletRoom : CollectionAmount[0..*];
    }
    item def CollectionSlot {
        doc /* Shared limits reset each slot. Volumes are whole microlitres. */
        item balances : CollectionBalance[0..*];
        item remainingLinks : CollectionAmount[0..*];
        item remainingTerminals : CollectionAmount[0..*];
        item received : CollectionAmount[0..*];
        item surcharge : CollectionAmount[0..*];
        attribute completedTick : ScalarValues::Integer;
    }
    item def StormPatch {
        doc /* A horizontal footprint can have several levels. Exposure is derived from the
               highest elevation across all layers and remains fixed when tiles unload. */
        item terrain : DrainageCell;
        attribute footprintId : ScalarValues::Integer;
        attribute levelId : ScalarValues::Integer;
        attribute exposed : ScalarValues::Boolean;
    }
    item def StormEdge {
        doc /* Declared neighbour pair subject to barriers and level separation. */
        attribute firstId : ScalarValues::Integer;
        attribute secondId : ScalarValues::Integer;
        attribute blocked : ScalarValues::Boolean;
    }
    item def StormInlet {
        doc /* Asset evidence is independent of explicit permission and rating. */
        attribute deviceId : ScalarValues::Integer;
        attribute cellId : ScalarValues::Integer;
        attribute portId : ScalarValues::Integer;
        attribute basis : EvidenceClass;
        attribute commissioned : ScalarValues::Boolean;
        attribute ratingMicrolitres : ScalarValues::Integer;
    }
    item def StormReturn {
        doc /* Stable return device. The source port determines fluid class. */
        attribute deviceId : ScalarValues::Integer;
        attribute portId : ScalarValues::Integer;
        attribute cellId : ScalarValues::Integer;
    }
    item def StormPlan {
        doc /* One catchment with explicitly permitted exits and typed receiving stores. */
        item patches : StormPatch[1..*];
        item edges : StormEdge[0..*];
        attribute exitIds : ScalarValues::Integer[0..*];
        item classes : SewerClasses;
        item ports : UtilityNode[0..*];
        item devices : StormInlet[0..*];
        item returnRoutes : StormReturn[0..*];
    }
    item def StormDepth {
        doc /* Exactly one source per mounted exposed patch, including dry intervals. */
        attribute patchId : ScalarValues::Integer;
        attribute liveNanometres : ScalarValues::Integer[0..1];
        attribute scenarioNanometres : ScalarValues::Integer[0..1];
    }
    item def StormInput {
        doc /* Tick controls and requested surcharge by device in microlitres. */
        item depths : StormDepth[0..*];
        attribute closedIds : ScalarValues::Integer[0..*];
        item requests : CollectionAmount[0..*];
    }
    item def StormLedger {
        doc /* Whole microlitres over one catchment interval. Retention is part of storage. */
        attribute ticks : ScalarValues::Integer;
        attribute combinedCapture : ScalarValues::Integer;
        attribute openingSurface : ScalarValues::Integer;
        attribute openingPorts : ScalarValues::Integer;
        attribute precipitation : ScalarValues::Integer;
        attribute infiltrated : ScalarValues::Integer;
        attribute retained : ScalarValues::Integer;
        attribute mobile : ScalarValues::Integer;
        attribute closingPorts : ScalarValues::Integer;
        item captures : CollectionAmount[0..*];
        item returned : CollectionAmount[0..*];
        item exportsByExit : CollectionAmount[0..*];
    }
    item def StormSession {
        doc /* One disposable catchment trial. The field owns the mounted window, mobile
               water, retention and fractional carries. Port stocks are whole microlitres
               by node ID. Only the current interval belongs to the session. */
        ref item configuration : StormPlan;
        item surfaceField : FloodField;
        attribute ownerIds : ScalarValues::Integer[1..*];
        attribute commissionedIds : ScalarValues::Integer[0..*];
        item portStocks : CollectionAmount[0..*];
        item currentLedger : StormLedger;
    }
    item def OperatingBundle {
        doc /* Accepted schema 1 publication. Each session copies the immutable opening. */
        ref item candidate : OperatingCandidate;
        attribute profileKey : ScalarValues::String;
        attribute profileBytes : ScalarValues::String;
        item opening : WaterOperation;
    }
    item def OperatingPlay {
        doc /* Session state isolated from authored data and other readers. */
        ref item installation : OperatingBundle;
        item live : WaterOperation[0..1];
        attribute sessionKey : ScalarValues::String;
        attribute paused : ScalarValues::Boolean;
        attribute running : ScalarValues::Boolean;
    }
    item def DistributionRecord {
        doc /* Per-product ancestry and independent grants for content and instructions. */
        attribute parents : ScalarValues::String[0..*];
        attribute digest : ScalarValues::String;
        attribute redistribute : ScalarValues::Boolean = false;
        attribute publicInstructions : ScalarValues::String[0..1];
    }

    item def RegionalReplay {
        doc /* Named deterministic forcing applied to an independent opening copy. */
        attribute scenario : ScalarValues::String;
        attribute seed : ScalarValues::Integer;
        attribute requiredTicks : ScalarValues::Integer;
        attribute completedTicks : ScalarValues::Integer;
        attribute powerSignals : ScalarValues::Integer[0..*];
        item districtIntervals : ScenarioReport[0..*] ordered;
    }
    item def ClassAccount {
        doc /* External totals exclude conversions. Only the regional sum omits the fluid key. Units are microlitres. */
        attribute fluid : ScalarValues::String[0..1];
        attribute opening : ScalarValues::Integer;
        attribute credits : ScalarValues::Integer;
        attribute debits : ScalarValues::Integer;
        attribute closing : ScalarValues::Integer;
    }
    item def ClassTransfer {
        doc /* A single conversion posts the same volume to both fluid accounts. */
        attribute transferId : ScalarValues::Integer;
        attribute fromFluid : ScalarValues::String;
        attribute toFluid : ScalarValues::String;
        attribute volumeMicrolitres : ScalarValues::Integer;
    }
    item def BalanceTick {
        doc /* Each stream supplies its own class accounts and independent regional totals. */
        item classes : ClassAccount[1..*];
        item transfers : ClassTransfer[0..*] ordered;
        item total : ClassAccount;
    }
    item def EnduranceReport {
        doc /* Tick zero denotes success. Other values identify the first issue. */
        attribute firstIssue : ScalarValues::Integer;
        attribute outcome : ScalarValues::String;
    }
    item def RegionalTrial {
        doc /* Isolated workload with independent loading time and raw coupled tick samples. */
        attribute build : ScalarValues::String;
        attribute renderer : ScalarValues::String;
        attribute process : ScalarValues::Integer;
        attribute nodes : ScalarValues::Integer;
        attribute links : ScalarValues::Integer;
        attribute warmup : ScalarValues::Integer;
        attribute requiredSamples : ScalarValues::Integer;
        attribute loadingNs : ScalarValues::Integer[0..1];
        item measurements : WorkloadReport;
    }
    item def ReportPin {
        doc /* Independent expected digest keyed by report kind and name. */
        attribute kind : ScalarValues::String;
        attribute reportName : ScalarValues::String;
        attribute digest : ScalarValues::String;
    }
    item def AcceptanceEvidence {
        doc /* Retain submitted results even if optional, stale or incomplete. */
        attribute kind : ScalarValues::String;
        attribute reportName : ScalarValues::String;
        attribute policy : ScalarValues::String;
        attribute candidateDigest : ScalarValues::String;
        attribute sourceDigest : ScalarValues::String;
        attribute reportBytes : ScalarValues::String;
        attribute outcome : ScalarValues::String;
    }
    item def AcceptanceRecord {
        doc /* Release decision and exact report identities for one policy and candidate. */
        attribute policy : ScalarValues::String;
        attribute candidateDigest : ScalarValues::String;
        attribute sourceDigest : ScalarValues::String;
        item mandatory : ReportPin[2..*];
        item evidence : AcceptanceEvidence[0..*];
        attribute failed : ScalarValues::String[0..*];
        attribute unevaluated : ScalarValues::String[0..*];
        attribute outcome : ScalarValues::String;
    }

    item def PotableFeed {
        attribute portId : ScalarValues::Integer;
        doc /* Explicit port binding and source attribution. Permission and budget
               apply to the simulation independently of the origin of the port. */
        item offer : SupplyOffer;
        attribute budget : ScalarValues::Integer;
        attribute basis : EvidenceClass;
        attribute referenceKey : ScalarValues::String;
    }
    item def MainCorridor {
        doc /* A directed candidate reach. An observed diameter does not survey a route. */
        attribute reachKey : ScalarValues::String;
        attribute upstreamId : ScalarValues::Integer;
        attribute downstreamId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute allowed : ScalarValues::Boolean;
        attribute cost : ScalarValues::Integer;
        item observedBore : PipeOption[0..1];
    }
    item def MainLoad {
        doc /* Whole microlitres on a common time grid. Empty refill means zero
               in every slot. Each load key appears once per zone. */
        attribute requestKey : ScalarValues::String;
        attribute siteId : ScalarValues::Integer;
        attribute grants : ScalarValues::Integer[1..*] ordered nonunique;
        attribute refill : ScalarValues::Integer[0..*] ordered nonunique;
    }
    enum def MainHold {
        doc /* Distinguish an eligible path from missing supply, disconnection or inadequate sizing. */
        enum none;
        enum noFeed;
        enum noPath;
        enum capacity;
    }
    item def MainPath {
        doc /* Unresolved requests retain their key and reason. */
        attribute requestKey : ScalarValues::String;
        attribute sourceId : ScalarValues::Integer[0..1];
        attribute reaches : ScalarValues::String[0..*] ordered;
        attribute holdReason : MainHold;
        attribute inadequate : ScalarValues::String[0..*];
    }
    item def SizedReach {
        doc /* Each used reach has one sizing result. Equal peaks select the
               earliest zero-based slot, including slot zero for an idle reach. */
        item sizing : MainSizing;
        attribute peakSlot : ScalarValues::Integer;
    }
    item def MainDesign {
        doc /* One pressure zone. Capacity holds retain the selected path and
               identify every inadequate reach. Only paths without holds pass. */
        item paths : MainPath[0..*];
        item mains : SizedReach[0..*];
    }
    item def PotableFrame {
        doc /* A committed 60 Hz tick has a positive number and whole microlitre
               volumes. A failed solve returns zero and only the balance report. */
        attribute tickNumber : ScalarValues::Integer;
        item balance : BalanceReport;
        item admittedByPort : DistributionVolume[0..*];
        item treatedByStage : DistributionVolume[0..*];
        item readings : DistributionReading[0..*];
        item remaining : DistributionVolume[0..*];
        item reserveDeficits : DistributionVolume[0..*];
        item closingStock : DistributionVolume[0..*];
    }
    enum def PotableStatus {
        doc /* Outcome of a bounded search over the supplied alternatives and demand schedule. */
        enum feasible;
        enum infeasible;
        enum incomplete;
        enum nonconverged;
        enum exhausted;
        enum cycle;
    }
    item def PotableAttempt {
        doc /* Record the first blocking interval, starting at one. Zero means
               the alternative passed the full schedule. */
        attribute choiceKey : ScalarValues::String;
        attribute intervalNumber : ScalarValues::Integer;
        item balance : BalanceReport;
        attribute pressureSiteIds : ScalarValues::Integer[0..*];
        attribute shortfallSiteIds : ScalarValues::Integer[0..*];
        attribute depletedReserveIds : ScalarValues::Integer[0..*];
        attribute unknownDemandSiteIds : ScalarValues::Integer[0..*];
    }
    item def PotableSearchResult {
        doc /* Only the first feasible alternative publishes a choice and frames.
               Earlier attempts contribute diagnostics in evaluation order. */
        item attempts : PotableAttempt[0..*] ordered;
        attribute status : PotableStatus;
        attribute acceptedChoice : ScalarValues::String[0..1];
        item completedFrames : PotableFrame[0..*] ordered;
    }
    item def FoulAlternative {
        doc /* Project-declared candidate from the frontier. An optional first
               rising reach requires independent simulation permission. */
        attribute routeKey : ScalarValues::String;
        attribute risingId : ScalarValues::Integer[0..1];
        item station : TransferStation[0..1];
        attribute authorised : ScalarValues::Boolean;
        item reaches : GravityReach[0..*] ordered;
    }
    item def FoulStudy {
        doc /* One frontier and a finite set of candidate extensions. Cover, bore
               and clearance use metres. Grade is fall per horizontal metre. */
        item networkMap : CollectorMap;
        item frontier : UtilityNode;
        item walls : WallTrace[0..*];
        item alternatives : FoulAlternative[0..*];
        attribute minimumCoverMetres : ScalarValues::Real;
        attribute maximumCoverMetres : ScalarValues::Real;
        attribute minimumGrade : ScalarValues::Real;
        attribute minimumBoreMetres : ScalarValues::Real;
        attribute minimumGapMetres : ScalarValues::Real;
    }
    enum def FoulStatus {
        doc /* A deferred lift was skipped because gravity passed. A feasible
               alternative may still lose on cost or stable route key. */
        enum deferred;
        enum path;
        enum geometry;
        enum equipment;
        enum feasible;
    }
    item def FoulReview {
        doc /* A gravity success defers all lifts. Retain failures by candidate. */
        attribute routeKey : ScalarValues::String;
        attribute disposition : FoulStatus;
        attribute failedReach : ScalarValues::Integer[0..1];
        item geometry : GravityReview[0..1];
    }
    item def FoulDecision {
        doc /* Keep one review per route key, including deferred lifts.
               Only a successful selection supplies a proposed origin.
               Commissioning requires a separate project declaration. */
        item reviews : FoulReview[0..*];
        attribute selectedKey : ScalarValues::String[0..1];
        item proposedOrigin : CollectionOrigin[0..1];
    }
    item def FoulBinding {
        doc /* The allocation key is independent of a well junction ID.
               Zero denotes disconnected service. The fraction is in basis points. */
        attribute potableSiteId : ScalarValues::Integer;
        attribute originId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute fraction : ScalarValues::Integer;
    }
    item def FoulPlan {
        doc /* Explicit commissioning declarations, independent of route survey evidence.
               Every relief device requires a matching finite store keyed by its ID. */
        item collection : CollectionPlan;
        item routes : FoulBinding[0..*];
        item surfaces : UtilityNode[0..*];
        attribute authorisedLiftIds : ScalarValues::Integer[0..*];
    }
    item def FoulFrame {
        doc /* One 60 Hz tick. Whole microlitre accounts except for carry in
               ten-thousandths of a microlitre. Pending shares mature next tick. */
        item collection : CollectionSlot;
        item settlements : ServiceSettlement[0..*];
        item infiltration : CollectionVolume[0..*];
        item heldByOrigin : DistributionVolume[0..*];
        item surfaceStock : DistributionVolume[0..*];
    }
    item def SurfaceGrid {
        doc /* Common registration. Local grid coordinates grow along the stated axes.
               Pitch is 1 through 65535 millimetres. Each sampled patch has area
               equal to the square of the pitch in square millimetres. */
        attribute originXmm : ScalarValues::Integer;
        attribute originZmm : ScalarValues::Integer;
        attribute pitchMm : ScalarValues::Integer;
        attribute east : ScalarValues::Boolean;
        attribute south : ScalarValues::Boolean;
    }
    item def SurfaceTile {
        doc /* A registered tile uses the same reference corner, scale and axes as the mask. */
        attribute tileId : ScalarValues::Integer;
        item registration : SurfaceGrid;
    }
    item def SurfaceSquare {
        doc /* Mask membership is independent of the availability of terrain. */
        attribute cellId : ScalarValues::Integer;
        attribute tileId : ScalarValues::Integer;
        attribute columnIndex : ScalarValues::Integer;
        attribute rowIndex : ScalarValues::Integer;
    }
    enum def CoverKind {
        doc /* Earlier classes win overlapping area. */
        enum roof;
        enum hard;
        enum permeable;
    }
    item def CoverClaim {
        doc /* Half-open bounds in local millimetres from the common grid corner. */
        attribute claimKey : ScalarValues::String;
        attribute kind : CoverKind;
        attribute x0 : ScalarValues::Integer;
        attribute z0 : ScalarValues::Integer;
        attribute x1 : ScalarValues::Integer;
        attribute z1 : ScalarValues::Integer;
    }
    item def CoverShare {
        doc /* Exclusive area after clipping and priority resolution, including zero. */
        attribute claimKey : ScalarValues::String;
        attribute squareMillimetres : ScalarValues::Integer;
    }
    item def SurfaceRoute {
        doc /* A contributing cell can terminate at a nominated exit or a single
               inlet location. Only a commissioned device supplies capture authority. */
        attribute cellId : ScalarValues::Integer;
        attribute terminalId : ScalarValues::Integer;
        attribute deviceId : ScalarValues::Integer[0..1];
    }
    item def SurfaceReport {
        doc /* Disjoint projected areas in square millimetres for one mounting. */
        attribute total : ScalarValues::Integer;
        attribute roof : ScalarValues::Integer;
        attribute hard : ScalarValues::Integer;
        attribute permeable : ScalarValues::Integer;
        attribute unresolved : ScalarValues::Integer;
        attribute unsampled : ScalarValues::Integer;
        item owned : CoverShare[0..*];
        item destinations : SurfaceRoute[0..*];
        attribute pondIds : ScalarValues::Integer[0..*];
        item blocked : StormEdge[0..*];
        item missing : StormEdge[0..*];
    }
    item def SurfacePlan {
        doc /* The project supplies sampled runoff policies and explicit neighbour links. */
        item registration : SurfaceGrid;
        item tiles : SurfaceTile[1..*];
        item squares : SurfaceSquare[1..*];
        item claims : CoverClaim[0..*];
        item network : StormPlan;
        attribute combinedPorts : ScalarValues::Integer[0..*];
    }
    item def TileDepth {
        doc /* Depth for the current 60 Hz interval in nanometres, from zero for a
               dry tile through 4294967295. Omit tiles without active samples. */
        attribute tileId : ScalarValues::Integer;
        attribute nanometres : ScalarValues::Integer;
    }
    item def WeatherPulse {
        doc /* One consecutive 60 Hz tick. Depths apply uniformly within each active
               sampled tile. Supply source and revision for both surveyed measurements
               and assumed scenarios. Closed inlet IDs apply to this tick only. */
        attribute tickNumber : ScalarValues::Integer;
        attribute sourceKey : ScalarValues::String;
        attribute revision : ScalarValues::String;
        attribute basis : EvidenceClass;
        item depths : TileDepth[0..*];
        attribute closedInlets : ScalarValues::Integer[0..*];
        item requests : CollectionAmount[0..*];
    }
    item def WeatherFrame {
        doc /* Slot zero starts a day of 5,184,000 ticks. The ledger spans the current interval. */
        item weather : WeatherPulse;
        attribute daySlot : ScalarValues::Integer;
        item ledger : StormLedger;
    }
    item def SurfaceWindow {
        doc /* All registered tiles start mounted and exits start open. Each mount
               replaces both sets. Inactive samples keep their water and remainders. */
        attribute mountedTileIds : ScalarValues::Integer[0..*];
        attribute closedExitIds : ScalarValues::Integer[0..*];
    }
    item def SurfaceSession {
        doc /* One disposable tiled simulation. The absolute tick includes the
               initial elapsed offset. Closing an accounting interval leaves the
               latest successful frame intact and carries stock into the next one. */
        ref item configuration : SurfacePlan;
        item mounting : SurfaceWindow;
        item coverage : SurfaceReport;
        item storm : StormSession;
        attribute elapsedTicks : ScalarValues::Integer;
        item latestFrame : WeatherFrame[0..1];
    }
    enum def ProcessKind {
        doc /* A site or rating applies only to the declared service. */
        enum potable;
        enum wastewater;
    }
    item def ProcessType {
        doc /* Independent feed and product fluid keys for one service. */
        attribute kind : ProcessKind;
        attribute feedClass : ScalarValues::String;
        attribute productClass : ScalarValues::String;
    }
    item def FacilitySite {
        doc /* Basis describes the footprint only. Cost and eligibility are project inputs. */
        attribute siteKey : ScalarValues::String;
        attribute referenceKey : ScalarValues::String;
        attribute basis : EvidenceClass;
        attribute usableSquareMetres : ScalarValues::Real;
        attribute accessAvailable : ScalarValues::Boolean;
        attribute excluded : ScalarValues::Boolean;
        attribute cost : ScalarValues::Integer;
        item interfaces : ProcessType[0..*];
    }
    enum def FacilityHold {
        doc /* Each failed screening condition contributes a separate reason. */
        enum access;
        enum pad;
        enum excluded;
        enum incompatibleInterface;
    }
    item def SiteHolds {
        doc /* One entry for each surveyed or inferred site. Eligible sites have no holds. */
        attribute siteKey : ScalarValues::String;
        attribute reasons : FacilityHold[0..*];
    }
    item def FacilityReview {
        doc /* Retain all declarations and rejection reasons before ranking eligible sites. */
        item sites : FacilitySite[0..*];
        item holds : SiteHolds[0..*];
        attribute rankedKeys : ScalarValues::String[0..*] ordered;
    }
    item def TerminalProfile {
        doc /* Confirmed feed volumes per aligned slot, in microlitres. */
        attribute terminalId : ScalarValues::Integer;
        attribute loads : ScalarValues::Integer[1..*] ordered nonunique;
    }
    item def ProcessOption {
        doc /* Project catalogue rating in microlitres per available slot. */
        attribute optionKey : ScalarValues::String;
        item serviceType : ProcessType;
        attribute rating : ScalarValues::Integer;
        attribute permitted : ScalarValues::Boolean;
    }
    item def DutyStudy {
        doc /* Apply a single reserve to the sum across terminals and slots. */
        item serviceType : ProcessType;
        item branches : TerminalProfile[0..*];
        attribute duty : ScalarValues::Boolean[1..*] ordered nonunique;
        attribute outages : ScalarValues::Boolean[1..*] ordered nonunique;
        attribute reserveVolume : ScalarValues::Integer;
        item catalogue : ProcessOption[0..*];
    }
    enum def RatingStatus {
        doc /* Distinguish zero demand, lack of duty, catalogue failure and success. */
        enum idle;
        enum noDuty;
        enum exhausted;
        enum sized;
    }
    item def ProcessRating {
        doc /* Common time grid. Coincident accepted loads exclude the additional reserve.
               No active slots with positive load leaves the required rating unresolved. */
        item serviceType : ProcessType;
        attribute loads : ScalarValues::Integer[1..*] ordered nonunique;
        attribute dutySlots : ScalarValues::Integer;
        attribute requiredVolume : ScalarValues::Integer[0..1];
        item catalogue : ProcessOption[0..*];
        attribute selectedKey : ScalarValues::String[0..1];
        attribute outcome : RatingStatus;
    }
    item def TreatmentRecipe {
        doc /* Remove loss first, then apply the secondary share to the remaining
               volume. Both percentages use basis points and independent carries. */
        item serviceType : ProcessType;
        attribute lossPoints : ScalarValues::Integer;
        attribute secondaryPoints : ScalarValues::Integer;
        attribute secondaryClass : ScalarValues::String[0..1];
    }
    item def BufferSlot {
        doc /* Microlitres per interval. Only opening product can be withdrawn. */
        attribute acceptedVolume : ScalarValues::Integer;
        attribute processingCapacity : ScalarValues::Integer;
        attribute withdrawalLimit : ScalarValues::Integer;
    }
    item def BufferLimit {
        doc /* Opening stock and proposed storage in whole microlitres. */
        attribute initial : ScalarValues::Integer;
        attribute capacity : ScalarValues::Integer;
    }
    item def BufferSchedule {
        doc /* Repeat the ordered slots for the specified positive number of cycles.
               Secondary output leaves the offline study immediately. */
        item recipe : TreatmentRecipe;
        item slots : BufferSlot[1..*] ordered nonunique;
        attribute cycles : ScalarValues::Integer;
        item feed : BufferLimit;
        item product : BufferLimit;
    }
    item def BufferProfile {
        doc /* Whole microlitres. Overflow counts opening as slot zero. Signed changes
               compare consecutive cycle boundaries with no clipping at the limit. */
        attribute peak : ScalarValues::Integer;
        attribute firstOverflow : ScalarValues::Integer[0..1];
        attribute closing : ScalarValues::Integer;
        attribute drift : ScalarValues::Integer[1..*] ordered nonunique;
    }
    item def BufferStudy {
        doc /* Independent feed and product inventory requirements for a finite replay. */
        item feed : BufferProfile;
        item product : BufferProfile;
    }
    item def ReleaseWindow {
        doc /* Inclusive absolute operating ticks and a shared microlitre allowance.
               This grants no legal authority. */
        attribute firstTick : ScalarValues::Integer;
        attribute lastTick : ScalarValues::Integer;
        attribute budget : ScalarValues::Integer;
    }
    item def ReleaseReceiver {
        doc /* Only explicitly bound, compatible stores may request simulated release. */
        attribute receiverId : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute revision : ScalarValues::String;
        item windows : ReleaseWindow[1..*] ordered;
    }
    item def TreatmentReceipt {
        doc /* One confirmed intake by feed terminal ID on the current tick. */
        attribute terminalId : ScalarValues::Integer;
        attribute tickNumber : ScalarValues::Integer;
        attribute fluid : ScalarValues::String;
        attribute volume : ScalarValues::Integer;
    }
    item def ConversionGrant {
        doc /* Whole microlitre postings and residuals in ten-thousandths of a microlitre. */
        attribute stageId : ScalarValues::Integer;
        attribute processed : ScalarValues::Integer;
        attribute product : ScalarValues::Integer;
        attribute loss : ScalarValues::Integer;
        attribute secondary : ScalarValues::Integer;
        attribute lossCarry : ScalarValues::Integer;
        attribute secondaryCarry : ScalarValues::Integer;
    }
    item def PlantStage {
        doc /* Fixed ports, capacity per tick and repeating duty starting at tick one. */
        attribute stageId : ScalarValues::Integer;
        item recipe : TreatmentRecipe;
        attribute feedId : ScalarValues::Integer;
        attribute productId : ScalarValues::Integer;
        attribute secondaryId : ScalarValues::Integer[0..1];
        attribute rating : ScalarValues::Integer;
        attribute duty : ScalarValues::Boolean[1..*] ordered nonunique;
        attribute enabled : ScalarValues::Boolean;
    }
    item def ReleaseBinding {
        doc /* Each output store can request release to at most one receiver. */
        attribute storeId : ScalarValues::Integer;
        attribute receiverId : ScalarValues::Integer;
    }
    item def TreatmentPlan {
        doc /* Session configuration independent of the authored world. */
        item stores : UtilityNode[0..*];
        item stages : PlantStage[0..*];
        item receivers : ReleaseReceiver[0..*];
        item outlets : ReleaseBinding[0..*];
    }
    item def TreatmentInput {
        doc /* Release requests refer to opening output inventory. Post receipts last. */
        attribute tickNumber : ScalarValues::Integer;
        item receipts : TreatmentReceipt[0..*];
        item requests : CollectionAmount[0..*];
        attribute offlineStages : ScalarValues::Integer[0..*];
        attribute suspendedReceivers : ScalarValues::Integer[0..*];
    }
    item def ProcessTotal {
        doc /* Whole volume posted for a fluid across all stages in this tick. */
        attribute fluid : ScalarValues::String;
        attribute microlitres : ScalarValues::Integer;
    }
    item def TreatmentFrame {
        doc /* Published only after all receipts and store movements reconcile. */
        attribute tickNumber : ScalarValues::Integer;
        item receipts : TreatmentReceipt[0..*];
        item stages : ConversionGrant[0..*];
        item closingStock : CollectionAmount[0..*];
        item released : CollectionAmount[0..*];
        item remaining : CollectionAmount[0..*];
        item losses : ProcessTotal[0..*];
        item produced : ProcessTotal[0..*];
    }
    item def RebuildPin {
        doc /* Exact local bytes and immediate parent digests. Permissions default to withheld. */
        attribute keyName : ScalarValues::String;
        attribute digest : ScalarValues::String;
        attribute provider : ScalarValues::String;
        attribute retrieval : ScalarValues::String;
        attribute acquired : ScalarValues::String;
        attribute licence : ScalarValues::String;
        attribute attribution : ScalarValues::String;
        attribute frameKey : ScalarValues::String;
        attribute transformation : ScalarValues::String;
        attribute policy : ScalarValues::String;
        attribute parentKeys : ScalarValues::String[0..*] ordered;
        attribute parentDigests : ScalarValues::String[0..*] ordered;
        attribute instructions : ScalarValues::String;
        attribute redistribute : ScalarValues::Boolean;
        attribute instructionsCleared : ScalarValues::Boolean;
    }
    item def ContinuousFieldBinding {
        doc /* One asset and field key. Only inferred fields have named alternatives.
               The optional stock ID selects a separate live reading in microlitres. */
        attribute assetKey : ScalarValues::String;
        attribute fieldKey : ScalarValues::String;
        attribute alternatives : ScalarValues::String[0..*] ordered;
        attribute stockId : ScalarValues::Integer[0..1];
    }
    item def TransferMain {
        doc /* One delayed finite trunk ending at a wet well or treatment feed.
               The station terminal ID owns the in-flight inventory. */
        attribute mainId : ScalarValues::Integer;
        attribute receiverId : ScalarValues::Integer;
        attribute capacityMicrolitres : ScalarValues::Integer;
        attribute delayTicks : ScalarValues::Integer;
    }
    item def TransferEvidence {
        doc /* Separate documentary role from assumed simulation settings. */
        attribute assetId : ScalarValues::Integer;
        attribute documentKey : ScalarValues::String[0..1];
        attribute simulationRule : ScalarValues::String;
    }
    item def TransferHandoff {
        doc /* Pair a served local terminal with its unique compatible receiving well. */
        attribute localTerminalId : ScalarValues::Integer;
        attribute wellId : ScalarValues::Integer;
    }
    item def TransferPlan {
        doc /* Empty station register selects direct treatment. Regional plans own the pumped path. */
        item stations : CollectionPlan;
        item mains : TransferMain[0..*];
        item basis : TransferEvidence[0..*];
        item handoffs : TransferHandoff[0..*];
        attribute externalWells : ScalarValues::Integer[0..*];
    }
    item def TransferBatch {
        doc /* Trunk inventory with earliest downstream admission tick. */
        attribute mainId : ScalarValues::Integer;
        attribute dueTick : ScalarValues::Integer;
        attribute microlitres : ScalarValues::Integer;
    }
    item def TransferFrame {
        doc /* Closing station and pipeline accounts with downstream receipts. */
        item stations : CollectionSlot;
        item batches : TransferBatch[0..*];
        item imports : CollectionAmount[0..*];
        item inTransit : CollectionAmount[0..*];
        item treatment : TreatmentFrame;
    }
    item def ContinuousPlan {
        doc /* Project decoder binds core revisions and any regional transfer revision and evidence to a common clock and coordinates. */
        attribute supplyDigest : ScalarValues::String;
        attribute foulDigest : ScalarValues::String;
        attribute surfaceDigest : ScalarValues::String;
        attribute treatmentDigest : ScalarValues::String;
        attribute transferDigest : ScalarValues::String[0..1];
        attribute frameKey : ScalarValues::String;
        attribute frequency : ScalarValues::Integer;
        item supplyGraph : UtilityGraph;
        item feeds : PotableFeed[0..*];
        item reserves : DistributionVolume[0..*];
        attribute serviceIds : ScalarValues::Integer[0..*];
        item foul : FoulPlan;
        item surface : SurfacePlan;
        item transfer : TransferPlan;
        item treatment : TreatmentPlan;
        item policy : GenerationPolicy;
        item fields : ContinuousFieldBinding[0..*];
    }
    item def ContinuousOpening {
        doc /* Successful verification binds a plan and its resolved evidence to the
               complete local source register. Reinstallation creates a new opening
               even if the approved manifest digest is unchanged. */
        attribute openingDigest : ScalarValues::String;
        item pins : RebuildPin[1..*];
        item plan : ContinuousPlan;
        item evidence : GenerationRun;
    }
    item def ContinuousStore {
        doc /* No installation until explicit selection and successful verification.
               An unsuccessful replacement preserves the current opening. */
        ref item installed : ContinuousOpening[0..1];
    }
    item def SupplyInterval {
        doc /* Absent requests retain the schedule. An explicit unknown has no delivery. */
        item outage : DistributionOutage;
        item leaks : IncidentLeak[0..*];
        item requests : DistributionVolume[0..*];
        attribute unknownSites : ScalarValues::Integer[0..*];
        item offers : DistributionVolume[0..*];
    }
    item def IntakeConfirmations {
        doc /* If supplied, match the entire collection terminal register including
               zero admissions. An empty register differs from an omitted check. */
        item totals : CollectionAmount[0..*];
    }
    item def ContinuousInput {
        doc /* One weather pulse and controls. Only transfer settlement writes treatment receipts. */
        item weather : WeatherPulse;
        item supply : SupplyInterval;
        item collection : CollectionInput;
        item treatment : TreatmentInput;
        item transfer : CollectionInput;
        item confirmations : IntakeConfirmations[0..1];
    }
    item def ContinuousFrame {
        doc /* One immutable commit covering one or sixty internal ticks.
               The absolute closing tick identifies the grants. Weather totals are cumulative. */
        attribute span : ScalarValues::Integer;
        attribute openingDigest : ScalarValues::String;
        attribute tickNumber : ScalarValues::Integer;
        item weather : WeatherFrame;
        item supply : PotableFrame;
        item foul : FoulFrame;
        item transfer : TransferFrame;
        item stormStocks : CollectionAmount[0..*];
    }
    item def ContinuousView {
        doc /* Evidence remains visible without a current reading. Live volumes use whole microlitres. */
        attribute assetKey : ScalarValues::String;
        attribute fieldKey : ScalarValues::String;
        attribute alternatives : ScalarValues::String[0..*] ordered;
        attribute profileDigest : ScalarValues::String;
        item evidence : AttributeEvidence;
        item ancestors : AttributeEvidence[0..*] ordered;
        item observations : SourceObservation[0..*] ordered;
        item localSources : RebuildPin[0..*];
        item readingFrame : ContinuousFrame[0..1];
        attribute reading : ScalarValues::Integer[0..1];
    }
    item def ContinuousPlay {
        doc /* Distinct session and installation identities even at equal ticks or equal digests.
               One pending submission may be preparing inputs. Dispatch requires either one
               input or sixty ordered inputs. A second uses one to eight computation workers. */
        ref item opening : ContinuousOpening;
        attribute paused : ScalarValues::Boolean;
        attribute workerCount : ScalarValues::Integer[0..1];
        item pending : ContinuousInput[0..60] ordered;
        item latest : ContinuousFrame[0..1];
        item retired : ContinuousFrame[0..1];
    }
    item def IncidentLeak {
        doc /* One interval only. Restore the installed leak rate when omitted. */
        attribute linkId : ScalarValues::Integer;
        attribute litresPerSecond : ScalarValues::Real;
    }
    enum def IncidentKind {
        doc /* Target identity and magnitude depend on the selected intervention. */
        enum normal;
        enum peak;
        enum drought;
        enum storm;
        enum valve;
        enum leak;
        enum pump;
        enum station;
        enum lift;
    }
    item def IncidentStudy {
        doc /* Consecutive baseline inputs with one explicit timed intervention. */
        attribute openingDigest : ScalarValues::String;
        attribute kind : IncidentKind;
        attribute target : ScalarValues::Integer;
        attribute firstTick : ScalarValues::Integer;
        attribute lastTick : ScalarValues::Integer;
        attribute recoverBy : ScalarValues::Integer;
        attribute affected : ScalarValues::Integer[0..*] ordered nonunique;
        attribute controls : ScalarValues::Integer[0..*] ordered nonunique;
        item inputs : ContinuousInput[0..*] ordered nonunique;
        attribute magnitude : ScalarValues::Real;
    }
    item def IncidentInterval {
        doc /* One committed tick. Readings are keyed by site and challenged
               treatment receipts by feed after any regional delay. */
        attribute tickNumber : ScalarValues::Integer;
        item reference : DistributionReading[0..*];
        item challenged : DistributionReading[0..*];
        item intake : CollectionAmount[0..*];
    }
    item def IncidentTrace {
        doc /* Keep every recorded interval, including the prefix of an incomplete study. */
        attribute status : ScalarValues::String;
        item intervals : IncidentInterval[0..*] ordered;
        attribute recoveredAt : ScalarValues::Integer[0..1];
    }
    item def CalibrationSample {
        doc /* A stable source interval, independent of display name. */
        attribute sampleKey : ScalarValues::String;
        attribute provider : ScalarValues::String;
        attribute site : ScalarValues::String;
        attribute startTick : ScalarValues::Integer;
        attribute endTick : ScalarValues::Integer;
        attribute measured : ScalarValues::Real[0..1];
        attribute holdout : ScalarValues::Boolean;
    }
    item def CalibrationValue {
        doc /* A prediction or signed residual in the declared observation units. */
        attribute sampleKey : ScalarValues::String;
        attribute value : ScalarValues::Real;
    }
    item def CalibrationTrial {
        doc /* One parameter setting with a prediction for each requested sample key. */
        attribute candidate : ScalarValues::String;
        attribute setting : ScalarValues::Real;
        item predictions : CalibrationValue[0..*];
    }
    item def CalibrationStudy {
        doc /* Pin one parameter and compare predictions in measurement units. */
        attribute revision : ScalarValues::String;
        attribute parameter : ScalarValues::String;
        attribute units : ScalarValues::String;
        attribute variable : ScalarValues::String;
        attribute observationUnits : ScalarValues::String;
        attribute tolerance : ScalarValues::Real;
        item candidates : CalibrationTrial[1..*];
        attribute baseline : ScalarValues::String;
        attribute lower : ScalarValues::Real;
        attribute upper : ScalarValues::Real;
        item samples : CalibrationSample[0..*] ordered nonunique;
    }
    item def CalibrationScore {
        doc /* Signed residuals and separate mean absolute errors. */
        attribute candidate : ScalarValues::String;
        item residuals : CalibrationValue[0..*];
        attribute fitting : ScalarValues::Real[0..1];
        attribute validation : ScalarValues::Real[0..1];
    }
    item def CalibrationReport {
        doc /* Baseline and validation remain visible independently of selection. */
        item study : CalibrationStudy;
        item scores : CalibrationScore[1..*];
        attribute missing : ScalarValues::String[0..*];
        attribute selectedKey : ScalarValues::String[0..1];
        attribute status : ScalarValues::String;
    }
    item def DispatchPoint {
        doc /* One full commit with ordered stock, return, process and weather state. */
        attribute openingDigest : ScalarValues::String;
        attribute tickNumber : ScalarValues::Integer;
        item ledger : BalanceTick;
        item stocks : CollectionAmount[0..*] ordered nonunique;
        item queued : CollectionAmount[0..*] ordered nonunique;
        item held : CollectionAmount[0..*] ordered nonunique;
        attribute fractions : ScalarValues::Integer[0..*] ordered nonunique;
        attribute surfaceVolumes : ScalarValues::Integer[0..*] ordered nonunique;
        item storm : StormLedger;
        item budgets : CollectionAmount[0..*];
        item quotas : CollectionAmount[0..*];
        item regionalImports : CollectionAmount[0..*];
        item pumpingGrants : CollectionAmount[0..*];
        attribute levelCalls : ScalarValues::Boolean[0..*];
        item batches : TransferBatch[0..*];
    }
    item def DispatchAudit {
        doc /* At least two complete daily cycles of paired dispatch are required. */
        attribute openingDigest : ScalarValues::String;
        attribute status : ScalarValues::String;
        attribute ticks : ScalarValues::Integer;
        attribute firstIssue : ScalarValues::Integer {
            doc /* Zero on success, otherwise the first divergent or missing tick.
                   A short matching prefix reports the next expected tick. */
        }
        item last : DispatchPoint[0..1];
    }
    item def WorkloadPolicy {
        doc /* Independent candidate and stress identities with inclusive per-trial budgets. */
        attribute candidate : ScalarValues::String;
        attribute stress : ScalarValues::String;
        attribute candidateNodes : ScalarValues::Integer;
        attribute candidateLinks : ScalarValues::Integer;
        attribute stressNodes : ScalarValues::Integer;
        attribute stressLinks : ScalarValues::Integer;
        attribute build : ScalarValues::String;
        attribute machine : ScalarValues::String;
        attribute renderer : ScalarValues::String;
        attribute processes : ScalarValues::Integer;
        attribute warmup : ScalarValues::Integer;
        attribute samples : ScalarValues::Integer;
        attribute generationNs : ScalarValues::Integer;
        attribute loadingNs : ScalarValues::Integer;
        attribute peakBytes : ScalarValues::Integer;
        attribute p95Ns : ScalarValues::Integer;
    }
    item def WorkloadPair {
        doc /* Preserve both raw series and individual trial assessments.
               The joint verdict additionally checks loading time and independence. */
        attribute status : ScalarValues::String;
        attribute candidateStatus : ScalarValues::String;
        attribute stressStatus : ScalarValues::String;
        item candidateTrials : RegionalTrial[0..*] ordered nonunique;
        item stressTrials : RegionalTrial[0..*] ordered nonunique;
    }
    item def CommissionService {
        doc /* A stable supply site and its district in the project register. */
        attribute siteId : ScalarValues::Integer;
        attribute district : ScalarValues::String;
    }
    item def CommissionPolicy {
        doc /* Independently approved identities, original services and expected report pins.
               Require incidents, districts and endurance scenarios and the workload benchmark. */
        attribute policyDigest : ScalarValues::String;
        attribute candidateDigest : ScalarValues::String;
        attribute sourceDigest : ScalarValues::String;
        item services : CommissionService[1..*];
        item mandatory : ReportPin[4..*];
    }
    item def CommissionReview {
        doc /* The acceptance record retains identities, pins, failed and missing outcomes.
               A review cannot install or authorise a project. */
        attribute status : ScalarValues::String;
        attribute residualRisks : ScalarValues::String[0..*];
        attribute optionalKeys : ScalarValues::String[0..*];
        item requiredServices : CommissionService[1..*];
        item reportedServices : CommissionService[0..*];
        attribute complete : ScalarValues::Boolean;
        item evidence : AcceptanceRecord;
    }
    part def Orion {
        item incidentLeaks : IncidentLeak[0..*];
        item incidentStudies : IncidentStudy[0..*];
        item incidentTraces : IncidentTrace[0..*];
        item calibrationSamples : CalibrationSample[0..*];
        item calibrationStudies : CalibrationStudy[0..*];
        item calibrationReports : CalibrationReport[0..*];
        item dispatchPoints : DispatchPoint[0..*];
        item dispatchAudits : DispatchAudit[0..*];
        item workloadPolicies : WorkloadPolicy[0..*];
        item workloadPairs : WorkloadPair[0..*];
        item commissionPolicies : CommissionPolicy[0..*];
        item commissionReviews : CommissionReview[0..*];
        item rebuildPins : RebuildPin[0..*];
        item continuousStores : ContinuousStore[0..*];
        item continuousOpenings : ContinuousOpening[0..*];
        item continuousInputs : ContinuousInput[0..*];
        item continuousFrames : ContinuousFrame[0..*];
        item continuousViews : ContinuousView[0..*];
        item continuousPlays : ContinuousPlay[0..*];
        item dutyStudies : DutyStudy[0..*];
        item treatmentPlans : TreatmentPlan[0..*];
        item treatmentInputs : TreatmentInput[0..*] ordered;
        item facilityReviews : FacilityReview[0..*];
        item processRatings : ProcessRating[0..*];
        item bufferSchedules : BufferSchedule[0..*];
        item bufferStudies : BufferStudy[0..*];
        item treatmentFrames : TreatmentFrame[0..*] ordered;
        item surfaceSessions : SurfaceSession[0..*];
        item surfacePlans : SurfacePlan[0..*];
        item surfaceReports : SurfaceReport[0..*];
        item weatherFrames : WeatherFrame[0..*] ordered;
        item foulStudies : FoulStudy[0..*];
        item foulDecisions : FoulDecision[0..*];
        item foulPlans : FoulPlan[0..*];
        item foulFrames : FoulFrame[0..*] ordered;
        item potableFeeds : PotableFeed[0..*];
        item mainCorridors : MainCorridor[0..*];
        item mainLoads : MainLoad[0..*];
        item potableZoneDesigns : MainDesign[0..*];
        item potableFrames : PotableFrame[0..*] ordered;
        item potableReviews : PotableSearchResult[0..*];
        item demandRegisters : DemandRegister[0..*];
        item regionalReplays : RegionalReplay[0..*];
        item balanceTicks : BalanceTick[0..*] ordered;
        item enduranceReports : EnduranceReport[0..*];
        item workloadTrials : RegionalTrial[0..*];
        item regionalDecisions : AcceptanceRecord[0..*];
        item stormSessions : StormSession[0..*];
        item stormPlans : StormPlan[0..*];
        item stormInputs : StormInput[0..*] ordered;
        item stormLedgers : StormLedger[0..*] ordered;
        item collectionPlans : CollectionPlan[0..*];
        item collectionInputs : CollectionInput[0..*] ordered;
        item collectorExtensions : CollectorExtension[0..*];
        item gravityReviews : GravityReview[0..*];
        item collectionSlots : CollectionSlot[0..*] ordered;
        item distributionOutages : DistributionOutage[0..*];
        item distributionTrials : DistributionTrial[0..*];
        item reserveProfile : ReserveDemand[0..*] ordered;
        item mainDesigns : MainSizing[0..*];
        item reserveLedger : ReserveSlot[0..*] ordered;
        item assemblies : OperatingCandidate[0..*];
        item balanceProfiles : BalanceProfile[0..*];
        item balanceReports : BalanceReport[0..*];
        item scenarios : ScenarioReport[0..*];
        item workloads : WorkloadReport[0..*];
        item inspections : FieldInspection[0..*];
        doc /* The editor and player share the registry, project store, simulation,
               renderer and desktop host. Only the editor owns an authoring
               document and can expose it to an MCP client. */
        item operations : WaterOperation[0..*];
        item floodFields : FloodField[0..*];
        item surfaceReturns : SurfaceReturn[0..*];
        item gravityDesigns : GravityDesign[0..*];
        item collectorStudies : CollectorStudy[0..*];
        item pumpedMains : RisingMain[0..*];
        item clearanceStudies : ClearanceStudy[0..*];
        item boundaryOffers : SupplyOffer[0..*];
        item admissions : SupplyAdmissionRecord[0..*];
        item storageProfiles : StorageSeries[0..*];
        item boreStudies : BoreStudy[0..*];
        item boostStudies : BoostStudy[0..*];
        item serviceSites : PressureSite[0..*];
        item districts : DistrictReading[0..*];
        item storageDesigns : StorageDesign[0..*];
        item boreDesigns : BoreDesign[0..*];
        item boostDesigns : BoostDesign[0..*];
        item outageStudies : IsolationReport[0..*];
        item inventories : ConsumerInventory[0..*];
        item routingPolicies : RoutePolicy[0..*];
        item destinations : CatchmentDestination[0..*];
        item loadProfiles : LoadCycle[0..*];
        item corridorPoints : CorridorJunction[0..*];
        item corridorLinks : CorridorSegment[0..*];
        item catchments : CatchmentReport[0..*];
        item installation : OperatingBundle[0..1];
        item waterSessions : OperatingPlay[0..*];
        item sourcePermissions : DistributionRecord[0..*];
        item generatedUtilities : GenerationRun[0..*];
        part catalogue : Registry;
        part files : ProjectStore;
        part workspace : Document[0..1];
        part runtime : Simulation;
        part graphics : Renderer;
        part desktop : Host;
        part control : ModelControl[0..1];
    }
    part editor : Orion;
    part player : Orion;

    part def MouseModeCodes {
        doc /* Ordinals of the MouseMode enumeration in include/orion/Simulation.h. */
        attribute Free : ScalarValues::Integer = 0;
        attribute Relative : ScalarValues::Integer = 1;
    }
    part codes : MouseModeCodes;

    part def UtilityBlockCodes {
        doc /* Dispatch limit ordinals from UtilityBlock in include/orion/Hydraulics.h. */
        attribute None : ScalarValues::Integer = 0;
        attribute Failed : ScalarValues::Integer = 1;
        attribute Closed : ScalarValues::Integer = 2;
        attribute Disabled : ScalarValues::Integer = 3;
        attribute Power : ScalarValues::Integer = 4;
        attribute Isolated : ScalarValues::Integer = 5;
        attribute Pressure : ScalarValues::Integer = 6;
        attribute Stock : ScalarValues::Integer = 7;
        attribute Capacity : ScalarValues::Integer = 8;
    }
    part utilityCodes : UtilityBlockCodes;

    part def ModuleDagSpec {
        doc /* Allowed C++23 module directories and include dependency edges for ARCH-001 and DAG checks. */
        attribute controlDeps : String = "";
        attribute desktopDeps : String = "";
        attribute graphicsDeps : String = "";
        attribute letteringDeps : String = "";
        attribute textureDeps : String = "";
        attribute courageousDeps : String = "";
        attribute bmcDeps : String = "";
        attribute doxygenDeps : String = "";
        attribute fuzzDeps : String = "";
    }
    part moduleDag : ModuleDagSpec;

    requirement <R01> hierarchy {
        subject system : Orion;
        doc /* An empty world shall support stable nonzero IDs, acyclic local-space
               parenting, inherited visibility, subtree removal and independent duplication. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R01";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R02> edits {
        subject system : Orion;
        doc /* A gesture shall create at most one undo record. A new change after
               undo shall clear redo. Retain up to 64 changes and track saved state. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R02";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R03> modules {
        subject system : Orion;
        doc /* External C++ modules shall register named meshes and parameterised
               behaviours without editing engine code. Reject duplicate keys.
               Reject vertex tint, unlit weights or opacity outside the unit interval. Identify the mesh, vertex index, channel and rejected value.
               Combine compatible surface meshes in order without changing vertex attributes or splitting triangles.
               Modules shall be able to compose triangles, patches, boxes, smooth lofts and tapered
               tubes into reusable translated assemblies with project-defined vertex paint.
               Provide vector lettering with proportional capitals, decimal digits, arrows and custom
               contours. Centre proportional names within supplied width and cap height limits.
               Retain one outward shading normal across each upright label. Fill ink and background without overlapping their interiors.
               Compose project-authored elevations on a horizontal reading
               axis with outward glazing grids, projecting panels, curved
               fronts with optional fitted lettering and sloping covers. Reject invalid axes and grid sizes.
               Build a project-coloured storefront with framed display glazing,
               a door and a fitted fascia name inside the supplied span.
               Allow optional shelves, glazing bars or pendant lights.
               Fit salon, pharmacy (crosses beside the door only), parcel, garment or flower displays
               inside individual panes and omit them in sign-only mode.
               Find the lowest clear fascia band within supplied limits,
               or decline placement when no opening-free band fits.
               Bake repeating detail layers from material samples with periodic noise
               and wrapped height gradients. Generate six interior lightmaps from
               a project light field and configurable diffuse reflections.
               Registered meshes may share detail maps. Reject malformed maps,
               nonfinite texture coordinates and inconsistent or missing layers. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R03";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R04> simulation {
        subject system : Orion;
        doc /* Play shall isolate authoring data, evaluate inputs at 60 Hz with at most
               eight ticks per frame, support pause and single step and discard on stop.
               Mark manual paused ticks for systems and entity callbacks.
               Share accumulated look displacement across the next frame with ticks.
               Pausing shall clear pending displacement. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R04";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R05> assets {
        subject system : Orion;
        doc /* Import finite OBJ positions and convex faces with valid positive or
               relative indices. Reject malformed geometry before GPU allocation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R05";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R06> persistence {
        subject system : Orion;
        doc /* Versioned project files shall preserve hierarchy, components and mesh
               references. Load into a candidate. Failed validation shall leave the
               active world intact. Publish saves by same-directory rename. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R06";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R07> extraction {
        subject system : Orion;
        doc /* Extract visible model matrices, camera, surfaces and point lights
               and apply runtime camera orientation offsets in world axes without moving the eye. Apply optional runtime eye lift equally to eye and target.
               Retain both surfaces under the same ID during timed replacements and release the outgoing mesh at completion.
               Snapshot runtime aperture fractions independently of the graphics API. Supply a fallback view. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R07";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R08> raster {
        subject system : Orion;
        doc /* The desktop OpenGL backend shall resize its target, shade triangles,
               depth test and return the nearest visible entity ID or zero at a pixel.
               Resolve opaque surfaces separated by 8 mm along the view
               direction at 350 metres in either submission order.
               Offer 2, 4 and 8 samples per pixel for multisample anti-aliasing,
               defaulting to 4. Limit the effective setting to device support.
               Reject other requests without changing the current setting.
               Average sample colours and pick the nearest covered sample's ID
               without averaging IDs. Preserve these rules across resizes and
               sample changes, including partial coverage against the grid.
               Where the shader can read the full sample mask in one word,
               skip lighting for fragments with no covered samples.
               Interpolate registered vertex RGB multipliers, unlit weights and
               opacity. Blend translucent layers back to front over opaque geometry.
               Submit each consecutive run of sorted triangles from one instance
               as one draw and expose the translucent draw count per frame.
               Allow runtime waves to displace translucent surfaces and scroll their detail independently.
               Lit translucent surfaces shall reflect the studio sky with viewing angle.
               An optional water detail layer shall combine filtered wave slopes
               at multiple scales and fade into the authored horizon colour.
               A positive shore depth on translucent water shall fade its
               coverage against nearby opaque geometry in metres, preserving
               full coverage in deep water. Zero disables the fade.
               Optional whitewater shall churn shallow contacts and form
               animated downstream eddies behind up to eight circular
               obstacles. Reverse wakes with current and fade at slack flow.
               Zero opacity shall leave colour, depth and picking unchanged.
               Defaults shall preserve the opaque lit material.
               Filter mapped colour, relief, roughness and metal response across
               viewing distances. Detail shall follow the mesh under transforms
               without changing silhouettes, shadow geometry or picking.
               A registered sky layer shall show a single sun aligned with the
               directional light from any eye position. Cloud cover on sky layers shall
               range from zero (clear) to one (obscured sun, reduced direct
               light, increased diffuse fill and distance haze with a sky-specific dry range). Runtime sky
               weather shall animate rain in front of visible surfaces and
               change gloss and diffuse response only on opted-in wet layers
               independently of rainfall. On selected wet layers show pools
               on shallow slopes as water accumulates. Animate local splash
               highlights and expanding ripples only in rain. Preserve picking
               and dry defaults.
               A local half-metre rain grid shall conserve water between
               neighbours, move it down hydraulic gradients and subtract
               configured losses without negative depths. Overhead cover
               shall reject rain below it while leaving its top exposed.
               A porous canopy shall initially transmit 40 percent of rain,
               store at most 0.6 mm and release it gradually. Solid cover
               takes precedence for listeners and rain rendering.
               Opted-in foliage shall discard colour alpha below 0.5
               for visibility, shadows and picking. Wind shall bend leaf
               tips with fixed roots and leave other layers unchanged.
               Material libraries shall
               support reduced exterior diffuse fill independently of direct light.
               Apply optional smooth horizontal distance falloff to foliage coverage in all passes without affecting other materials.
               Use complementary pixel coverage during surface replacement in material, visibility and shadow passes, retaining picking identity.
               Switched lenses and fixed downlights shall share one output fraction. Evaluate lights at the receiver beyond the dynamic shadow set without changing their energy when the camera moves.
               A night factor of one suppresses the solar disc and directional sunlight while retaining local lights. A light with a cone half-angle below 90 degrees illuminates only its local negative Z cone.
               Retroreflective vertices shall return more point light towards its source than off axis without adding emission.
               Selected finishes shall reflect a registered panoramic environment
               with roughness filtering and visible screen-space geometry.
               The shared renderer shall filter and blend cascaded shadow maps
               for the directional light. Opaque lit geometry shall cast shadows
               even outside the camera view. Screen-space ambient occlusion
               shall attenuate ambient fill near solid contacts without
               dimming direct lighting, unlit colours or the background.
               Each of the first eight visible point lights shall cast shadows
               in all directions, including from off-camera opaque lit geometry.
               Moving a light or a blocker shall update visibility. A blocker
               shall attenuate only the lights it occludes. Translucent and
               fully unlit triangles shall transmit directional and point light.
               Each shadow view shall exclude solid mesh bounds wholly outside
               any of its clip planes. Reuse the depth of an unchanged view
               when neither the previous nor the current bounds of any changed
               caster intersect it, including additions and removals.
               Registered interiors shall support baked indirect light, box-projected
               reflections with screen-space hits and distance extinction. Blend daylight
               into fill, reflected radiance and haze as openings move.
               Filter haze over the sampled path so camera motion past a bright
               opening changes scattered light continuously.
               A per-texel ceiling transition shall blend exterior light, including
               shadowed sunlight, into interior shading as a surface descends
               through an opening. Solid ceilings shall retain their original response.
               Between explicitly linked stacked interiors, interpolate lighting
               across the vertical gap within their common footprint. Reject
               missing, overlapping or upward links. Unlinked gaps remain outside.
               Lighting shall preserve picking identity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R08";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R09> interaction {
        subject system : Orion;
        doc /* Start empty. Support create, select, transform, configure components,
               navigate, undo, save and preview from an interactive desktop editor.
               Allow sample selection at launch and in the View menu. Apply it
               to the viewport and model captures without modifying the project. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R09";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R10> standalone {
        subject system : Orion;
        doc /* A player shall open an authored file and use the same modules,
               fixed-step simulation and renderer without loading editor UI.
               Both hosts shall play optional ambient loops during Play, pause them with simulation and tolerate unavailable audio.
               Mix visible entity loops with global ambience, preserving independent
               playback positions and bounding the summed output.
               Play overlapping sound cues once, preserving the spacing of
               fixed-tick events received in one frame. Clear them on stop.
               Smooth changes to ambient gain, playback rate and high-frequency content without restarting playback.
               Scale individual finite cues before mixing. Deliver complete native float
               samples to either host regardless of device buffer alignment. Silence a
               partial-sample buffer without advancing playback.
               Accept the same sample selection at launch as the editor.
               Keep text input disabled so held WASD movement keys do not
               invoke character selection. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R10";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R11> worldSystems {
        subject system : Orion;
        doc /* Each play session shall own its system state. World systems may create and
               erase entities before each fixed tick. New behaviours shall run that tick.
               Removed entities shall receive no subsequent updates. Deliver seven
               numbered action presses once on the next fixed tick, including short
               frames. Share runtime aperture fractions with behaviours after system
               updates. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R11";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R20> flightMotion {
        subject system : Orion;
        doc /* Provide fixed-step animation cues, eased transitions, continuous straight
               and banked flight legs with climb rates and level tracking cameras. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R20";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R21> payloadMotion {
        subject system : Orion;
        doc /* Released objects shall preserve their world pose, inherit velocity and fall
               independently under gravity. Water entry shall trigger one drifting splash
               on a moving wave surface. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R21";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R22> bipedMotion {
        subject system : Orion;
        doc /* Provide heading-relative walking and articulated biped motion. Report the
               landing position once per completed jointed step. Jointed bipeds shall bend
               elbows and knees and step according to resolved displacement, keeping the
               supporting foot level and stationary on a flat floor throughout its stance.
               At running speed, lengthen forward strides, lean into the run, flex the
               elbows and allow brief airborne phases. Limit vertical body oscillation on
               runs and inclines. On stair flights, plant each foot independently on
               discrete treads. At fast stair speeds, take two treads per step where reach
               and remaining travel permit. Keep the walking viewpoint on the continuous
               incline. Retain level strides on approach until the step onto the flight.
               Keep swing motion continuous and stance reach bounded when switching
               between straight and diagonal travel. Bound foot twist during sustained
               moving turns. When turning in place, alternate small steps while keeping
               the supporting shoe fixed, then settle both soles without translating the
               walker. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R22";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R23> cameraFollow {
        subject system : Orion;
        doc /* A switchable follow camera shall preserve the walker pose when obstructed.
               Limit follow distance for headroom and rising stairs behind the walker
               without changing the requested pitch. Support rate-limited follow yaw with
               immediate reversal and optional exponential smoothing of bounded input.
               Decay to rest without queuing excess yaw. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R23";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R24> surfaceClearance {
        subject system : Orion;
        doc /* Projects shall compose floor obstacles and stair flights. Walking queries
               shall account for finite rail thickness on stairs and at landing entries
               and detect contact between a circular walker and a convex obstacle outline.
               */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R24";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R25> doorAndLift {
        subject system : Orion;
        doc /* Projects shall compose sliding doors and passenger lifts. A hinged door
               shall respond to proximity with distinct opening and closing distances and
               pause before contact. A multi-stop lift shall move one leg per request,
               reverse in transit, protect intermediate wells and preserve rider clearance
               at each stop. Reversible drives shall pause at obstructions and carry
               riders without allowing entry into an open shaft. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R25";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R26> walkerDynamics {
        subject system : Orion;
        doc /* Sweep a circular walker against finite walls and posts within body height.
               Stop at the first contact and slide along it. Integrate unsupported descent
               under gravity in fixed ticks and stop on the supporting floor.
               Provide critically damped visual step motion, settling faster at running
               speed without changing physical support or adding oscillation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R26";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R27> walkerJump {
        subject system : Orion;
        doc /* Accept one positive finite launch speed per grounded interval.
               Integrate ascent and descent at 9.81 metres per second squared.
               Stop ascent at a supplied clearance limit, reject airborne
               relaunch and restore grounded state on contact with support. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R27";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R28> vehicleMotion {
        subject system : Orion;
        doc /* Integrate signed speed and a steering angle at 60 Hz using a
               bicycle model. Bound forward and reverse speed, brake to rest
               before reversing, centre released steering and account for
               surface grip, rolling resistance and longitudinal grade.
               Stationary vehicles shall not pivot. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R28";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R29> fourWheelDynamics {
        subject system : Orion;
        doc /* At 60 Hz resolve four nonnegative tyre loads from independent
               road heights and damped suspension. Transfer load under braking
               and cornering. Limit combined longitudinal and lateral force by
               each contact's grip and load. Apply surface resistance per tyre and proportional braking. Let traction and drag determine forward top speed.
               Integrate lateral speed, yaw rate,
               heave, pitch and roll. Track independent steering and rotation.
               Reject invalid contact input before changing state. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R29";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R30> vehicleImpact {
        subject system : Orion;
        doc /* Resolve closing planar contacts against fixed surfaces or another
               car. Apply normal restitution and limited tangential friction
               at the contact, conserving pair momentum. Off-centre forces
               shall affect yaw. Ignore separating contacts and reject invalid
               contact geometry without mutation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R30";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R31> mechanicalDamage {
        subject system : Orion;
        doc /* Accumulate bounded drivetrain, steering and brake wear from
               dissipated impact energy above a low-speed threshold. Reduce
               propulsion, steering authority and braking as damage increases.
               Repair shall restore baseline performance. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R31";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R35> deckSupport {
        subject system : Orion;
        doc /* For walkers and tyres, interpolate finite deck elevations only
               between end planes and inside the supplied edge clearance.
               Support the outside wedge of consecutive spans meeting at
               one elevation. Reject unreachable levels and open gaps. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R35";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R34> geometryValidation {
        subject system : Orion;
        doc /* Record repairs, confirmed observations, review items and errors
               with local coordinates in JSON. Export unresolved findings separately in CSV. Reject imports
               with blocked routes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R34";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R54> trafficCalming {
        subject system : Orion;
        doc /* Fit a continuous single-lane throat between two wider through approaches. Resolve priority against the source direction and keep missing priority unknown. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R54";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R55> informalCrossing {
        subject system : Orion;
        doc /* Model dropped kerbs with a flush edge, a sloping approach and lateral tapers. Select a crossing inside a narrowing with explicit access or bilateral walking evidence. Suppress conflicting and obstructed sites. Check protective bollards against the supplied kerb distance at all four corners. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R55";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R56> calmingValidation {
        subject system : Orion;
        doc /* Verify clear travel, approach control direction, one yielding approach and an unobstructed opening. Report missing controls and reject blocked travel. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R56";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R51> boundaryContext {
        subject system : Orion;
        doc /* Select shared edges between qualifying plots with matching land use and required building support. Keep unshared fronts and excluded sites open. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R51";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R52> boundaryAccess {
        subject system : Orion;
        doc /* Fit paired entrance posts and folded gate leaves outside travel corridors. Blend panel ends towards surveyed neighbours within the supplied transition distance. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R52";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R53> boundaryValidation {
        subject system : Orion;
        doc /* Clip context runs to exclusions, suppress fragments and reject conflicting or malformed generated panels. Report adjustments and unresolved sites in local metres. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R53";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R49> crossingInference {
        subject system : Orion;
        doc /* Identify stand-alone pedestrian signals using explicit evidence or opposing approaches with aligned walking access on both sides. Suppress inference near conflicting controls and report unexplained signals. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R49";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R50> crossingLayout {
        subject system : Orion;
        doc /* Fit two transverse rows and two flush landings across a clear carriageway. Reject obstructed or incomplete crossings and report missing controls at the site. Fit explicit signal islands with clear running lanes and a flush gap between raised ends. Fit mapped or inferred unmarked refuges only with connected transverse paths, clear traffic lanes and a flush central opening. Preserve both carriageways at an existing splitter island. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R50";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R46> parcelNetwork {
        subject system : Orion;
        doc /* Clip original parcel rings to the supplied extent, node shared edges once and retain holes without adding crop edges. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R46";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R47> boundaryEvidence {
        subject system : Orion;
        doc /* Prefer mapped features and retain sustained narrow vegetation or crown sequences only with independent vegetation support. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R47";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R48> boundaryClearance {
        subject system : Orion;
        doc /* Keep obstacles and access openings free, bound panel length, report corrections and flag incompatible mapped alignments. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R48";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R45> roadControls {
        subject system : Orion;
        doc /* Split centreline geometry at shared vertices. Resolve incoming
               and outgoing station directions, turn sense and equal-width
               transverse bands within a supplied width range. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R45";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R44> roadsideLayout {
        subject system : Orion;
        doc /* Fit supplied dash lengths, gaps and widths in metres. Follow connected alternating lane allocations with a continuous separator and taper across the change of direction.
               Continue the separator to the island tip at matched one-way forks. Audit shared junctions and way joins for lane count and width discontinuities. Carry each matched directional lane group from the full stem width to the divided arms across overlapping approach segments.
               Offset paired strokes symmetrically and distribute markers across connected spans within supplied pitch limits.
               Derive signed lane centres from ordered widths and align them with the constructed deck axis within its span. Orient transverse markings and roadside offsets using the
               travel direction. Group opposing centreline links through vertices with exactly two
               neighbours. Split the group at branches. Trace shared approaches through uniquely connected
               sections to a separate incoming lane before placing a stop.
               Preserve ordinary arms and reject branches or conflicting controls.
               Follow the fitted kerb at a widened corner. Fit ordinary estimated posts inside the rear edge of adjacent footways with project-supplied base and clear widths. Validate rounded furniture bases and pedestrian clearance before export. Space posts deterministically, excluding
               junctions, obstructions and conflicting placements. Split mapped
               rails at exclusions and bound panel length by the supplied pitch. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R44";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R36> geometrySections {
        subject system : Orion;
        doc /* Respect explicit lane widths and report conflicting dimensions.
               Infer missing shared deck and approach widths from connectivity and
               supplied profiles. End approach surfaces at decks over crossing
               roads. At a shared junction stop a wider side road at the
               through centreline when opposing arms cover its full end.
               Extend matching split carriageway edges to meet their one-way arms.
               Fit roadside walks to supplied urban areas with building support and preserve separately mapped paths. Partition path finishes at every width within the available ground footprint, respecting mapped surfaces before estimates.
               Fit tangent arcs at angular joins of distinct road surfaces only where raised paving supports the full return.
               Protect closed roundabout islands from connected approach caps and inferred footways. Distinguish paths entering the island interior from those ending on the carriageway.
               Preserve round ends at unconnected roads and unsupported joins. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R36";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R37> geometryProfiles {
        subject system : Orion;
        doc /* Measure longitudinal grade, crossfall and vertical curvature on the
               stored road surface. Report the worst excess of each supplied limit
               per clipped stretch. Refine isolated errors on unprotected road
               samples without introducing new violations. Retain sustained
               survey grades and distinguish corroboration from repair.
               Fit neighbouring constraints together within the same 20 cm
               movement budget. Confirm noisy inclines only with a sustained
               matching survey trend. Where both surfaces exceed the limit
               throughout a run of at least three stations, allow up to
               40 cm of accumulated rise disagreement and require consistent
               direction and comparable slopes. Wider fits must share the
               original movement and incidental grade limits. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R37";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R38> geometryGrades {
        subject system : Orion;
        doc /* Compare metre edges before grading and after centimetre rounding.
               Preserve steady grades, protected samples and previously compliant
               cells. Correct abrupt banks only with neighbouring road support.
               Report steep cells and counts touching protected samples. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R38";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R39> geometryWalls {
        subject system : Orion;
        doc /* Reconcile steep road edges with mapped widths and lower footprints.
               Restrict wall adjustments to one metre from a wall and towards a
               supported road profile. Preserve foundations, building interiors and
               hard exclusions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R39";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R40> geometryDecks {
        subject system : Orion;
        doc /* Check deck grades independently of bare earth. Restore connected
               approaches only with survey support. Reject railing returns
               only when a continuous lower surface supports the deck. Report
               unresolved deck grades and approach steps. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R40";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R41> geometryUnderpasses {
        subject system : Orion;
        doc /* Reconstruct lower carriageways across adjacent spans from consistent
               approaches. Preserve steady slopes and protected samples. Report
               crossings without reliable anchors. Follow a unique aligned
               continuation of equal width across a split lower road. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R41";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R42> geometryBuildings {
        subject system : Orion;
        doc /* Repair invalid polygons and partition overlapping wall strips and
               minor flat roof intrusions without losing exterior coverage.
               Preserve passage roofs while clearing the supplied walk
               widths through portals and aligned approaches. Retain measured
               overhead links across walks at shared passage walls. Clear connected pavement corners where a wall
               enters a running lane at a shared junction. On other
               edges require low ground-relative samples before trimming.
               Report ambiguous conflicts and preserve unsupported walls.
               Report ambiguous overlaps and unsupported
               foundations. Match project facade classes to a unique covering
               footprint or mutual majority overlap. Reject conflicting classes.
               Fit whole bays and at most one approach-facing entrance.
               Preserve an authored station on a retained majority of the
               same directed wall. Reject reversed and displaced walls.
               For classified owners select a unique name from the strongest
               compatible evidence. Leave ambiguous names unresolved.
               For separate tenants fit disjoint frontage intervals to uniquely
               supported exterior walls with clear approaches. Reject crowded
               or ambiguous placements without labelling nearby buildings. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R42";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R43> geometryTrees {
        subject system : Orion;
        doc /* Reject obstructed or duplicate inferred trees. Report uncertain
               crown heights at the corresponding survey coordinates. Retain
               tall crowns with independent vegetation and local canopy
               support as corroborated observations, separate from repairs.
               At a canopy edge require contiguous returns on the same
               terrain level and a supported summit. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R43";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R33> featureImport {
        subject system : Orion;
        doc /* Prepare offline building and vegetation geometry for playback.
               Reconcile duplicate outlines and route clearance, keep covered
               passages open beneath continuous roofs, and fit pitched, flat,
               connected and stepped roofs from metre-grid elevations.
               Divide simple pitched rows into exterior wall runs and paired
               roof sections only with distinct sites and transverse plot joins.
               Select at most one exterior eave facing a supplied approach.
               Refine pitch only with consistent returns on both slopes.
               Preserve the ridge unless sustained returns support a step.
               Choose crown peaks using project evidence and exclusions,
               enforce seven metre spacing for additional trees and omit
               protected hedge samples. Preserve local east and south axes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R33";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R32> terrainImport {
        subject system : Orion;
        doc /* Provide optional offline preparation of project terrain for playback.
               Mosaic aligned north-up metre rasters into a requested extent,
               rejecting incompatible grids and missing coverage. Fit road
               elevations from centreline profiles while preserving constant
               grades, protected cells and terrain beyond the three metre margin.
               Blend intersecting roads independently of input order. Continue the deck plane across each supplied approach strip on the terrain triangles within the specified tolerance. Reject incompatible locked heights. Keep free terrain beneath deck planes during grading.
               Fit all corners supporting coarse road triangles before blending
               into bordering terrain. Relax crossfall across supplied road sections and abrupt
               changes of grade before
               limiting edge rise on these triangles without moving protected
               vertices or modifying disconnected terrain. Audit rounded terrain
               triangles for edge rise, grade, crossfall, change in grade and tyre support
               along supplied axes. Report peaks and contiguous violations
               in the project coordinate frame without modifying heights.
               On request, adjust only free road vertices within a supplied
               budget. Recheck centimetre-rounded proposals and accept only
               repairs resolving violations without new or worse breaches.
               Fit pedestrian paths on the same terrain triangles without
               tyre constraints. Retain protected corners and steady climbs.
               Resolve lane widths and boundaries from project profiles
               and mapped dimensions. Fit crossfall independently from
               longitudinal slopes and smooth abrupt grade changes while
               preserving constant climbs and endpoint elevations. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R32";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }

    requirement <R12> modelProtocol {
        subject system : Orion;
        doc /* Opt-in stdio JSON-RPC shall identify the server as orion,
               negotiate MCP, advertise schemas, ignore
               notifications and recover after bad input. Only known tools may execute. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R12";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R13> modelEditing {
        subject system : Orion;
        doc /* Inspect the current document and registered components. Stage up to 64
               edits as one undoable transaction. Dry runs, invalid, busy and stale
               requests shall leave authoring data and history unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R13";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R14> modelPreview {
        subject system : Orion;
        doc /* The model may select and frame a view, drive the same preview with bounded
               fixed steps, movement, look, fast input and seven one-shot actions, inspect runtime state and
               stop without altering the draft. Edits during preview shall fail. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R14";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R15> modelHost {
        subject system : Orion;
        doc /* Serve calls on the host thread. Return a rendered PNG via MCP and
               restrict persistence to an explicit launch project. No model-supplied
               file path, command or executable code shall be accepted as an operation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R15";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R16> clientLaunch {
        subject system : Orion;
        doc /* The optional local launcher shall supply a client with a session-only
               stdio configuration for its sibling editor and at most one .world path.
               It shall not install a global server configuration. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R16";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R18> mouseLook {
        subject system : Orion;
        doc /* Both desktop hosts shall capture the mouse for a requesting active
               camera during focused Play. Motion shall turn the view without a
               button. Release on pause, stop or loss of focus and discard stale
               motion. Both hosts shall forward number keys 1 through 7 once per press
               during focused Play, ignoring auto-repeat. Leave other projects and authoring navigation unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R18";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    requirement <R19> sourceChecks {
        subject system : Orion;
        doc /* The top-level build shall check first-party C++ sources and report
               violations by file and line. Named types and functions shall have
               a Doxygen summary, details and documentation of each template
               parameter, argument and returned value where applicable.
               Require explicit types except for obvious typed initializers,
               iterators, structured bindings and lambda closures.
               Embedded consumers shall have no build-time checking dependency. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R19";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy sourceChecks by editor;
    assert satisfy mouseLook by editor;
    assert satisfy clientLaunch by editor;
    assert satisfy modelProtocol by editor;
    assert satisfy modelEditing by editor;
    assert satisfy modelPreview by editor;
    assert satisfy modelHost by editor;
    assert satisfy worldSystems by player;
    assert satisfy flightMotion by player;
    assert satisfy payloadMotion by player;
    assert satisfy bipedMotion by player;
    assert satisfy cameraFollow by player;
    assert satisfy surfaceClearance by player;
    assert satisfy doorAndLift by player;
    assert satisfy walkerDynamics by player;
    assert satisfy walkerJump by player;
    assert satisfy vehicleMotion by player;
    assert satisfy fourWheelDynamics by player;
    assert satisfy vehicleImpact by player;
    assert satisfy deckSupport by player;
    assert satisfy geometryValidation by player;
    assert satisfy trafficCalming by player;
    assert satisfy informalCrossing by player;
    assert satisfy calmingValidation by player;
    assert satisfy boundaryContext by player;
    assert satisfy boundaryAccess by player;
    assert satisfy boundaryValidation by player;
    assert satisfy crossingInference by player;
    assert satisfy crossingLayout by player;
    assert satisfy parcelNetwork by player;
    assert satisfy boundaryEvidence by player;
    assert satisfy boundaryClearance by player;
    assert satisfy roadControls by player;
    assert satisfy roadsideLayout by player;
    assert satisfy geometrySections by player;
    assert satisfy geometryProfiles by player;
    assert satisfy geometryGrades by player;
    assert satisfy geometryWalls by player;
    assert satisfy geometryDecks by player;
    assert satisfy geometryUnderpasses by player;
    assert satisfy geometryBuildings by player;
    assert satisfy geometryTrees by player;
    assert satisfy featureImport by player;
    assert satisfy terrainImport by player;
    assert satisfy mechanicalDamage by player;
    assert satisfy hierarchy by editor;
    assert satisfy edits by editor;
    assert satisfy modules by editor;
    assert satisfy simulation by editor;
    assert satisfy assets by editor;
    assert satisfy persistence by editor;
    assert satisfy extraction by player;
    assert satisfy raster by player;
    assert satisfy interaction by editor;
    assert satisfy standalone by player;

    verification def DeckSupport {
        subject sut : Orion;
        doc /* Probe both approaches, bends, separated levels and disconnected spans. */
        objective { verify deckSupport; }
        @VerificationTrace {
            requirementId = "R35";
            subsystem = "deckSupport";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Deck interpolation stays between endpoint elevations on the supported span.";
            smtProof = "verification/smt/R35.py";
            component = "src/orion/Navigation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def GeometryValidation {
        subject sut : Orion;
        doc /* Check confirmation and review exports, route rejection and
               successful recovery. */
        objective { verify geometryValidation; }
        @VerificationTrace {
            requirementId = "R34";
            subsystem = "geometryValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Blocked routes prevent publication even when all other findings are advisory.";
            smtProof = "verification/smt/R34.py";
            component = "tools/orion_validation.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def TrafficCalming {
        subject sut : Orion;
        doc /* Check tapered widths, reversal, ambiguous joins and short throats. */
        objective { verify trafficCalming; }
        @VerificationTrace {
            requirementId = "R54";
            subsystem = "trafficCalming";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Reversing the source direction exchanges priority sides and preserves unknown priority.";
            smtProof = "verification/smt/R54.py";
            component = "tools/orion_calming.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def InformalCrossing {
        subject sut : Orion;
        doc /* Check ramp and warning strip geometry, pedestrian links, contextual support, absent and prohibited access. */
        objective { verify informalCrossing; }
        @VerificationTrace {
            requirementId = "R55";
            subsystem = "informalCrossing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A tapered kerb joins full pavement height to a flush landing without overshoot.";
            smtProof = "verification/smt/R55.py";
            component = "tools/orion_crossings.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def CalmingValidation {
        subject sut : Orion;
        doc /* Exercise failed travel clearance, missing and reversed controls, and recovery. */
        objective { verify calmingValidation; }
        @VerificationTrace {
            requirementId = "R56";
            subsystem = "calmingValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A valid narrowing has exactly one yielding end and a clear opening.";
            smtProof = "verification/smt/R56.py";
            component = "tools/orion_validation.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def BoundaryContext {
        subject sut : Orion;
        doc /* Check mixed uses, missing buildings, adjacent fields and unsupported edges. */
        objective { verify boundaryContext; }
        @VerificationTrace {
            requirementId = "R51";
            subsystem = "boundaryContext";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Unshared or excluded plots cannot produce a context divider.";
            smtProof = "verification/smt/R51.py";
            component = "tools/orion_boundaries.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def BoundaryAccess {
        subject sut : Orion;
        doc /* Check approach orientation, clear passage, transitions, fallback posts and rejected entrances. */
        objective { verify boundaryAccess; }
        @VerificationTrace {
            requirementId = "R52";
            subsystem = "boundaryAccess";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A linear panel transition stays between the two surveyed end heights.";
            smtProof = "verification/smt/R52.py";
            component = "tools/orion_boundaries.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def BoundaryValidation {
        subject sut : Orion;
        doc /* Check blocked routes, duplicate candidates, height bounds, rejected geometry and recovery. */
        objective { verify boundaryValidation; }
        @VerificationTrace {
            requirementId = "R53";
            subsystem = "boundaryValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Clipping a boundary at an exclusion preserves only disjoint qualifying fragments.";
            smtProof = "verification/smt/R53.py";
            component = "tools/orion_validation.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def CrossingInference {
        subject sut : Orion;
        doc /* Check split roads, missing links, contrary evidence and competing controls. */
        objective { verify crossingInference; }
        @VerificationTrace {
            requirementId = "R49";
            subsystem = "crossingInference";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Conflicting controls veto an otherwise inferred pedestrian signal.";
            smtProof = "verification/smt/R49.py";
            component = "tools/orion_crossings.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def CrossingLayout {
        subject sut : Orion;
        doc /* Check rotation, width, clearance, failed placements and recovery. Test split road and path links, blocked islands and narrow lanes. */
        objective { verify crossingLayout; }
        @VerificationTrace {
            requirementId = "R50";
            subsystem = "crossingLayout";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A centred island with sufficient carriageway width preserves both lane clearances.";
            smtProof = "verification/smt/R50.py";
            component = "tools/orion_crossings.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def ParcelNetwork {
        subject sut : Orion;
        doc /* Test reversed neighbours, inner rings, crop limits and rejected geometry. */
        objective { verify parcelNetwork; }
        @VerificationTrace {
            requirementId = "R46";
            subsystem = "parcelNetwork";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Clipping an existing parcel edge cannot create length outside the crop interval.";
            smtProof = "verification/smt/R46.py";
            component = "tools/orion_plots.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def BoundaryEvidence {
        subject sut : Orion;
        doc /* Check ground-relative height, unsupported returns and mapped precedence. */
        objective { verify boundaryEvidence; }
        @VerificationTrace {
            requirementId = "R47";
            subsystem = "boundaryEvidence";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Inferred vegetation needs independent support and cannot override a mapped boundary.";
            smtProof = "verification/smt/R47.py";
            component = "tools/orion_boundaries.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def BoundaryClearance {
        subject sut : Orion;
        doc /* Check blocked segments, duplication, contradictory features and recovery. */
        objective { verify boundaryClearance; }
        @VerificationTrace {
            requirementId = "R48";
            subsystem = "boundaryClearance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Ceiling division of a run into panels respects the maximum panel length.";
            smtProof = "verification/smt/R48.py";
            component = "tools/orion_boundaries.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def RoadControls {
        subject sut : Orion;
        doc /* Check internal and terminal nodes, reversed approaches,
               left and right turns, band pitch and infeasible widths. */
        objective { verify roadControls; }
        @VerificationTrace {
            requirementId = "R45";
            subsystem = "roadControls";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Reversing a directed road swaps turn sense at fixed outgoing direction.";
            smtProof = "verification/smt/R45.py";
            component = "tools/orion_roadside.py, tools/orion_roadside_items.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def RoadsideLayout {
        subject sut : Orion;
        doc /* Check shared lane groups, split and reversed shared approaches, ambiguous stops, rear-edge placement, rejected obstructing posts, rounded bases, narrow paths, pitch, lane centres on single and divided bends, deck alignment and crossing exclusions, reversed and split passing lanes, paired strokes and marker pitch, island tips, two-way forks, both ends of a splitter, through lane discontinuities, curved forks with unequal branch widths and rejected ambiguous splits, ambiguous junctions, rail gaps, clearances and invalid dimensions. */
        objective { verify roadsideLayout; }
        @VerificationTrace {
            requirementId = "R44";
            subsystem = "roadsideLayout";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A repeated dash and gap pattern preserves the specified clear interval.";
            smtProof = "verification/smt/R44.py";
            component = "tools/orion_roadside.py, tools/orion_roadside_items.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometrySections {
        subject sut : Orion;
        doc /* Check mapped widths, shared approaches and asphalt extents at
               urban and rural frontages, narrow path finishes, supported and constrained kerb returns, matched and ambiguous forks, crossings, closed and incomplete rings, island path evidence, split through roads, bends and dead ends. */
        objective { verify geometrySections; }
        @VerificationTrace {
            requirementId = "R36";
            subsystem = "geometrySections";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A symmetric width adjustment preserves the centreline of a connected approach.";
            smtProof = "verification/smt/R36.py";
            component = "tools/orion_roads.py, tools/orion_roads_mesh.py, tools/orion_geography.py, tools/orion_geography_mesh.py, tools/orion_geography_io.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryProfiles {
        subject sut : Orion;
        doc /* Check coupled corrections, wider road support, protected hills,
               noisy grades and accumulated drift on climbs and descents. */
        objective { verify geometryProfiles; }
        @VerificationTrace {
            requirementId = "R37";
            subsystem = "geometryProfiles";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The centred second difference vanishes on a constant road grade.";
            smtProof = "verification/smt/R37.py";
            component = "tools/orion_roads.py, tools/orion_roads_mesh.py, tools/orion_geography.py, tools/orion_geography_mesh.py, tools/orion_geography_io.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryGrades {
        subject sut : Orion;
        doc /* Check climbs, descents, bank support, perimeter rounding and
               protected cells. */
        objective { verify geometryGrades; }
        @VerificationTrace {
            requirementId = "R38";
            subsystem = "geometryGrades";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Centimetre rounding changes a measured height difference by at most one centimetre.";
            smtProof = "verification/smt/R38.py";
            component = "tools/orion_roads.py, tools/orion_roads_mesh.py, tools/orion_geography.py, tools/orion_geography_mesh.py, tools/orion_geography_io.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryWalls {
        subject sut : Orion;
        doc /* Vary road width, wall height and exclusions beside a sloping road.
               */
        objective { verify geometryWalls; }
        @VerificationTrace {
            requirementId = "R39";
            subsystem = "geometryWalls";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Roadside wall correction cannot move protected cells or samples beyond one metre.";
            smtProof = "verification/smt/R39.py";
            component = "tools/orion_roads.py, tools/orion_roads_mesh.py, tools/orion_geography.py, tools/orion_geography_mesh.py, tools/orion_geography_io.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryDecks {
        subject sut : Orion;
        doc /* Check rail returns, steps, uncertain joins, malformed spans and
               sustained deck inclines. */
        objective { verify geometryDecks; }
        @VerificationTrace {
            requirementId = "R40";
            subsystem = "geometryDecks";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A continuous sampled lower route is necessary for suppressing a deck railing return.";
            smtProof = "verification/smt/R40.py";
            component = "tools/orion_bridges.py, tools/orion_bridges_geom.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryUnderpasses {
        subject sut : Orion;
        doc /* Check split and branching roads, skew spans, lower road isolation,
               insufficient separation and survey edges. */
        objective { verify geometryUnderpasses; }
        @VerificationTrace {
            requirementId = "R41";
            subsystem = "geometryUnderpasses";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Interpolation between matching approach anchors reproduces the through grade.";
            smtProof = "verification/smt/R41.py";
            component = "tools/orion_subways.py, include/orion/Underpass.h";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryBuildings {
        subject sut : Orion;
        doc /* Check walking clearance, junction corners, unchanged high returns, polygon repair, cap coverage, passage protection, overlaps and
               foundation gaps, ambiguous uses, conflicting names, tenant separation and access-facing bays. */
        objective { verify geometryBuildings; }
        @VerificationTrace {
            requirementId = "R42";
            subsystem = "geometryBuildings";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Partition of overlapping wall intervals preserves union length.";
            smtProof = "verification/smt/R42.py";
            component = "tools/orion_buildings.py, tools/orion_roofs.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def GeometryTrees {
        subject sut : Orion;
        doc /* Check connected canopy edges, repeated, unsupported and
               unusually tall crown samples. */
        objective { verify geometryTrees; }
        @VerificationTrace {
            requirementId = "R43";
            subsystem = "geometryTrees";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A tall crown without independent corroboration cannot become a confirmed observation.";
            smtProof = "verification/smt/R43.py";
            component = "tools/orion_vegetation.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def FeatureImport {
        subject sut : Orion;
        doc /* Check synthetic overlaps, passages, height fallback, roof
               geometry, supported and ambiguous plot divisions, crown selection, spacing and hedge exclusions. */
        objective { verify featureImport; }
        @VerificationTrace {
            requirementId = "R33";
            subsystem = "featureImport";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Symmetric roof planes partition the cross-section and meet at the specified ridge height.";
            smtProof = "verification/smt/R33.py";
            component = "tools/orion_buildings.py, tools/orion_roofs.py, tools/orion_vegetation.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def TerrainImport {
        subject sut : Orion;
        doc /* Check synthetic cropped tiles, registration, gaps, slope,
               lane sections, crossfall, curvature, isolated height errors, exclusions,
               junctions, skewed deck seats, protected underpasses, deck protrusions, sloping verges, fixed coarse-grid edges, offset
               origins, smooth inclines, path banks, tyre support failures, bounded repairs
               and rejection of protected or infeasible changes. */
        objective { verify terrainImport; }
        @VerificationTrace {
            requirementId = "R32";
            subsystem = "terrainImport";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Weighted blending of two coincident road grades preserves their common height.";
            smtProof = "verification/smt/R32.py";
            component = "tools/orion_geography.py, tools/orion_geography_mesh.py, tools/orion_geography_io.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def SourceChecks {
        subject sut : Orion;
        doc /* Build isolated fixtures with missing and incomplete contracts
               and ambiguous type deduction. Check diagnostics, permitted
               initializers and repair on a subsequent build. Ignore examples
               inside comments and string literals. */
        objective { verify sourceChecks; }
        @VerificationTrace {
            requirementId = "R19";
            subsystem = "sourceChecks";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Missing parameter documentation prevents a declaration from passing the source gate.";
            smtProof = "verification/smt/R19.py";
            component = "cmake/CheckSource.py, cmake/SourceChecks.cmake";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def MouseLook {
        subject sut : Orion;
        doc /* Check button-free motion and its consumption once per frame.
               Check all seven numbered actions, auto-repeat and lost focus.
               Exercise pause, resume, stop and focus transitions. Check that
               only a requesting visible runtime camera takes the pointer. */
        objective { verify mouseLook; }
        @VerificationTrace {
            requirementId = "R18";
            subsystem = "mouseLook";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Focus loss clears captured mouse movement before recapture.";
            smtProof = "verification/smt/R18.py";
            component = "include/orion/Desktop.h, include/orion/desktop/Desktop.h, src/orion/desktop/Desktop.cpp, include/orion/Simulation.h";
            runtimeTest = "tests/GraphicsTests.cpp";
        }
    }
    verification def ModelLaunch {
        subject sut : Orion;
        doc /* Check that the launcher selects its sibling editor, quotes paths
               correctly and rejects multiple projects or a file without the
               .world extension. */
        objective { verify clientLaunch; }
        @VerificationTrace {
            requirementId = "R16";
            subsystem = "clientLaunch";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Launcher argument validation allows at most one project.";
            smtProof = "verification/smt/R16.py";
            component = "tools/Codex.cpp, tools/Codex.h, tools/Settings.cpp";
            runtimeTest = "tests/ControlTests.cpp";
        }
    }
    verification def ModelProtocol {
        subject sut : Orion;
        doc /* Verify the orion server name, MCP negotiation and tool discovery. Send malformed,
               oversized and deeply nested messages, then check that the session
               still answers valid requests. */
        objective { verify modelProtocol; }
        @VerificationTrace {
            requirementId = "R12";
            subsystem = "modelProtocol";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Unknown tools cannot execute and notifications cannot produce replies.";
            smtProof = "verification/smt/R12.py";
            component = "include/orion/Control.h, include/orion/control/Control.h, src/orion/control/Control.cpp, src/orion/control/Schema.cpp";
            runtimeTest = "tests/ControlTests.cpp";
        }
    }
    verification def ModelEditing {
        subject sut : Orion;
        doc /* Undo 64 edits in one step and reject a 65th edit in the same batch.
               Check the complete candidate before publishing. Dry runs, busy
               or stale requests and invalid edits preserve the draft and history. */
        objective { verify modelEditing; }
        @VerificationTrace {
            requirementId = "R13";
            subsystem = "modelEditing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Rejected or dry-run edit batches cannot alter revision or history.";
            smtProof = "verification/smt/R13.py";
            component = "src/orion/control/Tools.cpp, src/orion/control/Tools.h";
            runtimeTest = "tests/ControlTests.cpp";
        }
    }
    verification def ModelPreview {
        subject sut : Orion;
        doc /* Select an entity and set the view. Check movement in world metres
               under a rotated and scaled parent. Resume the paused copy with
               Play and check that Stop leaves the authored transform intact.
               Accept action masks 0 through 127. Reject invalid look or action input and check one-shot delivery across stepped controls. */
        objective { verify modelPreview; }
        @VerificationTrace {
            requirementId = "R14";
            subsystem = "modelPreview";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Preview stepping and stopping preserve the authored draft.";
            smtProof = "verification/smt/R14.py";
            component = "editor/Capture.cpp, src/orion/control/Tools.cpp";
            runtimeTest = "tests/ControlTests.cpp";
        }
    }
    verification def ModelHost {
        subject sut : Orion;
        doc /* Compare rendered PNG captures before and after creating a mesh.
               Save to the launch project and reload it. Reject saves when the
               client supplies a path, the launch path is absent or the editor
               has switched projects. */
        objective { verify modelHost; }
        @VerificationTrace {
            requirementId = "R15";
            subsystem = "modelHost";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Successful persistence can target only the launch project.";
            smtProof = "verification/smt/R15.py";
            component = "editor/ModelChannel.cpp, editor/ModelChannel.h, src/orion/control/Control.cpp";
            runtimeTest = "tests/ControlTests.cpp";
        }
    }
    verification def WorldSystems {
        subject sut : Orion;
        doc /* Check registration order, same-tick creation and removal, parameter edits,
               session reset, seven action edges and aperture updates. */
        objective { verify worldSystems; }
        @VerificationTrace {
            requirementId = "R11";
            subsystem = "worldSystems";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A buffered action survives short frames and fires once on the next tick.";
            smtProof = "verification/smt/R11.py";
            component = "src/orion/Simulation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def FlightMotion {
        subject sut : Orion;
        doc /* Check cue boundaries, restart, transitions, path tangency, climb rates,
               banking and tracking offsets. */
        objective { verify flightMotion; }
        @VerificationTrace {
            requirementId = "R20";
            subsystem = "flightMotion";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The eased climb reaches the requested displacement with zero vertical speed at both endpoints.";
            smtProof = "verification/smt/R20.py";
            component = "include/orion/Motion.h, src/orion/Motion.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def PayloadMotion {
        subject sut : Orion;
        doc /* Check rejected releases, independent payloads, wave contact, splash drift
               and expiry. */
        objective { verify payloadMotion; }
        @VerificationTrace {
            requirementId = "R21";
            subsystem = "payloadMotion";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A descending payload produces at most one splash across consecutive submerged ticks.";
            smtProof = "verification/smt/R21.py";
            component = "include/orion/Motion.h, src/orion/Motion.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def BipedMotion {
        subject sut : Orion;
        doc /* Check heading, joint angles, footfall events, planted shoes, running
               cadence, turns, diagonal transitions, stair approaches and single or double
               tread contacts. */
        objective { verify bipedMotion; }
        @VerificationTrace {
            requirementId = "R22";
            subsystem = "bipedMotion";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Crossing a single stride boundary emits one landing and retains the residual phase.";
            smtProof = "verification/smt/R22.py";
            component = "include/orion/Character.h, src/orion/Character.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def CameraFollow {
        subject sut : Orion;
        doc /* Check headroom, stair sightlines, pitch preservation, bounded yaw, reversal
               and decay. */
        objective { verify cameraFollow; }
        @VerificationTrace {
            requirementId = "R23";
            subsystem = "cameraFollow";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Obstruction clipping shortens the camera arm without moving the walker.";
            smtProof = "verification/smt/R23.py";
            component = "include/orion/Character.h, src/orion/Character.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def SurfaceClearance {
        subject sut : Orion;
        doc /* Check rotated stairs, rail endpoints, lateral exits and convex edges and
               corners in either winding order. */
        objective { verify surfaceClearance; }
        @VerificationTrace {
            requirementId = "R24";
            subsystem = "surfaceClearance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A circular walker cannot pass through the finite thickness of a rail on its normal.";
            smtProof = "verification/smt/R24.py";
            component = "include/orion/Navigation.h, src/orion/Navigation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def DoorAndLift {
        subject sut : Orion;
        doc /* Check door hysteresis and obstruction, reversal, unequal lift intervals,
               intermediate starts, passenger clearance, shaft protection and disconnected
               legs. */
        objective { verify doorAndLift; }
        @VerificationTrace {
            requirementId = "R25";
            subsystem = "doorAndLift";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Distinct open and close thresholds prevent door chatter in the dead band.";
            smtProof = "verification/smt/R25.py";
            component = "include/orion/Navigation.h, src/orion/Navigation.cpp";
            runtimeTest = "tests/ComponentTests.cpp";
        }
    }
    verification def FourWheelDynamics {
        subject sut : Orion;
        doc /* Check static load, single-wheel disturbance and recovery,
               motorway acceleration, partial braking, braking distance, cornering, mixed grip, reset and invalid input. */
        objective { verify fourWheelDynamics; }
        @VerificationTrace {
            requirementId = "R29";
            subsystem = "fourWheelDynamics";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Scaling combined tyre demand to the friction circle bounds contact force.";
            smtProof = "verification/smt/R29.py";
            component = "include/orion/Vehicle.h, src/orion/Vehicle.cpp, src/orion/VehicleDynamics.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def VehicleMotion {
        subject sut : Orion;
        doc /* Check acceleration, braking, coasting, reverse, steering
               direction, traction, incline and reset. */
        objective { verify vehicleMotion; }
        @VerificationTrace {
            requirementId = "R28";
            subsystem = "vehicleMotion";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One braking tick preserves direction or reaches rest for either direction of travel.";
            smtProof = "verification/smt/R28.py";
            component = "include/orion/Navigation.h, src/orion/Navigation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def WalkerJump {
        subject sut : Orion;
        doc /* Check invalid launches, apex, head contact, landing and recovery. */
        objective { verify walkerJump; }
        @VerificationTrace {
            requirementId = "R27";
            subsystem = "walkerJump";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A ceiling strike stops ascent and prevents an airborne relaunch.";
            smtProof = "verification/smt/R27.py";
            component = "include/orion/Navigation.h, src/orion/Navigation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def WalkerDynamics {
        subject sut : Orion;
        doc /* Check thin wall crossings, sliding, corners, posts, overhead clearance,
               free fall, landing and reset. */
        objective { verify walkerDynamics; }
        @VerificationTrace {
            requirementId = "R26";
            subsystem = "walkerDynamics";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Projection of incoming velocity onto a unit wall tangent preserves tangential motion.";
            smtProof = "verification/smt/R26.py";
            component = "include/orion/Navigation.h, src/orion/Navigation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def VehicleImpact {
        subject sut : Orion;
        doc /* Check rebound, grazing, rotation, momentum and invalid contacts. */
        objective { verify vehicleImpact; }
        @VerificationTrace {
            requirementId = "R30";
            subsystem = "vehicleImpact";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal and opposite contact impulses conserve pair momentum.";
            smtProof = "verification/smt/R30.py";
            component = "include/orion/Vehicle.h, src/orion/Vehicle.cpp, src/orion/VehicleDynamics.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def MechanicalDamage {
        subject sut : Orion;
        doc /* Check repeated hits, low-speed contacts, degradation and repair. */
        objective { verify mechanicalDamage; }
        @VerificationTrace {
            requirementId = "R31";
            subsystem = "mechanicalDamage";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Capped impact wear stays bounded and cannot increase available drive.";
            smtProof = "verification/smt/R31.py";
            component = "include/orion/Vehicle.h, src/orion/Vehicle.cpp, src/orion/VehicleDynamics.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def Hierarchy {
        subject sut : Orion;
        doc /* Compose parent and child transforms, test inherited visibility
               and reject cycles. Delete the original branch and check that
               its duplicate retains its own children and components. */
        objective { verify hierarchy; }
        @VerificationTrace {
            requirementId = "R01";
            subsystem = "hierarchy";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Strictly decreasing parent ranks prevent a cycle after reparenting.";
            smtProof = "verification/smt/R01.py";
            component = "include/orion/World.h, src/orion/World.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def Edits {
        subject sut : Orion;
        doc /* Group successive changes into one commit, undo to the saved state
               and check the history limit. Confirm that a new edit after undo
               clears the redo history. */
        objective { verify edits; }
        @VerificationTrace {
            requirementId = "R02";
            subsystem = "edits";
            status = "verified";
            targetPhase = "Transition invariants";
            proofScope = "Commit, undo and redo preserve the combined depth bound and a changed commit clears redo.";
            smtProof = "verification/smt/R02.py";
            component = "include/orion/Document.h, src/orion/World.cpp, src/orion/History.h";
            tlaModel = "verification/tla/History.tla";
            bmcProof = "verification/bmc/History.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def Modules {
        subject sut : Orion;
        doc /* Compose and reuse primitive assemblies, check normals and tint,
               and reject malformed loft profiles. Check rotated elevation dimensions, invalid grids and recovery. Check distinct pane displays and sign-only omission. Measure storefront and fitted label bounds, glyph coverage and counters,
               noise repetition, wrapped relief, packed channels, face orientation
               and diffuse bounce. Reject invalid bake dimensions.
               Resolve a registered mesh with and without detail maps. Reject invalid
               vertex colours, opacity, map sizes, coordinates and layer indices,
               duplicate keys and missing keys. Check channel diagnostics and retry after failed registration.
               Measure Move in world metres per second, Spin in degrees per
               second and Bob in local metres at its specified frequency. */
        objective { verify modules; }
        @VerificationTrace {
            requirementId = "R03";
            subsystem = "modules";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A duplicate registration cannot replace an existing binding.";
            smtProof = "verification/smt/R03.py";
            component = "include/orion/Simulation.h, src/orion/Simulation.cpp, extensions/Project.cpp, examples/Pulse.cpp, include/orion/MeshBuilder.h, src/orion/MeshBuilder.cpp, include/orion/Materials.h, include/orion/texture/Sample.h, src/orion/texture/Sample.cpp, include/orion/Namespace.h, src/orion/Materials.cpp, include/orion/Lettering.h, include/orion/lettering/Glyph.h, src/orion/lettering/Glyph.cpp";
            runtimeTest = "tests/ComponentTests.cpp";
        }
    }
    verification def SimulationChecks {
        subject sut : Orion;
        doc /* Compare tick counts across display rates and after a stall. Verify the manual
               flag for both systems and entity callbacks before, during and after pause.
               Check independent attachment state, disabled subtrees, paused
               stepping and resumption without resetting the runtime world
               or elapsed time. Check isolation across sessions. Accumulate look
               across sub-tick frames and check catch-up and pause behaviour. */
        objective { verify simulation; }
        @VerificationTrace {
            requirementId = "R04";
            subsystem = "simulation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "At 60 Hz the accumulator emits at most eight ticks and retains a sub-tick remainder with rounding tolerance.";
            smtProof = "verification/smt/R04.py";
            component = "include/orion/Simulation.h, src/orion/Simulation.cpp";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    verification def Assets {
        subject sut : Orion;
        doc /* Import convex OBJ faces in either winding with positive or relative
               indices. Reject malformed, concave, nonplanar and degenerate faces
               and check that generated normals have unit length. */
        objective { verify assets; }
        @VerificationTrace {
            requirementId = "R05";
            subsystem = "assets";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Valid positive and relative OBJ indices resolve inside the vertex array.";
            smtProof = "verification/smt/R05.py";
            component = "src/orion/Mesh.cpp, include/orion/Project.h";
            runtimeTest = "tests/DataTests.cpp";
        }
    }
    verification def Persistence {
        subject sut : Orion;
        doc /* Save and reload hierarchies, components and shared mesh links.
               Check that a failed load preserves the live world and an invalid
               save preserves the existing file. */
        objective { verify persistence; }
        @VerificationTrace {
            requirementId = "R06";
            subsystem = "persistence";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A failed candidate load preserves both live world and revision.";
            smtProof = "verification/smt/R06.py";
            component = "src/orion/Project.cpp";
            runtimeTest = "tests/DataTests.cpp";
        }
    }
    verification def Extraction {
        subject sut : Orion;
        doc /* Inspect the frame for inherited transforms, visible lights and
               camera selection. Check view rotation independently of camera pose. Disable the parent and check that its subtree
               disappears and the fallback view returns. Check aperture snapshot isolation. */
        // Verify snapshot lifetime and completion during surface replacement.
        objective { verify extraction; }
        @VerificationTrace {
            requirementId = "R07";
            subsystem = "extraction";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal vertical offsets on camera eye and target preserve the view vector.";
            smtProof = "verification/smt/R07.py";
            component = "include/orion/Frame.h, src/orion/Frame.cpp";
            runtimeTest = "tests/DataTests.cpp";
        }
    }
    verification def Raster {
        subject sut : Orion;
        doc /* Check that interior illumination changes colour within its bounds while preserving IDs. Vary daylight weights across frames.
               Track a dark receiver while moving past a narrow daylight band
               and bound the change in consecutive pixel values.
               Lower a surface through a ceiling opening and compare consecutive
               samples, endpoints, picking and a solid ceiling. Reject invalid blend maps.
               Move a receiver between stacked rooms, checking endpoint colours,
               intermediate brightness, picking and invalid links.
               Compare sunward and off-axis sky pixels after moving the eye.
               Reject invalid cover and wet layer masks. Compare clear and
               overcast lighting, dry haze range, animated rain, wet and dry pixels and picking.
               Compare pooled and unpooled surfaces and change rain phase
               below the nearest airborne streak. Verify still pools after rain.
               Check runoff mass, kerb barriers, sink losses, shelter
               heights and dry fragments below a cover plane.
               Verify partial exposure, overflow, delayed drainage, mass
               balance and visible rain under porous cover.
               Check layer isolation, picking and reduced fill on shaded faces.
               Check water detail isolation, distant haze colour, invalid layer indices,
               shore depth rejection and shallow versus deep coverage.
               Compare whitewater at shore, in deep water and behind a
               circular obstacle before and after reversing current.
               Verify reflected panorama colour and layer isolation with fixed geometry.
               Compare colour and picking for millimetre-separated surfaces at
               large world offsets across multisample settings.
               Read back colour and entity IDs from overlapping meshes before
               and after resizing. Check top-left picking coordinates, empty
               grid pixels, vertex colour interpolation, unlit weights and the
               colour change from a point light. Verify wave displacement and picking, translucent layers,
               sky reflection, occlusion, picking and zero opacity in different draw orders.
               Check draw counts and colour for dense interleaved translucent surfaces.
               Compare mapped colour and highlights across layers, transforms
               and minification. Check plain surfaces and IDs alongside them.
               Move a caster over a receiver at near, split and far distances.
               Test off-screen casters, transparent and unlit exceptions, and
               ambient contact shading in isolation from directional shadows.
               Sample point shadows in all six directions and across cube
               edges. Move lights and blockers independently. With eight point
               lights, check independent shadows, transmission through
               translucent and unlit faces, and picking. Count submitted triangles
               on initial, unchanged and moving frames to check culling and
               independent reuse across cascades and cube faces. Check that
               leaving a view clears the old shadow, including at cube seams.
               Measure fractional coverage at the default and selected sample
               counts. Check nearest IDs at mixed edges, misses, invalid settings,
               resizes and changes of sample count at a fixed size. Compare
               frame times, resolved colours and IDs with and without the
               empty-mask check on a detailed scene. Check near, intermediate and distant foliage coverage and shadow recovery. Check complementary replacement coverage. Check fixed downlights outside the shadow set, night sky brightness and light cone exclusion. Compare on-axis and displaced light returns with an ordinary surface. */
        objective { verify raster; }
        @VerificationTrace {
            requirementId = "R08";
            subsystem = "raster";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Nearest visible depth selection is independent of submission order for distinct depths.";
            smtProof = "verification/smt/R08.py";
            component = "include/orion/Renderer.h, include/orion/graphics/Renderer.h, src/orion/graphics/Renderer.cpp, src/orion/graphics/RendererSupport.h, src/orion/graphics/RendererTargets.h, src/orion/graphics/RendererImpl.h, src/orion/graphics/Shaders.cpp, src/orion/graphics/ShadersLighting.cpp, src/orion/graphics/Shaders.h, include/orion/Environment.h, src/orion/Environment.cpp, src/orion/EnvironmentRead.cpp";
            runtimeTest = "tests/GraphicsTests.cpp";
        }
    }
    verification def Interaction {
        subject sut : Orion;
        doc /* Start empty and drive the editor through creation, preview,
               picking, dragging, undo, redo, save and focus. Check the saved
               transform and run the project in the player. Check sample
               selection during editing and rejection of invalid launch values. */
        objective { verify interaction; }
        @VerificationTrace {
            requirementId = "R09";
            subsystem = "interaction";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A viewport-only sample change preserves every authored field and the undo depth.";
            smtProof = "verification/smt/R09.py";
            component = "editor/Editor.cpp, editor/Editor.h, editor/Inspector.cpp, editor/Main.cpp, editor/Viewport.cpp";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    verification def Standalone {
        subject sut : Orion;
        doc /* Run the player on a saved project with a registered behaviour.
               Check ambient playback and pause with a dummy device.
               Check combined levels, limiting and continued playback after hiding a source.
               Check loop frequency at reduced speed, cue gain, timing, overlap, completion and stop.
               Compare unaligned device bytes with the mixer across block boundaries
               and check recovery after a partial-sample buffer.
               Compare low and high frequency output and check continuous gain transitions.
               Check that the player desktop starts with text input disabled.
               Check sample selection and invalid values. Remove the file
               and check that the player reports failure. */
        objective { verify standalone; }
        @VerificationTrace {
            requirementId = "R10";
            subsystem = "standalone";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Saturating mixed audio preserves in-range samples and bounds output to the signed unit interval.";
            smtProof = "verification/smt/R10.py";
            component = "player/Main.cpp, include/orion/Desktop.h, include/orion/desktop/Desktop.h, src/orion/desktop/Desktop.cpp";
            runtimeTest = "tests/GraphicsTests.cpp";
        }
    }
    requirement <R57> roundaboutEntries {
        subject system : Orion;
        doc /* Identify incoming arms of closed rings by shared nodes and allowed travel direction. Trace outgoing arms across closed ring seams up to the previous junction. Bound paired entry and exit returns on two-way arms by the adjacent junctions. Fit tangent exit kerbs at supplied radii and ease directed departures inside the available road. Preserve short or obstructed corners. Exclude approach dashes overlapping circulating surfaces. Fit broken markings across incoming lanes outside circulating traffic at the supplied export precision. Distribute full-length marks around simple closed circulating axes with uniform gaps across the join. Bound optional curve smoothing by the supplied lateral tolerance. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R57";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy roundaboutEntries by player;
    verification def RoundaboutEntries {
        subject sut : Orion;
        doc /* Check circulating mark length and spacing across the seam, smoothing displacement, open axes, split rings, reversed travel, bounded exit arcs across a source seam, paired two-way returns, tangent exits, protected and short corners, departure clearance, one-way exits, intrusive and clear approach dashes, rounded and full precision rows, both driving sides and short approaches. */
        objective { verify roundaboutEntries; }
        @VerificationTrace {
            requirementId = "R57";
            subsystem = "roundaboutEntries";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Forward station distance stays within one circuit across a closed ring seam.";
            smtProof = "verification/smt/R57.py";
            component = "tools/orion_roundabouts.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    requirement <R58> roundaboutBoards {
        subject system : Orion;
        doc /* Fit island signs facing each approach. Validate paint and board clearance, reject invalid output and report unsupported placements. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R58";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy roundaboutBoards by player;
    verification def RoundaboutBoards {
        subject sut : Orion;
        doc /* Check obstructed islands, reversed boards, missing paint and recovery. */
        objective { verify roundaboutBoards; }
        @VerificationTrace {
            requirementId = "R58";
            subsystem = "roundaboutBoards";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A sign offset beyond the lane edge remains clear including its half width.";
            smtProof = "verification/smt/R58.py";
            component = "tools/orion_roundabouts.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    requirement <R59> junctionPriority {
        subject system : Orion;
        doc /* Select a unique priority pair at connected three-arm and four-arm intersections using topology, alignment and project evidence. Exclude outgoing arms and report unresolved priority. Fit tangent returns at the supplied radius between two-way minor and major arms without crossing the next junction or protected surfaces. Continue existing walks around supported returns. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R59";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy junctionPriority by player;
    verification def JunctionPriority {
        subject sut : Orion;
        doc /* Check split ways, reversed travel, tied axes, unconnected crossings, blocked nodes, reversed arms, exact corner radii, adjoining walks and obstructed returns. */
        objective { verify junctionPriority; }
        @VerificationTrace {
            requirementId = "R59";
            subsystem = "junctionPriority";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Multiple qualifying priority pairs cannot select a unique junction winner.";
            smtProof = "verification/smt/R59.py";
            component = "tools/orion_junctions.py, tools/orion_junctions_layout.py, tools/orion_returns.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    requirement <R60> junctionYield {
        subject system : Orion;
        doc /* Fit broken rows, approach triangles and facing signs on eligible arms. Support a single exit row and approach divider where opposing lanes remain. Check clear travel, paint containment and sign orientation. Reject invalid geometry and report unavailable space. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R60";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy junctionYield by player;
    verification def JunctionYield {
        subject sut : Orion;
        doc /* Test both driving sides, exit and divider coverage, full-width exclusions, short roads, blocked placement, invalid export and recovery. */
        objective { verify junctionYield; }
        @VerificationTrace {
            requirementId = "R60";
            subsystem = "junctionYield";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A transverse give-way row fits inside its assigned lane with equal end margins.";
            smtProof = "verification/smt/R60.py";
            component = "tools/orion_junctions.py, tools/orion_junctions_layout.py, tools/orion_returns.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    requirement <R61> facilityLayout {
        subject system : Orion;
        doc /* Classify mapped facilities and equipment. Keep explicit evidence ahead of inferred layouts, fit oriented objects within available ground and retain provenance. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R61";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy facilityLayout by player;
    verification def FacilityLayout {
        subject sut : Orion;
        doc /* Check classification and placement of mapped equipment. */
        objective { verify facilityLayout; }
        @VerificationTrace {
            requirementId = "R61";
            subsystem = "facilityLayout";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Explicit facility classification takes precedence over inference.";
            smtProof = "verification/smt/R61.py";
            component = "tools/orion_environment.py, tools/orion_environment_layout.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    requirement <R62> recreationGeometry {
        subject system : Orion;
        doc /* Generate playgrounds, skate facilities and sport-specific pitches with terrain-following surfaces and fittings. Use an unstriped surface for mapped bowls greens and constrain point playgrounds to clear public recreation land. Reserve enclosed skate bowls without levelling measured terrain. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R62";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy recreationGeometry by player;
    verification def RecreationGeometry {
        subject sut : Orion;
        doc /* Check playground and pitch geometry on measured ground. */
        objective { verify recreationGeometry; }
        @VerificationTrace {
            requirementId = "R62";
            subsystem = "recreationGeometry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A measured bowl profile retains relative elevation under vertical translation.";
            smtProof = "verification/smt/R62.py";
            component = "tools/orion_environment.py, tools/orion_environment_layout.py";
            runtimeTest = "tests/HostTests.cpp";
        }
    }
    requirement <R63> amenityPlacement {
        subject system : Orion;
        doc /* Fit public seating, litter bins, bicycle stands and transit stops with clear access. Permit mapped bins and racks along pedestrian edges only with a clear passing strip. Align stop furniture with the same-side rear footway edge when available. Check adjoining paths and fit constrained station furniture to the pedestrian edge without moving stands or cutting into circulation space. Reject invalid geometry and report unresolved conflicts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R63";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy amenityPlacement by player;
    verification def AmenityPlacement {
        subject sut : Orion;
        doc /* Check alignment and clearance of pedestrian furniture. */
        objective { verify amenityPlacement; }
        @VerificationTrace {
            requirementId = "R63";
            subsystem = "amenityPlacement";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Edge furniture leaves the minimum clear pedestrian width.";
            smtProof = "verification/smt/R63.py";
            component = "tools/orion_environment.py, tools/orion_environment_layout.py";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    requirement <R64> laneFollowing {
        subject system : Orion;
        doc /* Steer a four-wheel car towards a directed path using measured pose and speed. Recover from lateral displacement and measure progress locally without skipping crossings. Join directed lanes only at shared endpoints and follow metric segments across bends and loops.
               Keep both directions of a shared lane on its axis. Preserve section
               identity across links and planned routes. Admit one waiting
               vehicle at a time until the section clears. Give occupants priority,
               honour a blocked approach and release a missing holder's grant.
               Support repeatable
               through journeys for both approaches.
               Preserve alternate turns at shared nodes. Plan finite shortest-distance routes
               between directed stations, rejecting unreachable destinations.
               Sum remaining segment times and advance by elapsed free-flow seconds at lane limits on ordered routes. Allow a cruise
               fraction above zero up to one without relaxing stopping constraints.
               Anticipate upcoming limits and route ends over at least the braking
               distance from the current speed at four metres per second squared.
               Ease off for a lower speed sign on the directed path while
               ignoring reverse-facing and off-route signs.
               Independently retain seen signal faces and markings for two seconds. Infer applicability from their relative positions, orientation and the intended path.
               Measure forward route distance to a finite directed stop line, excluding adjacent and opposing paths.
               Identify junction changes of direction and roundabout arcs on a planned route,
               including the last exit passed before leaving. Limit gaze to a finite field, range and head turn rate. Prioritise observed
               conflicts over side checks. Age each check independently and return gaze forward
               between glances and on leaving a junction. Reject sight lines through
               height-bounded barriers. Predict a lost sighting from measured motion for at most
               two seconds, correct on a fresh sighting and discard expired tracks.
               Validate links and speeds before use. At designated yields, forecast crossing and merging
               traffic including a possible turn towards the waiting approach from a flash
               observed within the last second. For observed motion aligned with a circulating lane, also forecast along the rim to the merge. Preserve the straight prediction and hold upstream until the exit and time gap are clear. Limit travel to available
               clearance and brake for obstacles, curves and terminal nodes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R64";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy laneFollowing by player;
    verification def LaneFollowing {
        subject sut : Orion;
        doc /* Check shared lane exclusion and release, lateral recovery, curved steering, local progress at crossings, braking beyond 50 metres, sign direction and approach speed, directed traversal, route choice, remaining time, elapsed travel across speed changes, cruise bounds, directed stop lines, missing and expired observations, turn geometry, exit order, unreachable goals, invalid links, stopping, conflicting approaches, curved priority lanes and adjacent traffic, observed turns and expiry, clear adjacent paths,
               gaze limits, selective attention, occlusion, recall, expiry and restart. */
        objective { verify laneFollowing; }
        @VerificationTrace {
            requirementId = "R64";
            subsystem = "laneFollowing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A directed lane handoff cannot cross a disconnected or vertically separated endpoint.";
            smtProof = "verification/smt/R64.py";
            component = "src/orion/Vehicle.cpp, src/orion/VehicleDynamics.cpp, tools/orion_roads.py";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    requirement <R65> powerDistribution {
        subject system : Orion;
        doc /* Fit oriented poles and station equipment to surveyed sites. Join explicit
               support pairs once with three sagging conductors attached to crossarms.
               Limit sag to retain 4.5 metres of sampled terrain clearance.
               Limit inferred crown envelopes using project clearances to
               sagging outer and centre conductors and equipment. Preserve
               unaffected trees. Report obstructed sites and low spans. Reject invalid or unsupported
               spans. Reserve poles, cabinets and enclosures while keeping wires clear
               of ground navigation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R65";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy powerDistribution by player;
    verification def PowerDistribution {
        subject sut : Orion;
        doc /* Check synthetic networks, sloping supports, mesh sag, vegetation clearance, barriers and invalid records. */
        objective { verify powerDistribution; }
        @VerificationTrace {
            requirementId = "R65";
            subsystem = "powerDistribution";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A sampled sag limit keeps each conductor at least 4.5 metres above ground.";
            smtProof = "verification/smt/R65.py";
            component = "src/orion/Transmission.cpp, tools/orion_power.py";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    requirement <R66> transmissionScenery {
        subject system : Orion;
        doc /* Form tapered lattice towers with three opposed pairs of arms and
               suspended insulators. Connect explicitly linked supports with six
               sagging phases and an earth wire. Clip spans to the scenery extent,
               retain bundle counts at close detail and simplify distant runs.
               Reject invalid profiles and dangling references. Allow visible skies
               to extend the 2000 metre view range for distant scenery. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R66";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transmissionScenery by player;
    verification def TransmissionScenery {
        subject sut : Orion;
        doc /* Check synthetic links, edge clipping, bundle detail, malformed data,
               and view range with a visible or hidden sky. */
        objective { verify transmissionScenery; }
        @VerificationTrace {
            requirementId = "R66";
            subsystem = "transmissionScenery";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Symmetric taper keeps upper tower cross-sections inside the base.";
            smtProof = "verification/smt/R66.py";
            component = "src/orion/Transmission.cpp, tools/orion_power.py";
            runtimeTest = "tests/CoreTests.cpp";
        }
    }
    requirement <R67> terrainPaging {
        subject system : Orion;
        doc /* Page a north-first metric raster from disk. Interpolate the same
               diagonal as the rendered terrain and follow subdivided edges
               at joins between resolutions. Select nearby and distant
               tile spacing using distance to the tile rectangle, including
               negative origins. Reject incomplete grids and incompatible sizes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R67";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy terrainPaging by player;
    verification def TerrainPaging {
        subject sut : Orion;
        doc /* Check off-origin corners, height and cover, interpolation,
               moving detail selection, eviction and malformed grids. */
        objective { verify terrainPaging; }
        @VerificationTrace {
            requirementId = "R67";
            subsystem = "terrainPaging";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The two terrain triangles agree along their common diagonal.";
            smtProof = "verification/smt/R67.py";
            component = "include/orion/Terrain.h, src/orion/Terrain.cpp";
            runtimeTest = "tests/DataTests.cpp";
        }
    }

    requirement <R68> utilityTopology {
        subject system : Orion;
        doc /* Represent each node and directed link by a stable identifier. Attach link ends
               by declared node identity only. Equal coordinates and crossings shall create no
               junction. Follow link direction or both ways for reversible links.
               Keep node and link ID spaces separate. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R68";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityTopology by player;
    verification def UtilityTopology {
        subject sut : Orion;
        doc /* Cross two disconnected lines at equal elevation. Add one shared node and confirm
               reachability only after splitting both links there. */
        objective { verify utilityTopology; }
        @VerificationTrace {
            requirementId = "R68";
            subsystem = "utilityTopology";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal positions do not join distinct endpoint identities.";
            smtProof = "verification/smt/R68.py";
            component = "include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/UtilityTests.cpp";
        }
    }

    requirement <R69> utilityValidation {
        subject system : Orion;
        doc /* Reject duplicate IDs within a kind, unresolved endpoints and incompatible ports
               before replacing a graph. Leave the previous graph usable on failure. Allow
               isolated nodes. Require finite node positions and opening stock within
               [0, capacity]. Link endpoints must share a nonempty service key and
               the same effective fluid class under R79. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R69";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityValidation by player;
    verification def UtilityValidation {
        subject sut : Orion;
        doc /* Load each invalid graph over a valid graph. Compare identities and balances,
               then load a corrected graph containing an isolated node. */
        objective { verify utilityValidation; }
        @VerificationTrace {
            requirementId = "R69";
            subsystem = "utilityValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unresolved endpoint prevents replacement even when IDs and ports pass.";
            smtProof = "verification/smt/R69.py";
            component = "include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/UtilityTests.cpp";
        }
    }

    requirement <R70> pipeGeometry {
        subject system : Orion;
        doc /* Keep ordered 3D centreline vertices in metres with positive Y up. Sum Euclidean
               spans for length and retain signed endpoint elevation change. Reject nonfinite
               geometry and zero total length.
               Use the declared endpoint positions around the ordered interior vertices. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R70";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pipeGeometry by player;
    verification def PipeGeometry {
        subject sut : Orion;
        doc /* Check a 3 by 4 metre sloping span, a bend, reversed order, a coincident pair and
               a nonfinite vertex. */
        objective { verify pipeGeometry; }
        @VerificationTrace {
            requirementId = "R70";
            subsystem = "pipeGeometry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Reversing a rising span negates its elevation change.";
            smtProof = "verification/smt/R70.py";
            component = "include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/UtilityTests.cpp";
        }
    }

    requirement <R71> fluidBalance {
        subject system : Orion;
        doc /* For every R04 step balance opening litres plus external inputs against closing
               litres, deliveries, leaks and other external outputs. Debit and credit an
               internal transfer once. Reject an overdrawn step before commit.
               Represent volumes as signed 64-bit integer microlitres. Reserve all debits
               from opening stock before credits in stable ID order. Reject invalid
               signs, unknown IDs and overflow atomically.
               Negative link volume denotes explicitly permitted reverse flow. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R71";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy fluidBalance by player;
    verification def FluidBalance {
        subject sut : Orion;
        doc /* Transfer between two stores with an external draw, then attempt competing draws
               above the available stock. Check unchanged balances on rejection. */
        objective { verify fluidBalance; }
        @VerificationTrace {
            requirementId = "R71";
            subsystem = "fluidBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An internal transfer cancels from a two-store balance with external delivery.";
            smtProof = "verification/smt/R71.py";
            component = "include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/UtilityTests.cpp";
        }
    }

    requirement <R72> pressureHead {
        subject system : Orion;
        doc /* Report pressure head in metres as hydraulic head minus port elevation. Gate
               demand below the configured minimum. At equality permit a request subject to
               volume and capacity limits.
               Use prescribed head plus stored depth for a constant-area tank.
               Report requested and accepted demand separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R72";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pressureHead by player;
    verification def PressureHead {
        subject sut : Orion;
        doc /* Raise a port by one metre at fixed hydraulic head. Check one metre less pressure
               head and test both sides of the threshold and equality. */
        objective { verify pressureHead; }
        @VerificationTrace {
            requirementId = "R72";
            subsystem = "pressureHead";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "At the minimum pressure head the pressure gate admits demand.";
            smtProof = "verification/smt/R72.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/HydraulicTests.cpp";
        }
    }

    requirement <R73> pipeResistance {
        subject system : Orion;
        doc /* For an open passive pipe compute requested flow in litres per second from signed
               head difference and positive resistance. At fixed resistance flow magnitude
               shall be nondecreasing with head magnitude. At fixed head it shall not increase
               with resistance. Limit by rated flow and request zero at equal head.
               Divide head difference by resistance in metres per litre per second.
               Allow negative transfers only on explicitly reversible passive pipes.
               Round the absolute 60 Hz grant down to whole microlitres. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R73";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pipeResistance by player;
    verification def PipeResistance {
        subject sut : Orion;
        doc /* Compare head differences of zero, one and two metres at two resistances. Reverse
               the head and reach the flow limit. */
        objective { verify pipeResistance; }
        @VerificationTrace {
            requirementId = "R73";
            subsystem = "pipeResistance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Doubling positive resistance cannot increase the magnitude of a capped linear request.";
            smtProof = "verification/smt/R73.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/HydraulicTests.cpp";
        }
    }

    requirement <R74> gravityFlow {
        subject system : Orion;
        doc /* Allow a gravity-only link to request forward flow only for a positive upstream
               minus downstream hydraulic head. Never reverse a one-way link.
               Directed gravity links cannot be reversible. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R74";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy gravityFlow by player;
    verification def GravityFlow {
        subject sut : Orion;
        doc /* Test level, adverse and favourable heads and restore the gradient after a
               downstream rise. */
        objective { verify gravityFlow; }
        @VerificationTrace {
            requirementId = "R74";
            subsystem = "gravityFlow";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Nonpositive head difference closes a gravity gate.";
            smtProof = "verification/smt/R74.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/HydraulicTests.cpp";
        }
    }

    requirement <R75> utilityStorage {
        subject system : Orion;
        doc /* Constrain each store to zero through its rated capacity in litres. Accept at
               most the available space and report the unaccepted remainder to the sender.
               Expose accepted volume separately from the request.
               Reserve opening stock and free space separately. After R82 losses, serve
               external requests before links in increasing ID order. Reject invalid
               steps atomically. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R75";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityStorage by player;
    verification def UtilityStorage {
        subject sut : Orion;
        doc /* Fill a partial tank beyond capacity, drain it to zero and refill. Verify the
               sender retains the rejected amount. */
        objective { verify utilityStorage; }
        @VerificationTrace {
            requirementId = "R75";
            subsystem = "utilityStorage";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Free-space admission cannot overfill a bounded store.";
            smtProof = "verification/smt/R75.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/HydraulicTests.cpp";
        }
    }

    requirement <R76> pumpTransfer {
        subject system : Orion;
        doc /* Apply configured head gain only while a pump is enabled and available. Limit
               forward delivery by rated litres per second times step seconds, source stock and
               receiving space. Deliver zero with an empty intake.
               A disabled or unavailable pump passes zero, including downhill.
               Otherwise add its head gain before the forward resistance calculation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R76";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pumpTransfer by player;
    verification def PumpTransfer {
        subject sut : Orion;
        doc /* Run against a rise below and above the gain. Empty the intake, restore it and
               check the first resumed step. */
        objective { verify pumpTransfer; }
        @VerificationTrace {
            requirementId = "R76";
            subsystem = "pumpTransfer";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Pump grants respect source, receiving space and rating, and vanish without permission or positive net head.";
            smtProof = "verification/smt/R76.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/HydraulicTests.cpp";
        }
    }

    requirement <R77> valveControl {
        subject system : Orion;
        doc /* Apply a commanded opening in [0,1] as a fraction of rated capacity at the next
               step. Reject invalid settings without changing the prior opening. A closed valve
               passes zero litres.
               Keep valid device settings across steps in one Play copy.
               Reject invalid commands as a batch and restore defaults on restart. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R77";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy valveControl by player;
    verification def ValveControl {
        subject sut : Orion;
        doc /* Check closed, half and fully open states. Submit an out-of-range setting and
               then a valid close command. */
        objective { verify valveControl; }
        @VerificationTrace {
            requirementId = "R77";
            subsystem = "valveControl";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An invalid opening leaves the last valid setting unchanged.";
            smtProof = "verification/smt/R77.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/HydraulicTests.cpp";
        }
    }

    requirement <R78> treatmentRate {
        subject system : Orion;
        doc /* An enabled treatment stage shall process the minimum of eligible input litres,
               free output litres and rated litres per second times step seconds. Leave the
               remainder at the input. Process zero while disabled.
               Reserve remaining opening stock and space in stage ID order after pipes.
               Report processed volume per stage. Never process a same-tick receipt. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R78";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy treatmentRate by player;
    verification def TreatmentRate {
        subject sut : Orion;
        doc /* Limit each term in turn. Disable for one step and reopen without accumulating
               unused capacity. */
        objective { verify treatmentRate; }
        @VerificationTrace {
            requirementId = "R78";
            subsystem = "treatmentRate";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Treatment grants respect both stores and throughput, conserve volume and vanish when disabled.";
            smtProof = "verification/smt/R78.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/ProcessTests.cpp";
        }
    }

    requirement <R79> fluidClassification {
        subject system : Orion;
        doc /* Preserve a project-defined fluid class through ordinary links and storage.
               Accept only classes allowed by the receiving port. Change class only for the
               volume passing an explicit conversion stage.
               Use one class per store, defaulting to its service key. Validate typed external
               inflow and all equipment bindings before committing any changes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R79";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy fluidClassification by player;
    verification def FluidClassification {
        subject sut : Orion;
        doc /* Transfer two unlike classes to separate stores, reject an incompatible inlet and
               check that bypassed fluid keeps its class. */
        objective { verify fluidClassification; }
        @VerificationTrace {
            requirementId = "R79";
            subsystem = "fluidClassification";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Only an explicit conversion can credit a class different from the source.";
            smtProof = "verification/smt/R79.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/ProcessTests.cpp";
        }
    }

    requirement <R80> surfaceCapture {
        subject system : Orion;
        doc /* At an explicit R08 inlet limit capture to cell depth in millimetres times cell
               area in square metres, remaining inlet allowance and downstream acceptance in
               litres. Debit only credited volume. Exclude this transfer from configured loss.
               Resolve world XZ against the current rain origin. Share each cell budget
               across inlets in ID order. Leave absent or off-grid fields unchanged.
               Preserve published snapshots and commit depth and stock together. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R80";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surfaceCapture by player;
    verification def SurfaceCapture {
        subject sut : Orion;
        doc /* Use a half-metre square cell with 4 mm of water. Accept half a litre, block the
               inlet, then reopen and check total litres across both systems. */
        objective { verify surfaceCapture; }
        @VerificationTrace {
            requirementId = "R80";
            subsystem = "surfaceCapture";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two inlets sharing a half-metre square cannot overdraw it and remove four millimetres per litre credited.";
            smtProof = "verification/smt/R80.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, include/orion/World.h";
            runtimeTest = "tests/ProcessTests.cpp";
        }
    }

    requirement <R81> overflowDischarge {
        subject system : Orion;
        doc /* After normal transfers and storage, route only remaining excess to explicit
               eligible outlets within their remaining capacity. Record each accepted release
               once per outlet and class. Return unaccepted excess to the sender.
               After scheduled releases, divert only rejected external or pipe inflow at
               a receiver with no remaining space and no opening stock debited. Serve
               external offers before link offers in ascending ID order. Share outlet
               budgets in outlet ID order. Report diverted
               quantities separately from stored and returned amounts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R81";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy overflowDischarge by player;
    verification def OverflowDischarge {
        subject sut : Orion;
        doc /* Exercise a blocked outfall, two competing outlets, partial capacity and restored
               capacity. Check no duplicated discharge. */
        objective { verify overflowDischarge; }
        @VerificationTrace {
            requirementId = "R81";
            subsystem = "overflowDischarge";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Sequential outlet grants cannot duplicate excess or discharge a blocked or non-full receiver's offer.";
            smtProof = "verification/smt/R81.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/ProcessTests.cpp";
        }
    }

    requirement <R82> pipeFailures {
        subject system : Orion;
        doc /* Deduct a configured leak once per step, capped by available stock. Report lost
               litres separately from delivery. Stop through-flow across a failed link. Repair
               restores eligibility without replacing lost fluid.
               Reserve losses from each declared from-port in link ID order before demand,
               independently of through-flow. Commit step and cumulative loss only on success. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R82";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pipeFailures by player;
    verification def PipeFailures {
        subject sut : Orion;
        doc /* Leak an almost empty pipe, break a second link, repair both and check unaffected
               branches and cumulative loss. */
        objective { verify pipeFailures; }
        @VerificationTrace {
            requirementId = "R82";
            subsystem = "pipeFailures";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Repair without input cannot replenish a previous loss.";
            smtProof = "verification/smt/R82.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/IncidentTests.cpp";
        }
    }

    requirement <R83> utilityPower {
        subject system : Orion;
        doc /* Read an explicit availability signal for each dependent device each step.
               Unavailable devices provide zero powered capacity. Restoration applies only the
               current step allowance. Leave independent passive links active.
               Missing signals count as off. Apply the signal alongside manual permissions to
               dependent links, treatment stages, inlets and outlets. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R83";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityPower by player;
    verification def UtilityPower {
        subject sut : Orion;
        doc /* Remove supply for three steps while a gravity link flows. Restore it and compare
               the next grant with a single normal step. */
        objective { verify utilityPower; }
        @VerificationTrace {
            requirementId = "R83";
            subsystem = "utilityPower";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Restored capacity excludes missed steps.";
            smtProof = "verification/smt/R83.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/IncidentTests.cpp";
        }
    }

    requirement <R84> utilityIsolation {
        subject system : Orion;
        doc /* Recompute reachable consumers from eligible sources after any isolation change
               before the next dispatch. Retain service through alternative open paths.
               Reopening shall preserve stored volumes and identifiers.
               Gate marked consumer withdrawals by directed connectivity from active sources
               via open rated links and enabled conversion stages. Report connectivity
               independently of pressure and stock. Leave unmarked demands unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R84";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityIsolation by player;
    verification def UtilityIsolation {
        subject sut : Orion;
        doc /* Close one arm of a loop, close the second, then reopen one. Compare a
               disconnected branch and stored stock. */
        objective { verify utilityIsolation; }
        @VerificationTrace {
            requirementId = "R84";
            subsystem = "utilityIsolation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One surviving parallel path preserves reachability.";
            smtProof = "verification/smt/R84.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/IncidentTests.cpp";
        }
    }

    requirement <R85> buriedGeometry {
        subject system : Orion;
        doc /* Generate pipe meshes at the authored centreline depths and equipment at supplied
               anchors. Hide buried overlays by default. Toggling inspection shall leave
               terrain, collisions and simulation coordinates unchanged.
               Centre equipment envelopes on the supplied node positions. Use positive
               pipe diameters in metres, preserve bends and depth-test
               the inspection layer independently of ordinary scene occlusion. Preserve
               scene picks outside the inspection silhouettes. Keep
               inspection geometry out of shadow and collision inputs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R85";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy buriedGeometry by player;
    verification def BuriedGeometry {
        subject sut : Orion;
        doc /* Inspect two crossing pipes at unequal depths. Compare anchors, collisions and
               world positions before and after hiding them. Check the nearest pipe at
               the crossing and the scene identity outside the overlay. */
        objective { verify buriedGeometry; }
        @VerificationTrace {
            requirementId = "R85";
            subsystem = "buriedGeometry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two distinct pipe depths at one surface elevation remain vertically distinct.";
            smtProof = "verification/smt/R85.py";
            component = "include/orion/Frame.h, include/orion/UtilityView.h, src/orion/UtilityView.cpp, src/orion/graphics/Renderer.cpp, src/orion/graphics/RendererSupport.h, src/orion/graphics/RendererTargets.h, src/orion/graphics/RendererImpl.h, src/orion/graphics/Shaders.cpp, src/orion/graphics/ShadersLighting.cpp";
            runtimeTest = "tests/GraphicsTests.cpp";
        }
    }

    requirement <R86> utilityDiagnostics {
        subject system : Orion;
        doc /* Expose a read-only snapshot keyed by stable IDs and completed step. Include
               requested, delivered, lost and discharged litres, pressure head in metres, fluid
               class and blocking reason. Reject unknown IDs without changing state.
               Publish only completed hydraulic steps. Preserve retained snapshots on
               later steps and rejected commands. Separate node demand, signed link
               grants, link leakage and outlet releases. Report closing pressure and
               distinguish control, supply, isolation, pressure and capacity limits. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R86";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityDiagnostics by player;
    verification def UtilityDiagnostics {
        subject sut : Orion;
        doc /* Read one snapshot twice, request a missing link, then advance a step. Compare
               the result with an uninspected run. */
        objective { verify utilityDiagnostics; }
        @VerificationTrace {
            requirementId = "R86";
            subsystem = "utilityDiagnostics";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An inspection with no advance keeps the completed step number unchanged.";
            smtProof = "verification/smt/R86.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/IncidentTests.cpp";
        }
    }

    requirement <R87> utilityLifecycle {
        subject system : Orion;
        doc /* Keep topology and initial conditions in authored state. Run balances and device
               state in the disposable R04 Play copy. Freeze them on pause and recreate them on
               restart. Equal ordered inputs and step counts shall yield equal snapshots in
               both hosts.
               Use a registered system prototype. A paused manual step advances once. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R87";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy utilityLifecycle by editor;
    verification def UtilityLifecycle {
        subject sut : Orion;
        doc /* Compare two R04 sessions using the same registered system to represent
               editor Play and player. Check pause, manual step, resume and restart.
               Stop Play and check the authored initial conditions. */
        objective { verify utilityLifecycle; }
        @VerificationTrace {
            requirementId = "R87";
            subsystem = "utilityLifecycle";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A restart restores authored stock independently of the preceding live balance.";
            smtProof = "verification/smt/R87.py";
            component = "include/orion/Utility.h, src/orion/Utility.cpp";
            runtimeTest = "tests/UtilityTests.cpp";
        }
    }

    requirement <R88> attributeBasis {
        subject system : Orion;
        doc /* Key each attribute by asset and field. Accept surveyed values only with matching
               direct observations of that field, derived calculations and inferred hypotheses
               only with versioned rules and parents, and assumed values only with profile keys.
               Distinguish a measured zero from an unclassified absent value. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R88";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy attributeBasis by editor;
    verification def AttributeBasis {
        subject sut : Orion;
        doc /* Combine a surveyed position, inferred route and assumed rating. Reject a copied
               label and missing support. Retry with an unknown and a measured zero. */
        objective { verify attributeBasis; }
        @VerificationTrace {
            requirementId = "R88";
            subsystem = "attributeBasis";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A location observation alone cannot verify a rating.";
            smtProof = "verification/smt/R88.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R89> lineageClosure {
        subject system : Orion;
        doc /* Resolve all parent references to known fields before publication. Reject missing,
               repeated, cyclic or unresolved parents. Retain direct parent keys and expose every
               transitive ancestor including assumptions and hypotheses, once per key. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R89";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy lineageClosure by player;
    verification def LineageClosure {
        subject sut : Orion;
        doc /* Trace a diamond with mixed evidence. Reject dangling, cyclic and repeated parents,
               correct and retry. */
        objective { verify lineageClosure; }
        @VerificationTrace {
            requirementId = "R89";
            subsystem = "lineageClosure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An estimated grandparent remains visible through a derived parent.";
            smtProof = "verification/smt/R89.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R90> observationRetention {
        subject system : Orion;
        doc /* Keep original source identity, units, values and ordered geometry. Group
               observations by asset and field. For disagreement retain all alternatives and flag
               the field for review without a selected value until an explicit matching
               observation is chosen. Preserve unrelated observations. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R90";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy observationRetention by player;
    verification def ObservationRetention {
        subject sut : Orion;
        doc /* Reverse input order, resolve a conflict and reopen it. Compare original geometry
               and an unaffected field. */
        objective { verify observationRetention; }
        @VerificationTrace {
            requirementId = "R90";
            subsystem = "observationRetention";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two distinct measurements remain distinguishable under unit scaling.";
            smtProof = "verification/smt/R90.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R91> generationMeasures {
        subject system : Orion;
        doc /* Validate populated fields against project declarations of kind, units and finite
               inclusive numeric bounds. Require nonempty textual labels and finite ordered XYZ
               geometry in metres. Reject invalid alternatives as well as invalid selected
               values. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R91";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy generationMeasures by editor;
    verification def GenerationMeasures {
        subject sut : Orion;
        doc /* Check both endpoints of an interval and reject mismatched units, out-of-range
               observations and nonfinite coordinates. */
        objective { verify generationMeasures; }
        @VerificationTrace {
            requirementId = "R91";
            subsystem = "generationMeasures";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An inclusive interval retains both endpoints and excludes values above its maximum.";
            smtProof = "verification/smt/R91.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R92> generationIdentity {
        subject system : Orion;
        doc /* Assign stable nonzero 32-bit IDs from semantic asset keys independent of
               enumeration, geometry, seed and unrelated additions. Reject collisions among
               generated identities or with reserved IDs without renumbering. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R92";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy generationIdentity by editor;
    verification def GenerationIdentity {
        subject sut : Orion;
        doc /* Permute a branch, add another and reserve a generated ID. Check rejection and
               retry with the original IDs. */
        objective { verify generationIdentity; }
        @VerificationTrace {
            requirementId = "R92";
            subsystem = "generationIdentity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A reserved generated ID cannot be admitted even when nonzero.";
            smtProof = "verification/smt/R92.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R93> stableGeneration {
        subject system : Orion;
        doc /* Canonicalise source, field and parent keys and normalise reversible generated
               routes by semantic endpoint order. Preserve directed routes and original source
               observations. Equivalent inputs with equal generator version, seed and digests
               produce byte-identical bundles. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R93";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stableGeneration by editor;
    verification def StableGeneration {
        subject sut : Orion;
        doc /* Permute observations, reverse a reversible route and compare output bytes and
               digests. Verify directed orientation remains distinct. */
        objective { verify stableGeneration; }
        @VerificationTrace {
            requirementId = "R93";
            subsystem = "stableGeneration";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The smaller stable key wins a tie in either enumeration.";
            smtProof = "verification/smt/R93.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R94> generationManifest {
        subject system : Orion;
        doc /* Bind each run to a supported schema, generator version, seed, profile digest and
               nonempty named input digests. Compare against independent expected metadata.
               Verify the output digest and complete canonical encoding before loading. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R94";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy generationManifest by player;
    verification def GenerationManifest {
        subject sut : Orion;
        doc /* Round trip and reject stale inputs, altered bytes, trailing records, unsupported
               versions and truncation. Load a corrected bundle. */
        objective { verify generationManifest; }
        @VerificationTrace {
            requirementId = "R94";
            subsystem = "generationManifest";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A failed digest check blocks replacement even with a valid schema.";
            smtProof = "verification/smt/R94.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R95> generatedTopology {
        subject system : Orion;
        doc /* Resolve generated ports from known position fields and links from known routes
               with matching endpoints. Reject missing identities, conflicting required fields
               and invalid R68–R70 topology or opening stock. Keep the evidence and validated
               graph in the same immutable run. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R95";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy generatedTopology by player;
    verification def GeneratedTopology {
        subject sut : Orion;
        doc /* Build a usable graph with an interior bend. Reject a disconnected endpoint,
               incompatible service, bad stock and mismatched geometry. */
        objective { verify generatedTopology; }
        @VerificationTrace {
            requirementId = "R95";
            subsystem = "generatedTopology";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A compatible link still needs both endpoints.";
            smtProof = "verification/smt/R95.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R96> candidatePublication {
        subject system : Orion;
        doc /* Stage the entire optional run before replacing the active snapshot. Publish
               completed files by atomic sibling rename. Preserve previous graph, review findings
               and retained snapshots on malformed input or write failure. Support independent
               consumers in both hosts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R96";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy candidatePublication by editor;
    verification def CandidatePublication {
        subject sut : Orion;
        doc /* Interrupt a file, force a write failure and recover. Compare old reports and graph
               after rejection and after later publication. */
        objective { verify candidatePublication; }
        @VerificationTrace {
            requirementId = "R96";
            subsystem = "candidatePublication";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A failed write retains the previously published revision.";
            smtProof = "verification/smt/R96.py";
            component = "include/orion/Generation.h, src/orion/Generation.cpp, src/orion/GenerationFile.cpp, src/orion/GenerationInternal.h, src/orion/Publication.h, src/orion/Project.cpp";
            runtimeTest = "tests/GenerationTests.cpp";
        }
    }

    requirement <R97> uniqueConsumers {
        subject system : Orion;
        doc /* Count one request per nonempty canonical consumer key. Each alias including the
               canonical key has one owner. Reject conflicting access or volume for the same
               consumer and ambiguous aliases independent of order. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R97";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy uniqueConsumers by editor;
    verification def UniqueConsumers {
        subject sut : Orion;
        doc /* Repeat and permute aliases. Reject conflicting canonical ownership and retry
               with corrected data. */
        objective { verify uniqueConsumers; }
        @VerificationTrace {
            requirementId = "R97";
            subsystem = "uniqueConsumers";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Deduplicating a repeated consumer preserves its single request.";
            smtProof = "verification/smt/R97.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R98> demandInventory {
        subject system : Orion;
        doc /* Retain disconnected sites separately from connected zero requests. Sum
               nonnegative integer microlitres once per consumer and reject overflow before
               returning an inventory. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R98";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy demandInventory by editor;
    verification def DemandInventory {
        subject sut : Orion;
        doc /* Compare connected zero and disconnected demand. Reject negative and overflowing
               totals and retry at the limit. */
        objective { verify demandInventory; }
        @VerificationTrace {
            requirementId = "R98";
            subsystem = "demandInventory";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Connected and disconnected requests reconcile at the signed volume limit.";
            smtProof = "verification/smt/R98.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R99> periodicLoads {
        subject system : Orion;
        doc /* Distribute a nonnegative cycle budget in whole microlitres over one integer
               weight per 60 Hz tick. Require nonnegative weights with positive sum at most
               4294967295. Carry the exact division remainder across slots and finish each
               cycle with zero remainder. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R99";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy periodicLoads by player;
    verification def PeriodicLoads {
        subject sut : Orion;
        doc /* Compare two cycles including zero weights and maximum volume. Reject negative
               weights, zero sum and oversized sums and recover. */
        objective { verify periodicLoads; }
        @VerificationTrace {
            requirementId = "R99";
            subsystem = "periodicLoads";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two weighted slots with carried remainder conserve an odd budget.";
            smtProof = "verification/smt/R99.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R100> loadPlayback {
        subject system : Orion;
        doc /* Advance one slot per committed simulation tick. A paused call emits zero and
               preserves phase and remainder. Reset clears both. Independent copies resume
               without shared mutable state. Allow a new nonnegative budget to reuse the
               immutable weights at slot zero with no carry. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R100";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy loadPlayback by player;
    verification def LoadPlayback {
        subject sut : Orion;
        doc /* Pause inside a cycle and at wrap. Reset one copy and compare the other against
               uninterrupted playback. Reuse a curve with a different budget after the
               original is destroyed. Reject negative budgets. */
        objective { verify loadPlayback; }
        @VerificationTrace {
            requirementId = "R100";
            subsystem = "loadPlayback";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Pausing preserves nonzero phase and fractional carry.";
            smtProof = "verification/smt/R100.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R101> corridorTopology {
        subject system : Orion;
        doc /* Build bidirectional segments only through declared junction keys at the segment
               level. Keep coincident or crossing geometry disconnected without shared keys.
               Retain parallel segments and distinguish project-validated generated junctions
               from explicit input junctions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R101";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy corridorTopology by editor;
    verification def CorridorTopology {
        subject sut : Orion;
        doc /* Cross different levels, join a validated same-level branch and keep an
               independent parallel segment. Reject dangling endpoints and retry. */
        objective { verify corridorTopology; }
        @VerificationTrace {
            requirementId = "R101";
            subsystem = "corridorTopology";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An explicit crossing on different levels cannot form a junction.";
            smtProof = "verification/smt/R101.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R102> corridorExclusions {
        subject system : Orion;
        doc /* Exclude each segment marked as a barrier, forbidden footprint or prohibited
               crossing. Reject nonfinite geometry, degenerate horizontal spans and invalid
               penalties even on excluded segments. Never invent a direct connection. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R102";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy corridorExclusions by editor;
    verification def CorridorExclusions {
        subject sut : Orion;
        doc /* Block each of three shortcuts independently, isolate a destination, reject
               malformed segments and restore access. */
        objective { verify corridorExclusions; }
        @VerificationTrace {
            requirementId = "R102";
            subsystem = "corridorExclusions";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A footprint exclusion alone prevents traversal despite an open crossing.";
            smtProof = "verification/smt/R102.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R103> constrainedPaths {
        subject system : Orion;
        doc /* Minimise total horizontal metres plus absolute rise times the project grade
               weight plus nonnegative segment penalties. Apply an inclusive absolute rise over
               run limit. Reject invalid costs or limits. Return ordered junctions and segments
               or explicit absence. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R103";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy constrainedPaths by editor;
    verification def ConstrainedPaths {
        subject sut : Orion;
        doc /* Compare hand-enumerated detours, a cheaper blocked shortcut, a steep route, the
               exact grade limit and an isolated endpoint. */
        objective { verify constrainedPaths; }
        @VerificationTrace {
            requirementId = "R103";
            subsystem = "constrainedPaths";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A cheaper blocked route cannot displace an eligible detour.";
            smtProof = "verification/smt/R103.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R104> routeOrdering {
        subject system : Orion;
        doc /* Break equal total cost ties by the lexicographically least full sequence of
               segment keys independent of insertion order. A route to its own start has zero
               cost and no segments. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R104";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy routeOrdering by editor;
    verification def RouteOrdering {
        subject sut : Orion;
        doc /* Reverse parallel and diamond inputs where the last edge alone would favour the
               other path. Check the empty path. */
        objective { verify routeOrdering; }
        @VerificationTrace {
            requirementId = "R104";
            subsystem = "routeOrdering";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal costs select the same smallest first differing key in either order.";
            smtProof = "verification/smt/R104.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R105> catchmentPartition {
        subject system : Orion;
        doc /* Process consumers in ascending canonical key order. Assign each whole request to
               the cheapest reachable eligible destination with sufficient remaining capacity,
               then by destination key. Debit only the chosen capacity. Mark each generated
               assignment inferred. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R105";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy catchmentPartition by editor;
    verification def CatchmentPartition {
        subject sut : Orion;
        doc /* Compare equal-cost destinations, an ineligible sink, a full sink and a farther
               fallback. Reject invalid capacity and retry. */
        objective { verify catchmentPartition; }
        @VerificationTrace {
            requirementId = "R105";
            subsystem = "catchmentPartition";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A reachable fallback receives a request too large for the preferred sink.";
            smtProof = "verification/smt/R105.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R106> catchmentBalance {
        subject system : Orion;
        doc /* Return one decision per canonical consumer with path or reason. Distinguish
               missing access, no eligible destination, no feasible path and insufficient
               capacity. Reconcile per-destination and unmatched microlitres to the
               deduplicated total including zero loads. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R106";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy catchmentBalance by editor;
    verification def CatchmentBalance {
        subject sut : Orion;
        doc /* Combine blocked, disconnected, ineligible and saturated sites with a served site
               and reconcile every volume. */
        objective { verify catchmentBalance; }
        @VerificationTrace {
            requirementId = "R106";
            subsystem = "catchmentBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Assigned and unmatched volumes partition total demand.";
            smtProof = "verification/smt/R106.py";
            component = "include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/RoutingTests.cpp";
        }
    }

    requirement <R107> supplyBoundaries {
        subject system : Orion;
        doc /* Distinguish imports and abstractions at declared ports. Require matching fluid,
               nonnegative offer and limit, one input per node and explicit project
               authorisation. Reject malformed or conflicting declarations without committing
               any part of the tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R107";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy supplyBoundaries by player;
    verification def SupplyBoundaries {
        subject sut : Orion;
        doc /* Submit import and abstraction together. Reject a class mismatch, negative offer
               and duplicate input. Retry and compare the committed balances. */
        objective { verify supplyBoundaries; }
        @VerificationTrace {
            requirementId = "R107";
            subsystem = "supplyBoundaries";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unauthorised abstraction cannot admit a positive offer.";
            smtProof = "verification/smt/R107.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R108> supplyAdmission {
        subject system : Orion;
        doc /* At each 60 Hz step admit at most the offered microlitres, step limit and opening
               space. Admit zero when unauthorised or unavailable. Report the rejected
               remainder outside both storage and overflow. Never accumulate missed supply. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R108";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy supplyAdmission by player;
    verification def SupplyAdmission {
        subject sut : Orion;
        doc /* Combine a near-full store, same-step demand and an overflow outlet. Disable and
               restore the feed and compare against an ordinary overflow offer. */
        objective { verify supplyAdmission; }
        @VerificationTrace {
            requirementId = "R108";
            subsystem = "supplyAdmission";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Insufficient opening space caps admission.";
            smtProof = "verification/smt/R108.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R109> pressureDistricts {
        subject system : Orion;
        doc /* Use only declared source-to-consumer loss pairs reachable through active
               directed connectivity from an eligible source. Compute residual metres from
               current source head less elevation and nonnegative route loss. Separate missing
               elevation from no feasible source. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R109";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pressureDistricts by editor;
    verification def PressureDistricts {
        subject sut : Orion;
        doc /* Compare a closed short route, a disabled source, a reachable tank and a missing
               elevation. Restore eligibility without advancing the design query. */
        objective { verify pressureDistricts; }
        @VerificationTrace {
            requirementId = "R109";
            subsystem = "pressureDistricts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Greater route loss reduces residual pressure head.";
            smtProof = "verification/smt/R109.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R110> pressureBands {
        subject system : Orion;
        doc /* Accept both endpoints of each nonnegative pressure interval. Distinguish low and
               high head. Select the source with least distance to the interval, then least
               loss, then least source ID. Preserve the chosen source and residual even when
               out of range. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R110";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pressureBands by editor;
    verification def PressureBands {
        subject sut : Orion;
        doc /* Compare both thresholds and sites above and below them. Tie two eligible sources
               and reject an inverted interval before retrying. */
        objective { verify pressureBands; }
        @VerificationTrace {
            requirementId = "R110";
            subsystem = "pressureBands";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An exact upper pressure limit is inside the permitted interval.";
            smtProof = "verification/smt/R110.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R111> storageSizing {
        subject system : Orion;
        doc /* For equal nonempty series of demand and refill in whole microlitres, net each
               slot simultaneously. Size starting full for the largest successive deficit after
               spilling surplus at capacity. Add the protected reserve and reject negative or
               overflowing values. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R111";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy storageSizing by editor;
    verification def StorageSizing {
        subject sut : Orion;
        doc /* Exercise an early surplus lost to spill followed by peak demand. Check a nonzero
               reserve, malformed series and capacity overflow. */
        objective { verify storageSizing; }
        @VerificationTrace {
            requirementId = "R111";
            subsystem = "storageSizing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A reserve and an initial deficit both contribute to required stock.";
            smtProof = "verification/smt/R111.py";
            component = "include/orion/Supply.h, src/orion/Supply.cpp";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R112> storageCycles {
        subject system : Orion;
        doc /* Report whether total refill covers total demand. For sustainable repetition size
               also for deficits spanning the cycle boundary. For persistent shortage retain
               the finite interval result and omit a repeating capacity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R112";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy storageCycles by editor;
    verification def StorageCycles {
        subject sut : Orion;
        doc /* Compare a wraparound peak, an exactly balanced rotation and chronic shortage.
               Check that feasible sizing never draws the reserve. */
        objective { verify storageCycles; }
        @VerificationTrace {
            requirementId = "R112";
            subsystem = "storageCycles";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A deficit across the wrap exceeds either isolated endpoint deficit.";
            smtProof = "verification/smt/R112.py";
            component = "include/orion/Supply.h, src/orion/Supply.cpp";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R113> catalogueSizing {
        subject system : Orion;
        doc /* Select the smallest permitted positive internal diameter in metres meeting
               inclusive rated litres per second, velocity in metres per second and head loss
               in metres. Use circular bore area and R73 linear whole-pipe resistance. Reject
               duplicate diameters and malformed entries. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R113";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy catalogueSizing by editor;
    verification def CatalogueSizing {
        subject sut : Orion;
        doc /* Permute the catalogue. Test exact velocity, rating and loss limits, increasing
               demand, prohibited rows and invalid resistance. */
        objective { verify catalogueSizing; }
        @VerificationTrace {
            requirementId = "R113";
            subsystem = "catalogueSizing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "At fixed positive flow a larger area lowers mean velocity.";
            smtProof = "verification/smt/R113.py";
            component = "include/orion/Supply.h, src/orion/Supply.cpp";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R114> observedBores {
        subject system : Orion;
        doc /* Keep an observed bore fixed with its supplied resistance and rating even outside
               the catalogue. Report inadequacy with calculated velocity and loss. Distinguish
               an exhausted catalogue from an inadequate observation. Preserve surveyed
               diameter evidence and label computed selections derived. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R114";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy observedBores by editor;
    verification def ObservedBores {
        subject sut : Orion;
        doc /* Supply a failing observed bore and a larger eligible alternative. Check retained
               diameter and origin against an exhausted catalogue and a valid observation. */
        objective { verify observedBores; }
        @VerificationTrace {
            requirementId = "R114";
            subsystem = "observedBores";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A deficient measured bore remains fixed despite a larger permitted candidate.";
            smtProof = "verification/smt/R114.py";
            component = "include/orion/Supply.h, src/orion/Supply.cpp";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R115> boostSelection {
        subject system : Orion;
        doc /* For a nonempty set of feasible downstream pressure readings propose the least
               allowed gain covering every positive deficit without exceeding any maximum head.
               Return passive for in-band branches and unresolved for missing routes, excessive
               head or insufficient gain range. Verify the resulting representable pressure
               at every branch before returning a gain. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R115";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy boostSelection by editor;
    verification def BoostSelection {
        subject sut : Orion;
        doc /* Compare passive, exact gain, conflicting branches, a minimum gain that
               overshoots and an unavailable path. Reject malformed gain limits and report
               unresolved when rounding leaves no representable solution. */
        objective { verify boostSelection; }
        @VerificationTrace {
            requirementId = "R115";
            subsystem = "boostSelection";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Gain equal to the deficit reaches the target head.";
            smtProof = "verification/smt/R115.py";
            component = "include/orion/Supply.h, src/orion/Supply.cpp";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R116> directedBoost {
        subject system : Orion;
        doc /* Only a successful boost proposal produces an inferred link in the supplied
               upstream-to-downstream direction. Force irreversible traversal without altering
               the input. Preserve passive geometry and prevent reverse flow when disabled. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R116";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy directedBoost by editor;
    verification def DirectedBoost {
        subject sut : Orion;
        doc /* Install the proposed pump under a reversed gradient, turn it off and restore
               forward service. Verify no edge is emitted for passive supply. */
        objective { verify directedBoost; }
        @VerificationTrace {
            requirementId = "R116";
            subsystem = "directedBoost";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An installed directed booster excludes reverse traversal while disabled.";
            smtProof = "verification/smt/R116.py";
            component = "include/orion/Supply.h, src/orion/Supply.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R117> isolationDesign {
        subject system : Orion;
        doc /* Evaluate each requested pipe outage independently from current controls, source
               eligibility, power, pump permissions, direction and enabled treatment stages.
               Match R84 reachability. Preserve live valves, stock, diagnostics and clock.
               Reject unknown link IDs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R117";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy isolationDesign by editor;
    verification def IsolationDesign {
        subject sut : Orion;
        doc /* Compare a single feed with a loop, a closed valve, a disabled source and a
               power-gated path. Reject an unknown link and compare the unchanged snapshot. */
        objective { verify isolationDesign; }
        @VerificationTrace {
            requirementId = "R117";
            subsystem = "isolationDesign";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An active backup retains connectivity after a primary closure.";
            smtProof = "verification/smt/R117.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R118> isolationImpact {
        subject system : Orion;
        doc /* Report initially isolated consumer IDs separately. For every requested outage
               report exactly those marked consumers reachable before and unreachable after
               removal, including empty impact sets. Exclude unmarked transit ports. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R118";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy isolationImpact by editor;
    verification def IsolationImpact {
        subject sut : Orion;
        doc /* Compare two independent cuts with a previously isolated consumer and an unmarked
               branch. Confirm no cumulative cuts or duplicate losses. */
        objective { verify isolationImpact; }
        @VerificationTrace {
            requirementId = "R118";
            subsystem = "isolationImpact";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A previously disconnected consumer is absent from the incremental outage set.";
            smtProof = "verification/smt/R118.py";
            component = "include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SupplyTests.cpp";
        }
    }

    requirement <R119> gravityProfiles {
        subject system : Orion;
        doc /* Fit the highest feasible invert at each ordered terrain sample within inclusive
               crown cover and optional invert bounds. Keep observed inverts surveyed and
               fixed. Label calculated inverts derived. Report the first incompatible sample
               without publishing a partial profile. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R119";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy gravityProfiles by editor;
    verification def GravityProfiles {
        subject sut : Orion;
        doc /* Fit variable ground, hold an observed inlet and reject an incompatible recorded
               bend. Check recovery and independent centreline heights. */
        objective { verify gravityProfiles; }
        @VerificationTrace {
            requirementId = "R119";
            subsystem = "gravityProfiles";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Crown cover and diameter both reduce the highest permitted invert.";
            smtProof = "verification/smt/R119.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R120> gravitySpans {
        subject system : Orion;
        doc /* Require a positive finite horizontal run and at least the specified nonnegative
               fall per horizontal metre on every downstream span including bends. Report the
               failing span when fall conflicts with a level bound. Return centreline
               elevations one radius above invert. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R120";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy gravitySpans by editor;
    verification def GravitySpans {
        subject sut : Orion;
        doc /* Test exact minimum fall, a midspan hump, a flat recorded span, duplicate plan
               points, rounding at large elevations and a feasible retry. */
        objective { verify gravitySpans; }
        @VerificationTrace {
            requirementId = "R120";
            subsystem = "gravitySpans";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An exact positive minimum grade implies downhill flow.";
            smtProof = "verification/smt/R120.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R121> collectorLoads {
        subject system : Orion;
        doc /* Aggregate nonnegative design litres per second once per canonical service key
               along directed converging branches. Reject conflicting repeats, ambiguous
               splits, duplicate pipes and cycles even without demand. Retain peak demand
               before bottlenecks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R121";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectorLoads by editor;
    verification def CollectorLoads {
        subject sut : Orion;
        doc /* Merge tributaries and repeat a service. Reject a conflicting load, a cycle and a
               split. Restore the original graph and compare totals. */
        objective { verify collectorLoads; }
        @VerificationTrace {
            requirementId = "R121";
            subsystem = "collectorLoads";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two distinct positive contributions exceed either branch alone.";
            smtProof = "verification/smt/R121.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R122> collectorBalance {
        subject system : Orion;
        doc /* Cap each collector by its rated flow. Forward only accepted loads. Reconcile
               unique input to received flow at explicit destinations, local overloads and
               disconnected flow without recounting rejected flow downstream. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R122";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectorBalance by editor;
    verification def CollectorBalance {
        subject sut : Orion;
        doc /* Overload an upstream branch and its trunk, add an unconnected site and an
               unmatched terminal and verify all losses once. */
        objective { verify collectorBalance; }
        @VerificationTrace {
            requirementId = "R122";
            subsystem = "collectorBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Removing a branch excess before the trunk prevents double counting.";
            smtProof = "verification/smt/R122.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R123> liftControl {
        subject system : Orion;
        doc /* For a declared rising main use opening wet-well microlitres to latch on at or
               above start and off at or below stop. Preserve the previous command between
               thresholds. Reject nonpositive bands or start above store capacity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R123";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy liftControl by player;
    verification def LiftControl {
        subject sut : Orion;
        doc /* Traverse both thresholds, hold in the band and restart a copied session. Reject
               equal and excessive thresholds and retry. */
        objective { verify liftControl; }
        @VerificationTrace {
            requirementId = "R123";
            subsystem = "liftControl";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Inside the hysteresis band the prior running command persists.";
            smtProof = "verification/smt/R123.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R124> liftPermissions {
        subject system : Orion;
        doc /* Gate wet-well dispatch by explicit power, pump permission, valve, damage and
               available opening stock. Retain the level command through power loss inside the
               band. Commit changes only with the hydraulic tick and report level command
               separately from actual flow. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R124";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy liftPermissions by player;
    verification def LiftPermissions {
        subject sut : Orion;
        doc /* Lose power and restore it inside the band. Reject a tick, compare state and
               retry. Block an empty well and a disabled pump. */
        objective { verify liftPermissions; }
        @VerificationTrace {
            requirementId = "R124";
            subsystem = "liftPermissions";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A retained running command without power cannot grant flow.";
            smtProof = "verification/smt/R124.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R125> risingMains {
        subject system : Orion;
        doc /* Admit only explicitly declared directed pumped links between compatible foul or
               combined stores with distinct project fluid keys, power binding, positive design
               flow within rating and gain within the pressure rating. Require gain for
               positive static elevation lift plus R73 linear loss at design flow. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R125";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy risingMains by player;
    verification def RisingMains {
        subject sut : Orion;
        doc /* Compare exact design gain with insufficient gain and pressure rating. Reject
               reversible, unpowered and surface connections and retain a neighbouring gravity
               branch. */
        objective { verify risingMains; }
        @VerificationTrace {
            requirementId = "R125";
            subsystem = "risingMains";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Positive static lift consumes part of the available gain.";
            smtProof = "verification/smt/R125.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R126> liftGrants {
        subject system : Orion;
        doc /* Subtract the maximum of zero, endpoint rise and downstream minus upstream
               head from pump gain. Divide by linear resistance and clamp the rate between
               zero and the valve-adjusted rating. Cap forward grants by
               remaining opening stock and receiving space. Never reverse or divert rejected
               rising-main transfers to overflow. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R126";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy liftGrants by player;
    verification def LiftGrants {
        subject sut : Orion;
        doc /* Fill a nearly full elevated receiver, oppose the pump, interrupt power and
               compare an independent gravity transfer. Confirm no diversion. */
        objective { verify liftGrants; }
        @VerificationTrace {
            requirementId = "R126";
            subsystem = "liftGrants";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A receiving space limit leaves the unaccepted lift volume upstream.";
            smtProof = "verification/smt/R126.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R127> sewerSeparation {
        subject system : Orion;
        doc /* Require distinct foul, combined and surface fluid identifiers. Reject ordinary
               links crossing fluid classes. Only explicit compatible conversion devices may
               transfer between them. A geometric crossing creates no connection. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R127";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy sewerSeparation by editor;
    verification def SewerSeparation {
        subject sut : Orion;
        doc /* Cross separate foul and surface links without transfer. Reject an ordinary
               interconnection and a mismatched device. Confirm a declared conversion. */
        objective { verify sewerSeparation; }
        @VerificationTrace {
            requirementId = "R127";
            subsystem = "sewerSeparation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A cross-class flow without a declared converter is barred.";
            smtProof = "verification/smt/R127.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Utility.cpp";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R128> sewerClearance {
        subject system : Orion;
        doc /* Compare straight centreline spans of distinct pipes in three dimensions,
               including spans at bends. Subtract both outside radii. Report both pipe and
               span identities when the wall gap is strictly below the project minimum.
               Exempt only spans incident at a shared node. Preserve the graph. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R128";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy sewerClearance by editor;
    verification def SewerClearance {
        subject sut : Orion;
        doc /* Compare a safe crossing, exact clearance, a skew near miss, parallel spans and a
               conflicting bend. Reject missing dimensions and retry. */
        objective { verify sewerClearance; }
        @VerificationTrace {
            requirementId = "R128";
            subsystem = "sewerClearance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A plan crossing with sufficient vertical clearance meets separation.";
            smtProof = "verification/smt/R128.py";
            component = "include/orion/Sewer.h, src/orion/Sewer.cpp";
            runtimeTest = "tests/SewerTests.cpp";
        }
    }

    requirement <R129> surfacePartition {
        subject system : Orion;
        doc /* Assign every finite terrain cell to an explicit inlet or boundary exit reachable
               over project-supplied, nonascending connections. Omitted edges are barriers.
               Keep cells with no reachable terminal in local storage. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R129";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surfacePartition by editor;
    verification def SurfacePartition {
        subject sut : Orion;
        doc /* Route a slope behind a wall, a closed depression and an explicit exit. Reject
               invalid elevations and missing endpoints. */
        objective { verify surfacePartition; }
        @VerificationTrace {
            requirementId = "R129";
            subsystem = "surfacePartition";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A closed depression retains all input when its exit is blocked.";
            smtProof = "verification/smt/R129.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R130> surfaceFlats {
        subject system : Orion;
        doc /* Prefer the fewest admissible hops and then the smallest terminal ID, including
               across flats. Keep terminals fixed. Duplicate edges and input order shall not
               affect assignment. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R130";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surfaceFlats by editor;
    verification def SurfaceFlats {
        subject sut : Orion;
        doc /* Reverse equal paths across a flat and repeat a seam edge. Retain a flat without
               an outlet. */
        objective { verify surfaceFlats; }
        @VerificationTrace {
            requirementId = "R130";
            subsystem = "surfaceFlats";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A shorter route wins and equal lengths select the smaller terminal ID.";
            smtProof = "verification/smt/R130.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R131> runoffYield {
        subject system : Orion;
        doc /* Multiply nonnegative whole nanometres of effective precipitation by positive
               whole square millimetres of area. Limit each input to 4294967295. Divide by
               one million for microlitres. Apply infiltration to whole input and retention
               to the remainder, each from 0 to 10000 basis points. Route only mobile water. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R131";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy runoffYield by player;
    verification def RunoffYield {
        subject sut : Orion;
        doc /* Apply one millimetre to a square metre of sealed and permeable terrain. Reject
               invalid fractions and zero area. */
        objective { verify runoffYield; }
        @VerificationTrace {
            requirementId = "R131";
            subsystem = "runoffYield";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One millimetre over one square metre gives one million microlitres.";
            smtProof = "verification/smt/R131.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R132> runoffCarry {
        subject system : Orion;
        doc /* Carry sub-microlitre precipitation and fractional infiltration and retention
               independently by source cell. Repeated small pulses shall give the same
               partition as their sum. Reject invalid updates atomically. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R132";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy runoffCarry by player;
    verification def RunoffCarry {
        subject sut : Orion;
        doc /* Compare split and combined pulses across a streaming change. Reject a mixed
               invalid pulse then retry. */
        objective { verify runoffCarry; }
        @VerificationTrace {
            requirementId = "R132";
            subsystem = "runoffCarry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two fractional pulses conserve whole volume and the remaining carry.";
            smtProof = "verification/smt/R132.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R133> inletAllocation {
        subject system : Orion;
        doc /* For an explicit stable-cell inlet reserve mobile stock and remaining receiver
               space once in ascending inlet ID order. Respect rating, power and enable state.
               Debit only the accepted volume. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R133";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy inletAllocation by player;
    verification def InletAllocation {
        subject sut : Orion;
        doc /* Compete at a shared cell and a limited receiver with reordered IDs. Block one
               inlet then restore it. */
        objective { verify inletAllocation; }
        @VerificationTrace {
            requirementId = "R133";
            subsystem = "inletAllocation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two bounded captures cannot overdraw the cell.";
            smtProof = "verification/smt/R133.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R134> inletIdentity {
        subject system : Orion;
        doc /* Share one cell budget across overlapping active tiles. Capture only the declared
               fluid at assigned inlet terminals. Keep unbound R80 rain capture separate and
               leave inactive cells unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R134";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy inletIdentity by player;
    verification def InletIdentity {
        subject sut : Orion;
        doc /* Repeat a seam ID, remove a tile, mix two classes and compare the legacy rain
               path. */
        objective { verify inletIdentity; }
        @VerificationTrace {
            requirementId = "R134";
            subsystem = "inletIdentity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A second tile cannot increase the shared capture budget.";
            smtProof = "verification/smt/R134.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R135> surchargeExchange {
        subject system : Orion;
        doc /* Process declared returns in ascending device ID order after capture. Reject
               boundary exit targets and grant zero to inactive cells. Limit each grant by
               requested microlitres, unreserved opening node stock and space below the cell
               ceiling including all mobile classes and retained water. Debit only accepted
               volume and preserve source class. Report separately from discharges. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R135";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surchargeExchange by player;
    verification def SurchargeExchange {
        subject sut : Orion;
        doc /* Share a limited cell across two devices. Refuse a full cell, reopen it and
               reject an incompatible declaration. Compare inactive and boundary targets,
               then retry against active storage. */
        objective { verify surchargeExchange; }
        @VerificationTrace {
            requirementId = "R135";
            subsystem = "surchargeExchange";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A return to the surface cancels the corresponding storage debit.";
            smtProof = "verification/smt/R135.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R136> surchargeTiming {
        subject system : Orion;
        doc /* Reserve all inlet grants before surface returns. Neither this tick’s inlet
               credits nor its returned stock may fund the opposite transfer. Commit surface,
               device and node changes together or none. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R136";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surchargeTiming by player;
    verification def SurchargeTiming {
        subject sut : Orion;
        doc /* Attempt immediate recapture and return of new credits. Reject an invalid late
               request and retry from the opening state. */
        objective { verify surchargeTiming; }
        @VerificationTrace {
            requirementId = "R136";
            subsystem = "surchargeTiming";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Returned stock cannot increase opening capture availability.";
            smtProof = "verification/smt/R136.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R137> floodContinuity {
        subject system : Orion;
        doc /* Keep mobile stock by fluid, retained water and fractional balances keyed by
               stable cell ID across active tile changes. Reject unknown remaps without
               replacing the active set. Reject direct rain on inactive cells while allowing
               routed arrivals there. Fresh sessions start dry with all cells active. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R137";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy floodContinuity by player;
    verification def FloodContinuity {
        subject sut : Orion;
        doc /* Stream overlapping and disjoint tiles out and back. Reject a bad remap, retry
               and compare a fresh field. */
        objective { verify floodContinuity; }
        @VerificationTrace {
            requirementId = "R137";
            subsystem = "floodContinuity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An inactive retained cell keeps its opening balance.";
            smtProof = "verification/smt/R137.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R138> surfaceExits {
        subject system : Orion;
        doc /* Book only mobile contributions routed to explicit boundary terminals as exports,
               by exit ID. Retain other mobile contributions even when their destination is
               outside the active window. Reconcile whole precipitation with infiltration,
               retention, storage and exports. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R138";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surfaceExits by player;
    verification def SurfaceExits {
        subject sut : Orion;
        doc /* Compare an exit with an unmounted inlet and a closed hollow. Reconcile all
               volumes and verify a dry step exports nothing. */
        objective { verify surfaceExits; }
        @VerificationTrace {
            requirementId = "R138";
            subsystem = "surfaceExits";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Retained and exported water equal the pre-stream volume.";
            smtProof = "verification/smt/R138.py";
            component = "include/orion/Drainage.h, src/orion/Drainage.cpp";
            runtimeTest = "tests/DrainageTests.cpp";
        }
    }

    requirement <R139> processChains {
        subject system : Orion;
        doc /* Validate declared feed and product classes against distinct storage ports.
               Dispatch treatment stages by ascending device ID. Bound grants by powered
               throughput, remaining opening feed and remaining product space. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R139";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy processChains by player;
    verification def ProcessChains {
        subject sut : Orion;
        doc /* Reject an incompatible product then compete for limited feed and space in
               reverse declaration order. */
        objective { verify processChains; }
        @VerificationTrace {
            requirementId = "R139";
            subsystem = "processChains";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An empty intermediate store supplies no same-step feed.";
            smtProof = "verification/smt/R139.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R140> processBuffers {
        subject system : Orion;
        doc /* Do not spend new product or reuse space freed by a debit until the following
               successful tick. Disabled stages retain their feed. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R140";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy processBuffers by player;
    verification def ProcessBuffers {
        subject sut : Orion;
        doc /* Run two serial stages through an empty buffer. Stop the second, fill the buffer
               and resume without same-step reuse. */
        objective { verify processBuffers; }
        @VerificationTrace {
            requirementId = "R140";
            subsystem = "processBuffers";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An opening-full buffer has no space for new product despite a debit.";
            smtProof = "verification/smt/R140.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R141> outletBudgets {
        subject system : Orion;
        doc /* Bind each operation outlet to one explicit receiving boundary with a nonnegative
               shared per-tick volume limit. Reserve ordinary releases before overflow,
               observing outlet ratings, stock and power. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R141";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy outletBudgets by player;
    verification def OutletBudgets {
        subject sut : Orion;
        doc /* Compete ordinary and overflow releases at a shared boundary. Reject a missing
               binding and negative budget. */
        objective { verify outletBudgets; }
        @VerificationTrace {
            requirementId = "R141";
            subsystem = "outletBudgets";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A remaining boundary allowance limits overflow after ordinary release.";
            smtProof = "verification/smt/R141.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R142> outletAccounting {
        subject system : Orion;
        doc /* Record accepted releases by outlet, boundary and fluid. Count signed link
               diversions and diverted external offers once through actual outlet releases.
               Leave unaccepted stock upstream. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R142";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy outletAccounting by player;
    verification def OutletAccounting {
        subject sut : Orion;
        doc /* Reverse a link feeding a full receiver. Share the boundary across classes and
               reconcile receiver totals with outlet grants. */
        objective { verify outletAccounting; }
        @VerificationTrace {
            requirementId = "R142";
            subsystem = "outletAccounting";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A diverted volume already credited to an outlet cannot increase its total again.";
            smtProof = "verification/smt/R142.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R143> dutySchedules {
        subject system : Orion;
        doc /* Resolve nonempty repeating source, pump and stage permission patterns at the
               zero-based successful tick modulo each pattern length. A rejected step cannot
               consume a slot. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R143";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dutySchedules by player;
    verification def DutySchedules {
        subject sut : Orion;
        doc /* Reject an unknown role and empty pattern. Fail and retry the cycle boundary. */
        objective { verify dutySchedules; }
        @VerificationTrace {
            requirementId = "R143";
            subsystem = "dutySchedules";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Retrying the same successful tick preserves the duty slot.";
            smtProof = "verification/smt/R143.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R144> dutyPermissions {
        subject system : Orion;
        doc /* Intersect schedule permissions with persistent operator settings and current
               supply, availability and damage. Restrict scheduled sources in connectivity and
               incoming offers. Duty changes must not erase manual settings. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R144";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dutyPermissions by player;
    verification def DutyPermissions {
        subject sut : Orion;
        doc /* Interrupt pump power, fail a pipe and disable a stage across on slots. Restore
               each independently. */
        objective { verify dutyPermissions; }
        @VerificationTrace {
            requirementId = "R144";
            subsystem = "dutyPermissions";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A scheduled permission cannot override a failed device.";
            smtProof = "verification/smt/R144.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R145> delayedReturns {
        subject system : Orion;
        doc /* Partition actual delivery by a declared return fraction from zero to 10000 basis
               points, carrying fractional microlitres per delivery node. Queue the whole
               return for a declared receiving node of the specified class. Count the rest as
               consumption. At explicitly disconnected services separate the return share
               from consumption. Without either policy count the full delivery as consumed. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R145";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy delayedReturns by player;
    verification def DelayedReturns {
        subject sut : Orion;
        doc /* Reject malformed bindings. Split repeated small deliveries and compare with one
               combined delivery. */
        objective { verify delayedReturns; }
        @VerificationTrace {
            requirementId = "R145";
            subsystem = "delayedReturns";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A consumed share and its pending remainder exhaust delivery.";
            smtProof = "verification/smt/R145.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R146> returnExpiry {
        subject system : Orion;
        doc /* Offer each queue once on the next successful tick in delivery node ID order. Use
               remaining receiver capacity after external admission. Record accepted and
               rejected volumes separately. Expire rejection without overflow. Preserve the
               queue on failure. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R146";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy returnExpiry by player;
    verification def ReturnExpiry {
        subject sut : Orion;
        doc /* Fail a tick with pending returns. Retry against a full receiver then restore
               space and check no expired volume is offered again. */
        objective { verify returnExpiry; }
        @VerificationTrace {
            requirementId = "R146";
            subsystem = "returnExpiry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A full receiver rejects the entire pending offer.";
            smtProof = "verification/smt/R146.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R147> systemLedger {
        subject system : Orion;
        doc /* Reconcile opening and closing network, surface and pending volumes every tick.
               Include admitted imports, externally diverted input, legacy rain capture and
               whole rainfall. Subtract consumption, leakage, infiltration, surface exports,
               outlet releases, disconnected and rejected returns. Cancel all internal transfers. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R147";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy systemLedger by player;
    verification def SystemLedger {
        subject sut : Orion;
        doc /* Run repeated operating periods with conversion, rain, a leak and an outage.
               Check each tick independently including stored and queued volumes. */
        objective { verify systemLedger; }
        @VerificationTrace {
            requirementId = "R147";
            subsystem = "systemLedger";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An internal transfer cancels from a two-store ledger with an import.";
            smtProof = "verification/smt/R147.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R148> ledgerLimits {
        subject system : Orion;
        doc /* Accumulate fluxes for the current reporting period and session in whole
               microlitres. Require a positive reporting period, defaulting to 5184000 ticks.
               Reset period totals at the first committed tick of each period. Reject
               negative or overflowing sums and any imbalance before publication. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R148";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy ledgerLimits by player;
    verification def LedgerLimits {
        subject sut : Orion;
        doc /* Force overflow after dispatch, verify the preceding diagnostics and retry.
               Compare running and period totals at rollover. */
        objective { verify ledgerLimits; }
        @VerificationTrace {
            requirementId = "R148";
            subsystem = "ledgerLimits";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A nonnegative increment above remaining signed capacity overflows.";
            smtProof = "verification/smt/R148.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R149> restartContinuity {
        subject system : Orion;
        doc /* Keep clock, device commands, rain balances, fractional remainders, queues and
               diagnostics in each Play copy. Pause preserves state, a paused manual step
               advances once and restart repeats the opening trace. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R149";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy restartContinuity by player;
    verification def RestartContinuity {
        subject sut : Orion;
        doc /* Pause, step, stop and restart through the registry. Compare initial and replayed
               grants and queues. */
        objective { verify restartContinuity; }
        @VerificationTrace {
            requirementId = "R149";
            subsystem = "restartContinuity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A paused manual step advances exactly one successful tick.";
            smtProof = "verification/smt/R149.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Simulation.cpp";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R150> operationIsolation {
        subject system : Orion;
        doc /* Isolate copies of one operating session. Stage surface remapping, rainfall,
               hydraulic controls, pending offers and accounting together. Failed ticks leave
               live balances, published rain and diagnostics unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R150";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy operationIsolation by player;
    verification def OperationIsolation {
        subject sut : Orion;
        doc /* Drive copies with different controls. Reject a late error after rain and retry
               from unchanged opening state. */
        objective { verify operationIsolation; }
        @VerificationTrace {
            requirementId = "R150";
            subsystem = "operationIsolation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Rejecting a proposed update preserves the opening balance.";
            smtProof = "verification/smt/R150.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/OperationTests.cpp";
        }
    }

    requirement <R151> networkBalance {
        subject system : Orion;
        doc /* Offer coupled head and signed flow iteration for declared junctions on branched
               and looped networks. Keep other heads prescribed. Preserve default hydraulic
               dispatch without a solve request. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R151";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy networkBalance by player;
    verification def NetworkBalance {
        subject sut : Orion;
        doc /* Compare parallel paths, a branch at minimum delivery pressure and reverse
               flow in a loop with analytic heads.
               Compare default grants. */
        objective { verify networkBalance; }
        @VerificationTrace {
            requirementId = "R151";
            subsystem = "networkBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal parallel branches each carry half the imposed demand.";
            smtProof = "verification/smt/R151.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Operation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R152> balanceResiduals {
        subject system : Orion;
        doc /* Measure signed closing minus opening stock less requested storage change at
               every free junction in microlitres. Measure the resistance-weighted mismatch
               between constrained rate and actual signed throughput for every pipe in metres.
               Require both absolute tolerances. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R152";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy balanceResiduals by player;
    verification def BalanceResiduals {
        subject sut : Orion;
        doc /* Change the storage target and constrain a pipe by available stock. Check
               equality and failed residual IDs. */
        objective { verify balanceResiduals; }
        @VerificationTrace {
            requirementId = "R152";
            subsystem = "balanceResiduals";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A positive storage change reduces the through-flow needed for continuity.";
            smtProof = "verification/smt/R152.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Operation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R153> solverLimits {
        subject system : Orion;
        doc /* Require finite nonnegative head and volume tolerances, a positive iteration cap
               and a prescribed anchor reachable from each free component over operating links.
               Identify invalid or singular inputs without advancing the session. Stop exhausted
               trials when the next effective junction heads are unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R153";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy solverLimits by player;
    verification def SolverLimits {
        subject sut : Orion;
        doc /* Check stalled heads and a converging retry. Remove the last anchor and close
               the only feed. Reject nonfinite tolerances then retry. */
        objective { verify solverLimits; }
        @VerificationTrace {
            requirementId = "R153";
            subsystem = "solverLimits";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An excessive residual bars commit and unchanged effective heads repeat the same deterministic residual.";
            smtProof = "verification/smt/R153.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Operation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R154> solverRollback {
        subject system : Orion;
        doc /* Run each trial from the same opening state. Publish only a converged candidate.
               Return iterations, affected IDs and available residuals on singularity,
               numerical failure or exhaustion. Preserve controls, diagnostics, surface and
               queues on failure. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R154";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy solverRollback by player;
    verification def SolverRollback {
        subject sut : Orion;
        doc /* Exhaust a one-trial limit then retry the same hydraulic and operating tick.
               Check snapshot and stock continuity. */
        objective { verify solverRollback; }
        @VerificationTrace {
            requirementId = "R154";
            subsystem = "solverRollback";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An exhausted unsuccessful trial preserves opening stock.";
            smtProof = "verification/smt/R154.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Operation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R155> scenarioValidation {
        subject system : Orion;
        doc /* Report scenario identity, assessed coverage, unreachable sites, capacity excess,
               unserved microlitres and pressure extrema from stable-ID samples. Retain signed
               conservation errors and compare their magnitudes. Report the assigned fraction
               only for a nonempty register with all assignments known. Preserve offending IDs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R155";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy scenarioValidation by editor;
    verification def ScenarioValidation {
        subject sut : Orion;
        doc /* Compare served and unreachable sites. Withhold coverage for an unknown
               assignment and retain known failures. */
        objective { verify scenarioValidation; }
        @VerificationTrace {
            requirementId = "R155";
            subsystem = "scenarioValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Positive unmet volume breaches a zero shortfall allowance.";
            smtProof = "verification/smt/R155.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R156> scenarioLimits {
        subject system : Orion;
        doc /* Apply inclusive project thresholds. Treat missing evidence, empty scenarios and
               absent limits as unevaluated. Retain failures even when other checks are
               missing. Reject invalid measurements. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R156";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy scenarioLimits by editor;
    verification def ScenarioLimits {
        subject sut : Orion;
        doc /* Test equality, absent values, missing limits and a failure beside unknown
               pressure. */
        objective { verify scenarioLimits; }
        @VerificationTrace {
            requirementId = "R156";
            subsystem = "scenarioLimits";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A missing limit cannot pass even with a zero measurement.";
            smtProof = "verification/smt/R156.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R157> generationBudgets {
        subject system : Orion;
        doc /* Measure generation duration, process peak resident bytes and each timed fixed
               step for a named versioned workload and hardware description. Exclude warm-up
               ticks. Preserve workload execution when profiling is disabled. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R157";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy generationBudgets by editor;
    verification def GenerationBudgets {
        subject sut : Orion;
        doc /* Run one-element and thousand-element synthetic workloads with profiling
               enabled and disabled. Compare resulting state and sample counts. */
        objective { verify generationBudgets; }
        @VerificationTrace {
            requirementId = "R157";
            subsystem = "generationBudgets";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Exceeding memory alone prevents a joint performance pass.";
            smtProof = "verification/smt/R157.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R158> latencyDistribution {
        subject system : Orion;
        doc /* Report nearest-rank median, 95th percentile and maximum latency in nanoseconds.
               Compare generation time, memory and 95th percentile independently to inclusive
               ceilings. Mark incomplete samples and missing limits unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R158";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy latencyDistribution by editor;
    verification def LatencyDistribution {
        subject sut : Orion;
        doc /* Use an ordered reference distribution and exceed each ceiling independently.
               Remove a sample. */
        objective { verify latencyDistribution; }
        @VerificationTrace {
            requirementId = "R158";
            subsystem = "latencyDistribution";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The nearest 95th percentile rank covers at least 95 percent.";
            smtProof = "verification/smt/R158.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R159> evidenceSelection {
        subject system : Orion;
        doc /* Filter inspection picks by independent service and evidence sets for one
               selected attribute. Keep absent or unresolved values explicitly unknown. Do not
               change other attributes on mixed assets. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R159";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy evidenceSelection by player;
    verification def EvidenceSelection {
        subject sut : Orion;
        doc /* Select a surveyed measurement and inferred geometry independently. Toggle
               unknowns and service exclusions. */
        objective { verify evidenceSelection; }
        @VerificationTrace {
            requirementId = "R159";
            subsystem = "evidenceSelection";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A hidden class remains invisible when its service is enabled.";
            smtProof = "verification/smt/R159.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Generation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R160> inspectionIsolation {
        subject system : Orion;
        doc /* Return a detached selection retaining original pick and stable feature
               identities including coincident and disconnected observations. Never mutate
               terrain, simulation, source fields or unrelated picks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R160";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy inspectionIsolation by player;
    verification def InspectionIsolation {
        subject sut : Orion;
        doc /* Select coincident features then restore all picks. Compare the source run and
               hydraulic state. */
        objective { verify inspectionIsolation; }
        @VerificationTrace {
            requirementId = "R160";
            subsystem = "inspectionIsolation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Hiding one pick leaves a distinct pick in the result.";
            smtProof = "verification/smt/R160.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Generation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R161> diagnosticTrace {
        subject system : Orion;
        doc /* Resolve a pick to a generation snapshot, selected field, transitive parents,
               source observations and review flags. Preserve method, units and run identity
               independently of simulated data. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R161";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy diagnosticTrace by player;
    verification def DiagnosticTrace {
        subject sut : Orion;
        doc /* Trace an inferred field through multiple parents to survey records and inspect a
               disputed observation. */
        objective { verify diagnosticTrace; }
        @VerificationTrace {
            requirementId = "R161";
            subsystem = "diagnosticTrace";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A derived child retains its parent source identifier.";
            smtProof = "verification/smt/R161.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Generation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R162> readingLifetime {
        subject system : Orion;
        doc /* Attach optional completed-step readings by stable feature and generation run.
               Distinguish missing values from zero, retain signed flow and units, and mark old
               sessions, runs or superseded steps stale. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R162";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy readingLifetime by player;
    verification def ReadingLifetime {
        subject sut : Orion;
        doc /* Reverse a link, inspect a measured zero and retain a pick across restart and
               generation replacement. */
        objective { verify readingLifetime; }
        @VerificationTrace {
            requirementId = "R162";
            subsystem = "readingLifetime";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A retained report from another session cannot be current.";
            smtProof = "verification/smt/R162.py";
            component = "include/orion/Validation.h, src/orion/Validation.cpp, src/orion/Generation.cpp";
            runtimeTest = "tests/ValidationTests.cpp";
        }
    }

    requirement <R163> studyClosure {
        subject system : Orion;
        doc /* Require exactly the pinned studies and direct parent key sets. Verify every payload
               and parent digest against the independent manifest. Reject duplicate studies,
               missing ancestors and cycles before composing assets. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R163";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy studyClosure by editor;
    verification def StudyClosure {
        subject sut : Orion;
        doc /* Reverse study order, omit a parent, corrupt a payload and introduce a two-study
               cycle. Restore the original bytes. */
        objective { verify studyClosure; }
        @VerificationTrace {
            requirementId = "R163";
            subsystem = "studyClosure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An incompatible parent prevents composition.";
            smtProof = "verification/smt/R163.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R164> studyCompatibility {
        subject system : Orion;
        doc /* Match per-study schema and source role plus common units, frame and policy version.
               Require independent private classification and explicit local permission for every
               private input. Retain private ancestry in the candidate. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R164";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy studyCompatibility by editor;
    verification def StudyCompatibility {
        subject sut : Orion;
        doc /* Mismatch each declaration independently. Reject a concealed private ancestor and
               permit the explicitly local replay. */
        objective { verify studyCompatibility; }
        @VerificationTrace {
            requirementId = "R164";
            subsystem = "studyCompatibility";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A private study requires permission for local composition.";
            smtProof = "verification/smt/R164.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R165> semanticBindings {
        subject system : Orion;
        doc /* Assign each globally unique asset key one service, kind, study and nonzero ID.
               Allocate port, pipe and converter IDs in sorted key order. Reserve installed IDs and
               probe deterministically within a bounded namespace. Reject exhaustion without
               changing R92 generation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R165";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy semanticBindings by editor;
    verification def SemanticBindings {
        subject sut : Orion;
        doc /* Collide reserved and generated identities in a small range. Preserve two coincident
               ports and reject exhaustion. */
        objective { verify semanticBindings; }
        @VerificationTrace {
            requirementId = "R165";
            subsystem = "semanticBindings";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A reserved identity cannot be assigned to a new asset.";
            smtProof = "verification/smt/R165.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R166> assemblyReplay {
        subject system : Orion;
        doc /* Publish a new immutable candidate only after complete validation. Canonical bytes
               shall bind study metadata, evidence, typed IDs, joins and service decisions.
               Equivalent input permutations reproduce identical bytes. A failed replacement leaves
               retained snapshots unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R166";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy assemblyReplay by editor;
    verification def AssemblyReplay {
        subject sut : Orion;
        doc /* Reverse fragments, compare bytes and digests, vary an assignment and reject a
               malformed replacement. */
        objective { verify assemblyReplay; }
        @VerificationTrace {
            requirementId = "R166";
            subsystem = "assemblyReplay";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A failed assembly cannot replace a retained snapshot.";
            smtProof = "verification/smt/R166.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R167> fieldComposition {
        subject system : Orion;
        doc /* Accept direct observations only from pinned survey studies under their own dataset
               key. Never accept commissioned or simulated values as direct observations. Require
               R88–R91 field validation and preserve unresolved disagreements and source
               references. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R167";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy fieldComposition by player;
    verification def FieldComposition {
        subject sut : Orion;
        doc /* Merge two conflicting surveys and keep both observations for review. Reject an
               estimate presented as an observation. */
        objective { verify fieldComposition; }
        @VerificationTrace {
            requirementId = "R167";
            subsystem = "fieldComposition";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A matching value on a different field cannot support surveyed status.";
            smtProof = "verification/smt/R167.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R168> assemblyLineage {
        subject system : Orion;
        doc /* Resolve field parents across fragments. Preserve unknown values, versioned inference
               and derivation, explicit assumptions and transitive parents. Reject duplicate field
               definitions, unknown parents and unsupported survey selections. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R168";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy assemblyLineage by player;
    verification def AssemblyLineage {
        subject sut : Orion;
        doc /* Compose a measured location and assumed offset into an inferred pipe. Drop a parent,
               duplicate a definition and retry. */
        objective { verify assemblyLineage; }
        @VerificationTrace {
            requirementId = "R168";
            subsystem = "assemblyLineage";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A computed child cannot discard an unresolved parent.";
            smtProof = "verification/smt/R168.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R169> interfaceJoins {
        subject system : Orion;
        doc /* Bind ordinary joins only to explicit distinct ports of matching service and fluid.
               Respect inlet and outlet direction, permit reversal only with bidirectional
               endpoints and validate route geometry. Never connect by coincidence or a crossing. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R169";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy interfaceJoins by editor;
    verification def InterfaceJoins {
        subject sut : Orion;
        doc /* Cross two independent routes, reverse a directed join and reject incompatible fluid
               or geometry. */
        objective { verify interfaceJoins; }
        @VerificationTrace {
            requirementId = "R169";
            subsystem = "interfaceJoins";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Compatible overlapping assets need an explicit connection.";
            smtProof = "verification/smt/R169.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R170> conversionInterfaces {
        subject system : Orion;
        doc /* Require an explicitly named, allowed, directed recipe for every fluid change. Match
               both endpoint classes, forbid reverse conversion and retain a typed converter
               separate from ordinary links. Do not enable treatment by assembly. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R170";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy conversionInterfaces by editor;
    verification def ConversionInterfaces {
        subject sut : Orion;
        doc /* Reject an implicit change, wrong recipe and reversed transfer. Keep one correct
               converter outside the pipe graph. */
        objective { verify conversionInterfaces; }
        @VerificationTrace {
            requirementId = "R170";
            subsystem = "conversionInterfaces";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An ordinary link cannot carry a change of fluid class.";
            smtProof = "verification/smt/R170.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R171> assemblyInventory {
        subject system : Orion;
        doc /* Partition the registered consumer and service pairs into commissioned, unresolved or
               excluded decisions exactly once. Require a matching port only for commissioned
               decisions and a nonempty reason for each other outcome. Reject missing, repeated or
               foreign decisions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R171";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy assemblyInventory by editor;
    verification def AssemblyInventory {
        subject sut : Orion;
        doc /* Resolve two services for one consumer, preserve explicit exclusions and reject
               duplicate and missing decisions. */
        objective { verify assemblyInventory; }
        @VerificationTrace {
            requirementId = "R171";
            subsystem = "assemblyInventory";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Classified and outstanding keys partition a bounded request count.";
            smtProof = "verification/smt/R171.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R172> assemblyQuantities {
        subject system : Orion;
        doc /* For each service and disposition accumulate nonnegative known microlitres per common
               interval and count unknown requests independently. Include zero requests and reject
               signed overflow before publication. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R172";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy assemblyQuantities by editor;
    verification def AssemblyQuantities {
        subject sut : Orion;
        doc /* Compare unknown and zero requests across dispositions. Reject overflow by one
               microlitre and retry at the exact limit. */
        objective { verify assemblyQuantities; }
        @VerificationTrace {
            requirementId = "R172";
            subsystem = "assemblyQuantities";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The last representable unit fits but one more must be rejected.";
            smtProof = "verification/smt/R172.py";
            component = "include/orion/Assembly.h, src/orion/Assembly.cpp, src/orion/Generation.cpp, src/orion/GenerationInternal.h, src/orion/GenerationFile.cpp";
            runtimeTest = "tests/AssemblyTests.cpp";
        }
    }

    requirement <R173> supplyFrontiers {
        subject system : Orion;
        doc /* Require one bounded offer per declared source. Match imports to the potable class
               and abstractions to a distinct raw class. Gate source activity by eligibility,
               permission, availability, positive offer and limit. Cap admission by offer, limit
               and opening space. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R173";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy supplyFrontiers by player;
    verification def SupplyFrontiers {
        subject sut : Orion;
        doc /* Disable an eligible source and restore it. Check limits, full storage and a class
               mismatch. */
        objective { verify supplyFrontiers; }
        @VerificationTrace {
            requirementId = "R173";
            subsystem = "supplyFrontiers";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unavailable supply boundary cannot grant an offer.";
            smtProof = "verification/smt/R173.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R174> potableInterfaces {
        subject system : Orion;
        doc /* Require potable consumers to be terminal sinks, never sources. Accept raw to potable
               transitions only through explicit directed treatment stages with matching endpoint
               classes and equipment permissions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R174";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy potableInterfaces by player;
    verification def PotableInterfaces {
        subject sut : Orion;
        doc /* Reject a raw bypass and a consumer feed. Enable treatment and compare processed
               volume with the disabled case. */
        objective { verify potableInterfaces; }
        @VerificationTrace {
            requirementId = "R174";
            subsystem = "potableInterfaces";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A raw feed cannot reach potable storage by an ordinary transfer.";
            smtProof = "verification/smt/R174.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R175> sharedTrunks {
        subject system : Orion;
        doc /* Group district submissions by explicit physical edge key. Require one compatible
               service and pressure zone per edge. Count each consumer once per edge and reject
               inconsistent or missing slot profiles. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R175";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy sharedTrunks by editor;
    verification def SharedTrunks {
        subject sut : Orion;
        doc /* Permute two district submissions with one repeated consumer. Change zone and load
               separately and retry. */
        objective { verify sharedTrunks; }
        @VerificationTrace {
            requirementId = "R175";
            subsystem = "sharedTrunks";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A duplicated consumer contributes once to the combined slot.";
            smtProof = "verification/smt/R175.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R176> coincidentSizing {
        subject system : Orion;
        doc /* Sum nonnegative unique loads per slot with checked arithmetic. Size using the peak
               simultaneous litres per second. Retain agreed surveyed bore constraints even if
               inadequate. Reject conflicting observations. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R176";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy coincidentSizing by editor;
    verification def CoincidentSizing {
        subject sut : Orion;
        doc /* Compare offset peaks and simultaneous peaks. Preserve an undersized observation,
               reject conflicting measurements and overflow. */
        objective { verify coincidentSizing; }
        @VerificationTrace {
            requirementId = "R176";
            subsystem = "coincidentSizing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A simultaneous peak cannot exceed the sum of separate peaks.";
            smtProof = "verification/smt/R176.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R177> storageContinuity {
        subject system : Orion;
        doc /* Replay ordered slots from declared opening stock. Protect the slot reserve during
               withdrawal and admit refill only into opening space. Report delivered, unmet,
               admitted, closing and reserve compliance in microlitres. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R177";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy storageContinuity by player;
    verification def StorageContinuity {
        subject sut : Orion;
        doc /* Replay two passes with delayed refill and exact reserve equality. Check opening
               space and a shortfall. */
        objective { verify storageContinuity; }
        @VerificationTrace {
            requirementId = "R177";
            subsystem = "storageContinuity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An accepted refill fits the opening space.";
            smtProof = "verification/smt/R177.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R178> reserveSizing {
        subject system : Orion;
        doc /* Size a full opening store for one pass and for indefinite repetition under the same
               ordering. Cover changing reserve floors. Mark net deficits infeasible for repetition
               and reject unrepresentable capacities. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R178";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy reserveSizing by player;
    verification def ReserveSizing {
        subject sut : Orion;
        doc /* Compare the minimum wrapping capacity with one unit less. Check a chronic deficit, a
               changing reserve and overflow. */
        objective { verify reserveSizing; }
        @VerificationTrace {
            requirementId = "R178";
            subsystem = "reserveSizing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A repeated net deficit cannot restore the opening stock.";
            smtProof = "verification/smt/R178.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R179> jointPressure {
        subject system : Orion;
        doc /* Rebuild connected hydraulic components on each trial with current valve, boost and
               equipment settings. Balance declared free junctions against fixed heads and report
               failed components without publishing trial readings. Retain solved components. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R179";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy jointPressure by editor;
    verification def JointPressure {
        subject sut : Orion;
        doc /* Join two branches, change directed gain and compare pressures. Include an unanchored
               independent component. */
        objective { verify jointPressure; }
        @VerificationTrace {
            requirementId = "R179";
            subsystem = "jointPressure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Delivery at excessive pressure cannot pass the joint check.";
            smtProof = "verification/smt/R179.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R180> distributionBands {
        subject system : Orion;
        doc /* Classify solved consumer heads against both inclusive project limits. Report
               committed delivery and remaining rated link capacity separately. Keep missing
               requests and unsolved readings absent. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R180";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy distributionBands by editor;
    verification def DistributionBands {
        subject sut : Orion;
        doc /* Exercise lower and upper violations, exact limits, unknown demand and an unsolved
               junction. */
        objective { verify distributionBands; }
        @VerificationTrace {
            requirementId = "R180";
            subsystem = "distributionBands";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A pressure exactly on the lower bound is in band.";
            smtProof = "verification/smt/R180.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R181> supplyContingency {
        subject system : Orion;
        doc /* Recompute directed reachability and actual bounded delivery after independent valve
               closures, source losses and pump outages. Report known shortfall and
               distinguish disconnected, reachable unserved and partial consumers. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R181";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy supplyContingency by player;
    verification def SupplyContingency {
        subject sut : Orion;
        doc /* Close a primary main, exercise a limited alternate, interrupt its pump and remove a
               source. Check the delivery partitions. */
        objective { verify supplyContingency; }
        @VerificationTrace {
            requirementId = "R181";
            subsystem = "supplyContingency";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An alternate feed cannot deliver beyond spare capacity.";
            smtProof = "verification/smt/R181.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R182> distributionReplay {
        subject system : Orion;
        doc /* Start each trial from the original graph, stock and controls. Carry committed state
               between requested ticks within a trial. Reject unknown or mistyped outages and
               preserve the baseline after all trials. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R182";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy distributionReplay by player;
    verification def DistributionReplay {
        subject sut : Orion;
        doc /* Repeat the baseline after a failure and an outage. Compare opening-dependent grants
               and closing stock. */
        objective { verify distributionReplay; }
        @VerificationTrace {
            requirementId = "R182";
            subsystem = "distributionReplay";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The baseline retains its opening stock after an isolated trial.";
            smtProof = "verification/smt/R182.py";
            component = "include/orion/Distribution.h, src/orion/Distribution.cpp, src/orion/HydraulicInternal.h, src/orion/Supply.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h, src/orion/Validation.cpp";
            runtimeTest = "tests/DistributionTests.cpp";
        }
    }

    requirement <R183> collectorContinuation {
        subject system : Orion;
        doc /* Find a minimum-cost permitted downstream extension from a sanitary start to an
               eligible same-class terminal. Exclude upstream identities, class changes and cyclic
               routes. Reject malformed identities and negative or nonfinite costs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R183";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectorContinuation by editor;
    verification def CollectorContinuation {
        subject sut : Orion;
        doc /* Offer a cheap cycle, forbidden upstream shortcut, wrong class and valid detour.
               Remove the eligible terminal. */
        objective { verify collectorContinuation; }
        @VerificationTrace {
            requirementId = "R183";
            subsystem = "collectorContinuation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A cyclic extension cannot complete a collector.";
            smtProof = "verification/smt/R183.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R184> extensionBounds {
        subject system : Orion;
        doc /* Settle each junction at most once up to a positive project limit. Resolve ties by
               stable node and link identities. Distinguish search exhaustion from an unreachable
               terminal and publish no partial path. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R184";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy extensionBounds by editor;
    verification def ExtensionBounds {
        subject sut : Orion;
        doc /* Reverse equal-cost input order, exhaust the search budget and retry. */
        objective { verify extensionBounds; }
        @VerificationTrace {
            requirementId = "R184";
            subsystem = "extensionBounds";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A settled count at the search limit cannot admit another junction.";
            smtProof = "verification/smt/R184.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R185> profileCompatibility {
        subject system : Orion;
        doc /* Fit ordered gravity reaches at shared horizontal endpoints and continuous inverts.
               Check per-span grade, cover and minimum bore. Preserve observed inverts and
               diameters. Report incompatible joints separately from local failures. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R185";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy profileCompatibility by editor;
    verification def ProfileCompatibility {
        subject sut : Orion;
        doc /* Fit a falling pair with a measured downstream joint and reject a discontinuity,
               insufficient cover, adverse fall and undersized bore. */
        objective { verify profileCompatibility; }
        @VerificationTrace {
            requirementId = "R185";
            subsystem = "profileCompatibility";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Unknown clearance prevents a confirmed gravity profile.";
            smtProof = "verification/smt/R185.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R186> collectionClearance {
        subject system : Orion;
        doc /* Compare fitted walls with independent three-dimensional spans using outside
               diameters and minimum gap. Exempt only incident spans at declared joints. Separate
               unknown geometry or diameter from known conflicts. Neither may pass automatic
               acceptance. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R186";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectionClearance by editor;
    verification def CollectionClearance {
        subject sut : Orion;
        doc /* Compare a clear crossing, missing depth, absent outside diameter and a known
               overlap. Keep an adjacent joint clear. */
        objective { verify collectionClearance; }
        @VerificationTrace {
            requirementId = "R186";
            subsystem = "collectionClearance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A fixed joint with unequal invert elevations cannot be continuous.";
            smtProof = "verification/smt/R186.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R187> transferStations {
        subject system : Orion;
        doc /* Admit pumped origins only at permitted sites with a directed first reach to an
               eligible receiver and a complete downstream path. Require compatible sanitary
               classes, valid level thresholds and installed gain covering rise and design loss
               within the pump rating. Bind the rising reach to one well. Reject a second
               dispatch path through that reach while allowing shared downstream gravity links. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R187";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferStations by player;
    verification def TransferStations {
        subject sut : Orion;
        doc /* Check exact required gain and one smaller gain. Reject blocked sites and
               incompatible or missing receivers. Reject a gravity path through a pump and
               accept the same path joining downstream. */
        objective { verify transferStations; }
        @VerificationTrace {
            requirementId = "R187";
            subsystem = "transferStations";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A level request cannot energize an unpowered transfer.";
            smtProof = "verification/smt/R187.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R188> transferDuty {
        subject system : Orion;
        doc /* Apply opening start and stop thresholds with hysteresis. Gate actual rising-main
               dispatch by duty, equipment availability and power. Preserve undelivered opening
               stock through outages. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R188";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferDuty by player;
    verification def TransferDuty {
        subject sut : Orion;
        doc /* Lose power at start level, suspend duty, restore pumping inside the hysteresis band
               and stop at the lower threshold. */
        objective { verify transferDuty; }
        @VerificationTrace {
            requirementId = "R188";
            subsystem = "transferDuty";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Installed gain equal to rise plus rated loss meets the required head.";
            smtProof = "verification/smt/R188.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R189> terminalReservations {
        subject system : Orion;
        doc /* Reserve every traversed link and terminal once per slot across gravity and pumped
               offers in increasing origin ID order. Limit each admission by remaining capacity
               along its complete path. Reset budgets between slots. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R189";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy terminalReservations by editor;
    verification def TerminalReservations {
        subject sut : Orion;
        doc /* Compete for a final unit at a shared terminal and at a shared reach. Repeat with a
               fresh budget. */
        objective { verify terminalReservations; }
        @VerificationTrace {
            requirementId = "R189";
            subsystem = "terminalReservations";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Reserved and remaining capacity sum to the terminal limit.";
            smtProof = "verification/smt/R189.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R190> collectionReceipts {
        subject system : Orion;
        doc /* Require one complete acyclic same-class path per origin. Partition every opening
               volume into admitted, equipment-blocked and capacity excess. Report receipts and
               unused limits by identity without counting intermediate transfers as receipts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R190";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectionReceipts by editor;
    verification def CollectionReceipts {
        subject sut : Orion;
        doc /* Reconcile both origins with remaining capacity. Reject a cycle, missing budget and
               wrong terminal class. */
        objective { verify collectionReceipts; }
        @VerificationTrace {
            requirementId = "R190";
            subsystem = "collectionReceipts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Dispatch and path limits partition opening stock without double counting.";
            smtProof = "verification/smt/R190.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R191> collectionPersistence {
        subject system : Orion;
        doc /* Carry each origin’s unprocessed stock into the following slot. Accept typed returns
               only into remaining finite space after dispatch. Publish stock, level commands and
               tick together. A rejected slot preserves the complete previous state. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R191";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectionPersistence by player;
    verification def CollectionPersistence {
        subject sut : Orion;
        doc /* Stop the works, retain returns, reject a wrong-class input and retry from the same
               opening state. */
        objective { verify collectionPersistence; }
        @VerificationTrace {
            requirementId = "R191";
            subsystem = "collectionPersistence";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A failed collection tick retains opening stock.";
            smtProof = "verification/smt/R191.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R192> collectionSurcharge {
        subject system : Orion;
        doc /* Route excess arrivals only to explicitly configured same-class surcharge devices up
               to their shared slot limits. Report rejected volume independently. Conserve opening
               plus incoming as terminal receipt, retained stock, surcharge and rejection. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R192";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy collectionSurcharge by player;
    verification def CollectionSurcharge {
        subject sut : Orion;
        doc /* Fill a well without a device, share a bounded compatible outlet and reject a class
               mismatch. Reconcile every origin. */
        objective { verify collectionSurcharge; }
        @VerificationTrace {
            requirementId = "R192";
            subsystem = "collectionSurcharge";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Surcharge and rejection partition overflow after available space is filled.";
            smtProof = "verification/smt/R192.py";
            component = "include/orion/Collection.h, src/orion/Collection.cpp, src/orion/Sewer.cpp, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/CollectionTests.cpp";
        }
    }

    requirement <R193> stormOwnership {
        subject system : Orion;
        doc /* Assign each disjoint footprint in square millimetres once to its highest exposed
               patch. Require equal projected areas and a unique highest elevation per footprint.
               Keep covered patches available for routing. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R193";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormOwnership by editor;
    verification def StormOwnership {
        subject sut : Orion;
        doc /* Split a partial roof overlap. Verify that one millimetre on a square metre
               contributes one litre in total and that covered ground can still convey water.
               Reject ties at the top and inconsistent areas. */
        objective { verify stormOwnership; }
        @VerificationTrace {
            requirementId = "R193";
            subsystem = "stormOwnership";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Roof and remaining exposed area partition the footprint.";
            smtProof = "verification/smt/R193.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R194> stormConnectivity {
        subject system : Orion;
        doc /* Allow flow only across declared unblocked neighbours on the same level. Require a
               matching exit mask for every open boundary. Resolve flats by hop count then
               terminal ID and preserve sealed depressions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R194";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormConnectivity by editor;
    verification def StormConnectivity {
        subject sut : Orion;
        doc /* Reverse equal routes, block one edge and split levels. Reject an unmasked
               export and conflicting barrier declarations for the same pair. */
        objective { verify stormConnectivity; }
        @VerificationTrace {
            requirementId = "R194";
            subsystem = "stormConnectivity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A blocked or cross-level edge cannot convey water.";
            smtProof = "verification/smt/R194.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R195> stormSources {
        subject system : Orion;
        doc /* Require exactly one live or scenario depth in nanometres per active exposed patch
               each tick, including explicit zero. Reject missing, overlapping, inactive and
               covered inputs atomically. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R195";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormSources by player;
    verification def StormSources {
        subject sut : Orion;
        doc /* Compare live and scripted pulses. Retry missing and duplicate depths without losing
               stock. */
        objective { verify stormSources; }
        @VerificationTrace {
            requirementId = "R195";
            subsystem = "stormSources";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A patch cannot accept two simultaneous rain sources.";
            smtProof = "verification/smt/R195.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R196> stormCarry {
        subject system : Orion;
        doc /* Preserve fractional depth, infiltration and retention by stable patch through dry
               ticks, source changes and window remaps. Do not transfer ownership to a covered
               patch during unloading. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R196";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormCarry by player;
    verification def StormCarry {
        subject sut : Orion;
        doc /* Split a pulse across remapping and compare against one pulse with the same total. */
        objective { verify stormCarry; }
        @VerificationTrace {
            requirementId = "R196";
            subsystem = "stormCarry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Splitting a depth pulse preserves whole volume and remainder.";
            smtProof = "verification/smt/R196.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R197> stormBindings {
        subject system : Orion;
        doc /* Activate only explicitly commissioned surveyed or inferred inlets with a positive
               whole tick rating, one inlet terminal and a runoff or combined receiver. Preserve
               surveyed or inferred basis independently of permission. Indicative features stay
               passive. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R197";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormBindings by player;
    verification def StormBindings {
        subject sut : Orion;
        doc /* Contrast a surveyed passive feature with an inferred inlet. Reject foul ports,
               missing cells and zero ratings. */
        objective { verify stormBindings; }
        @VerificationTrace {
            requirementId = "R197";
            subsystem = "stormBindings";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A commissioned inlet requires a compatible receiver and positive rating.";
            smtProof = "verification/smt/R197.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R198> stormCapture {
        subject system : Orion;
        doc /* Reserve mobile water in ascending inlet ID order after rainfall. Limit each
               grant by rating and shared opening port space. Combined ports take runoff
               first and may then take combined water. Separate runoff ports take only
               runoff. Skip inactive cells and closed devices. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R198";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormCapture by player;
    verification def StormCapture {
        subject sut : Orion;
        doc /* Compete for one patch and one receiver, close the first inlet and check residual
               water and class separation. */
        objective { verify stormCapture; }
        @VerificationTrace {
            requirementId = "R198";
            subsystem = "stormCapture";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Successive grants share opening stock and receiving space.";
            smtProof = "verification/smt/R198.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R199> stormReturns {
        subject system : Orion;
        doc /* After capture decisions, reserve surcharge in ascending route ID order
               against opening port stock. Credit only the declared patch and preserve the
               port class. Exclude new receipts and returned water from further dispatch
               this tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R199";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormReturns by player;
    verification def StormReturns {
        subject sut : Orion;
        doc /* Return to a working inlet and verify next-tick recapture only. */
        objective { verify stormReturns; }
        @VerificationTrace {
            requirementId = "R199";
            subsystem = "stormReturns";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A same-tick return is unavailable to the opening inlet.";
            smtProof = "verification/smt/R199.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R200> stormBackpressure {
        subject system : Orion;
        doc /* Share remaining surface return space including retained water across devices. Leave
               refused volume at the port for full or inactive patches. Reject negative requests
               and exit destinations without publishing partial changes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R200";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormBackpressure by player;
    verification def StormBackpressure {
        subject sut : Orion;
        doc /* Fill a cell, remap it away, reject a late invalid request and retry. */
        objective { verify stormBackpressure; }
        @VerificationTrace {
            requirementId = "R200";
            subsystem = "stormBackpressure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Inactive or full patches leave the requested opening stock untouched.";
            smtProof = "verification/smt/R200.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R201> stormBalance {
        subject system : Orion;
        doc /* Report whole microlitres of rain, infiltration, retained and mobile stock, port
               stock, capture, return and exports by exit per catchment. Require both surface and
               port balances before publication. Count retention once within surface stock.
               Paired capture and return cancel across the two accounts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R201";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormBalance by player;
    verification def StormBalance {
        subject sut : Orion;
        doc /* Reconcile simultaneous internal transfers, infiltration, retention and one named
               boundary. */
        objective { verify stormBalance; }
        @VerificationTrace {
            requirementId = "R201";
            subsystem = "stormBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A paired capture cancels across surface and pipe stocks.";
            smtProof = "verification/smt/R201.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R202> stormRollover {
        subject system : Orion;
        doc /* Close an interval by returning its accumulated ledger and carrying closing stocks
               into the next opening. Preserve depressions, port stock, active window and
               fractional remainders. Reject arithmetic overflow atomically. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R202";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormRollover by player;
    verification def StormRollover {
        subject sut : Orion;
        doc /* Cross two reports with ponding and a fractional pulse. Exercise a failed aggregate
               and recovery. */
        objective { verify stormRollover; }
        @VerificationTrace {
            requirementId = "R202";
            subsystem = "stormRollover";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Carrying the first closing stock cancels the interval boundary.";
            smtProof = "verification/smt/R202.py";
            component = "include/orion/Storm.h, src/orion/Storm.cpp, include/orion/Drainage.h, src/orion/Drainage.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/StormTests.cpp";
        }
    }

    requirement <R203> worksRecipes {
        subject system : Orion;
        doc /* Compile exactly one typed recipe and nonempty repeating duty per stage under a
               works policy. Require distinct feed and product ports, matching declared classes
               and a positive rating. A mapped site grants no permission. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R203";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksRecipes by editor;
    verification def WorksRecipes {
        subject sut : Orion;
        doc /* Reject missing, extra and mismatched recipes, aliased stores and absent duties.
               Accept a typed two-stage chain. */
        objective { verify worksRecipes; }
        @VerificationTrace {
            requirementId = "R203";
            subsystem = "worksRecipes";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A treatment stage needs an explicit recipe.";
            smtProof = "verification/smt/R203.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R204> worksInterlocks {
        subject system : Orion;
        doc /* Process only when the recipe and manual control are enabled, duty is active and
               assigned power is present. A manual command cannot override a disabled recipe.
               Advance schedules only on successful ticks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R204";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksInterlocks by player;
    verification def WorksInterlocks {
        subject sut : Orion;
        doc /* Run disabled and permitted stages side by side. Remove and restore power across a
               duty boundary and preserve manual changes. */
        objective { verify worksInterlocks; }
        @VerificationTrace {
            requirementId = "R204";
            subsystem = "worksInterlocks";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Any missing treatment interlock prevents processing.";
            smtProof = "verification/smt/R204.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R205> worksHeadroom {
        subject system : Orion;
        doc /* Reserve each stage in ascending ID order against remaining opening feed, whole tick
               rating and unreserved opening product space. A withdrawal does not create same-tick
               processing space. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R205";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksHeadroom by editor;
    verification def WorksHeadroom {
        subject sut : Orion;
        doc /* Compete for shared feed and product capacity. Withdraw from a full product tank and
               verify deferred processing. */
        objective { verify worksHeadroom; }
        @VerificationTrace {
            requirementId = "R205";
            subsystem = "worksHeadroom";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Product reservation cannot exceed opening headroom.";
            smtProof = "verification/smt/R205.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R206> worksBuffers {
        subject system : Orion;
        doc /* Report opening and closing stocks by stage and actual conversion in whole
               microlitres. Preserve backlog through maintenance. Newly produced water cannot
               supply another stage, delivery or ordinary release until the next tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R206";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksBuffers by player;
    verification def WorksBuffers {
        subject sut : Orion;
        doc /* Run a serial chain across maintenance and compare reported stores to network stock
               at both endpoints. */
        objective { verify worksBuffers; }
        @VerificationTrace {
            requirementId = "R206";
            subsystem = "worksBuffers";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "New product cannot fund a downstream opening withdrawal.";
            smtProof = "verification/smt/R206.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R207> serviceFractions {
        subject system : Orion;
        doc /* Split accepted delivery once by delivery node using zero to 10000 basis points and
               separate integer remainders. Report delivered, consumed, queued and disconnected
               volumes separately. A disconnected share cannot also have a return route. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R207";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy serviceFractions by player;
    verification def ServiceFractions {
        subject sut : Orion;
        doc /* Request more than available. Compare split and whole deliveries, including a
               disconnected service, and reject double assignment. Check a 9999 basis point
               share at the maximum signed volume. */
        objective { verify serviceFractions; }
        @VerificationTrace {
            requirementId = "R207";
            subsystem = "serviceFractions";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One fractional share belongs to either a queue or a disconnection.";
            smtProof = "verification/smt/R207.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R208> serviceExpiry {
        subject system : Orion;
        doc /* Offer each connected queue exactly once on the next successful tick to its typed
               receiver. Report offered, admitted and expired portions even with no new demand.
               Never queue rejected stock again. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R208";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy serviceExpiry by player;
    verification def ServiceExpiry {
        subject sut : Orion;
        doc /* Share limited receiver space across services, retry a failed tick and verify that a
               later empty tick cannot repeat the offer. */
        objective { verify serviceExpiry; }
        @VerificationTrace {
            requirementId = "R208";
            subsystem = "serviceExpiry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One due offer partitions into admission and expiry with no residual.";
            smtProof = "verification/smt/R208.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R209> worksAuthority {
        subject system : Orion;
        doc /* Bind every outlet to a named boundary ID and nonnegative simulated tick limit.
               Under a works policy deny release by default even when manually enabled. Reject
               permission for an unknown outlet. Preserve manual controls on legacy plans
               without a works policy. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R209";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksAuthority by editor;
    verification def WorksAuthority {
        subject sut : Orion;
        doc /* Reject missing routes and limits. Issue an enable command to an unapproved outlet
               and confirm zero release. Compare against the same request on a legacy plan. */
        objective { verify worksAuthority; }
        @VerificationTrace {
            requirementId = "R209";
            subsystem = "worksAuthority";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A mapped route with capacity still requires release permission.";
            smtProof = "verification/smt/R209.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R210> worksReceipts {
        subject system : Orion;
        doc /* Share one boundary budget across ordinary releases and overflow. Reserve ordinary
               requests first. Report source class, reason, permission, actual volume and
               remaining boundary capacity. Reset limits each tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R210";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksReceipts by player;
    verification def WorksReceipts {
        subject sut : Orion;
        doc /* Compete a treated release and untreated overflow for one budget. Check separate
               classes, reason and receipts over two ticks. */
        objective { verify worksReceipts; }
        @VerificationTrace {
            requirementId = "R210";
            subsystem = "worksReceipts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two outlet classes share the remaining boundary capacity.";
            smtProof = "verification/smt/R210.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R211> worksBalance {
        subject system : Orion;
        doc /* Reconcile stores, surface water and pending queues in tick, period and session
               ledgers. Count disconnected returns separately from consumption and expiry.
               Internal conversion, capture from persistent cells and accepted returns cancel.
               Count capture from an external rain snapshot once as an input. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R211";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksBalance by player;
    verification def WorksBalance {
        subject sut : Orion;
        doc /* Combine rainfall, a hydraulic transfer, treatment, delayed delivery and release.
               Independently sum final stocks at a period boundary. */
        objective { verify worksBalance; }
        @VerificationTrace {
            requirementId = "R211";
            subsystem = "worksBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Conversion and accepted returns cancel when pending water is included.";
            smtProof = "verification/smt/R211.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R212> worksRollback {
        subject system : Orion;
        doc /* Publish hydraulic, surface, works and receiver state together only after all ledger
               checks. On late failure preserve the previous clock, controls, service carries,
               queues, reports and caller rain snapshot. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R212";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy worksRollback by player;
    verification def WorksRollback {
        subject sut : Orion;
        doc /* Overflow a ledger after trial surface capture and release. Compare a corrected
               retry against an untouched session including stock, carries and weather. */
        objective { verify worksRollback; }
        @VerificationTrace {
            requirementId = "R212";
            subsystem = "worksRollback";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A rejected trial preserves both return carry and clock.";
            smtProof = "verification/smt/R212.py";
            component = "include/orion/Operation.h, src/orion/Operation.cpp, src/orion/Works.cpp, include/orion/Hydraulics.h, src/orion/Hydraulics.cpp, src/orion/HydraulicsValidate.cpp, src/orion/HydraulicsGraph.h";
            runtimeTest = "tests/WorksTests.cpp";
        }
    }

    requirement <R213> bundleEncoding {
        subject system : Orion;
        doc /* Encode schema 1 with exact profile key and payload plus canonical assembly bytes
               covering topology, typed identities, units, policy, seed, parent hashes and field
               evidence. Require exact agreement with independent assembly and profile pins. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R213";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy bundleEncoding by editor;
    verification def BundleEncoding {
        subject sut : Orion;
        doc /* Round trip binary settings. Reject altered schema, parent digest, profile key and
               trailing bytes. */
        objective { verify bundleEncoding; }
        @VerificationTrace {
            requirementId = "R213";
            subsystem = "bundleEncoding";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Stale content cannot pass bundle validation.";
            smtProof = "verification/smt/R213.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R214> bundleClosure {
        subject system : Orion;
        doc /* Decode pinned settings through the project adapter and validate the opening
               hydraulic operation. Match converter IDs and directed endpoints exactly. Require
               a works policy for converters or discharge outlets and resolve each referenced
               flood cell before publication. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R214";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy bundleClosure by player;
    verification def BundleClosure {
        subject sut : Orion;
        doc /* Reject incomplete settings and mismatched converter references before publication.
               Recover with complete bindings. */
        objective { verify bundleClosure; }
        @VerificationTrace {
            requirementId = "R214";
            subsystem = "bundleClosure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Acceptance requires complete typed bindings.";
            smtProof = "verification/smt/R214.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R215> installationConflicts {
        subject system : Orion;
        doc /* Require distinct nonzero IDs across assembly bindings, inlets, surface returns
               and outlets. Reject IDs reserved by the base graph or scene before changing
               the installed snapshot. Never renumber during installation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R215";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy installationConflicts by editor;
    verification def InstallationConflicts {
        subject sut : Orion;
        doc /* Collide each namespace separately, including an inlet specified in the profile.
               Reject an orphan flood cell and recover with valid settings. Preserve the
               previous installation on failure. */
        objective { verify installationConflicts; }
        @VerificationTrace {
            requirementId = "R215";
            subsystem = "installationConflicts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A rejected installation preserves the installed identity.";
            smtProof = "verification/smt/R215.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R216> installationReaders {
        subject system : Orion;
        doc /* Replace the optional installation only after validation. Retain immutable readers
               and semantic selection keys across replacement and detach without changing the
               base. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R216";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy installationReaders by player;
    verification def InstallationReaders {
        subject sut : Orion;
        doc /* Hold a reader during replacement and removal. Compare keys and opening state. */
        objective { verify installationReaders; }
        @VerificationTrace {
            requirementId = "R216";
            subsystem = "installationReaders";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Detached installations cannot supply new readers.";
            smtProof = "verification/smt/R216.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R217> playCopies {
        subject system : Orion;
        doc /* Copy the installed opening operation for each Play instance. A paused step shall
               leave water, controls and elapsed ticks unchanged. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R217";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy playCopies by player;
    verification def PlayCopies {
        subject sut : Orion;
        doc /* Advance two copies independently and compare the resumed session with a control. */
        objective { verify playCopies; }
        @VerificationTrace {
            requirementId = "R217";
            subsystem = "playCopies";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A paused session does not advance its water clock.";
            smtProof = "verification/smt/R217.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R218> playRestart {
        subject system : Orion;
        doc /* Stop shall discard live state. Restart from the accepted opening with fresh session
               identity, controls, stocks, queues and clock. Never persist simulation balances
               into the bundle. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R218";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy playRestart by player;
    verification def PlayRestart {
        subject sut : Orion;
        doc /* Queue a return and change a control. Stop and restart, then compare with fresh
               Play. */
        objective { verify playRestart; }
        @VerificationTrace {
            requirementId = "R218";
            subsystem = "playRestart";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A successful restart requires the opening state.";
            smtProof = "verification/smt/R218.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R219> publicationPicks {
        subject system : Orion;
        doc /* Select original observations by dataset, feature, asset key and field separately from
               generated bindings by kind, identity and field. Preserve method lineage and review
               flags. Never attach simulation to an original pick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R219";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy publicationPicks by player;
    verification def PublicationPicks {
        subject sut : Orion;
        doc /* Resolve coincident measured and inferred records. Reject mismatched types and
               retain parent observations. */
        objective { verify publicationPicks; }
        @VerificationTrace {
            requirementId = "R219";
            subsystem = "publicationPicks";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A coincident original observation cannot receive a generated reading.";
            smtProof = "verification/smt/R219.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R220> publicationReadings {
        subject system : Orion;
        doc /* Expose a reading only while installation, Play session and completed tick match the
               captured frame. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R220";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy publicationReadings by player;
    verification def PublicationReadings {
        subject sut : Orion;
        doc /* Suppress retained readings after a step, restart or replacement even with identical
               bytes. */
        objective { verify publicationReadings; }
        @VerificationTrace {
            requirementId = "R220";
            subsystem = "publicationReadings";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A displayed reading requires the installed run, active session and completed tick.";
            smtProof = "verification/smt/R220.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R221> exportAncestry {
        subject system : Orion;
        doc /* Compute sharing eligibility over the complete declared source graph. Omit denied
               payloads and every dependent product. Reject missing parents and cycles. Export
               retrieval instructions only with separate permission. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R221";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy exportAncestry by editor;
    verification def ExportAncestry {
        subject sut : Orion;
        doc /* Exclude a branch with a restricted grandparent and retain an unrelated public
               product. */
        objective { verify exportAncestry; }
        @VerificationTrace {
            requirementId = "R221";
            subsystem = "exportAncestry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An excluded ancestor prevents sharing its dependent product.";
            smtProof = "verification/smt/R221.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R222> sourceRecovery {
        subject system : Orion;
        doc /* Require exact offline payload membership and pinned digests for the requested
               manifest before returning reconstructed data. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R222";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy sourceRecovery by player;
    verification def SourceRecovery {
        subject sut : Orion;
        doc /* Reconstruct the eligible subset alone and reject missing, unexpected and changed
               bytes. */
        objective { verify sourceRecovery; }
        @VerificationTrace {
            requirementId = "R222";
            subsystem = "sourceRecovery";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Matching membership cannot authorise changed bytes.";
            smtProof = "verification/smt/R222.py";
            component = "include/orion/OperatingBundle.h, src/orion/OperatingBundle.cpp";
            runtimeTest = "tests/OperatingBundleTests.cpp";
        }
    }

    requirement <R223> replayEvents {
        subject system : Orion;
        doc /* Merge demand, weather and control writes by one-based tick, channel and ID. Reject
               duplicate writes, unknown targets and events outside the declared horizon. Apply
               each merged tick once in hydraulic dispatch order. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R223";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy replayEvents by editor;
    verification def ReplayEvents {
        subject sut : Orion;
        doc /* Permute independent writes, duplicate a valve command and reference an absent node.
               Correct and retry. */
        objective { verify replayEvents; }
        @VerificationTrace {
            requirementId = "R223";
            subsystem = "replayEvents";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Conflicting control writes cannot pass scenario execution.";
            smtProof = "verification/smt/R223.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R224> replayCompletion {
        subject system : Orion;
        doc /* Start every named seeded replay from a fresh copy of the common opening operation.
               Expose only completed steps to the observer. Return a result only after exactly the
               declared positive tick count. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R224";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy replayCompletion by player;
    verification def ReplayCompletion {
        subject sut : Orion;
        doc /* Repeat a closure and recovery across a reporting boundary. Interrupt observation
               and retry without changing the opening. */
        objective { verify replayCompletion; }
        @VerificationTrace {
            requirementId = "R224";
            subsystem = "replayCompletion";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A partial replay cannot certify its horizon.";
            smtProof = "verification/smt/R224.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R225> districtRegister {
        subject system : Orion;
        doc /* Audit every expected service in every measured interval against the full district
               register. Missing samples stay unknown. Retain measured breaches beside missing
               evidence and reject unregistered samples. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R225";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy districtRegister by editor;
    verification def DistrictRegister {
        subject sut : Orion;
        doc /* Omit a service and overload a neighbour. Confirm both findings and no full coverage
               claim. */
        objective { verify districtRegister; }
        @VerificationTrace {
            requirementId = "R225";
            subsystem = "districtRegister";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A known failure dominates missing metrics.";
            smtProof = "verification/smt/R225.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R226> districtVerdicts {
        subject system : Orion;
        doc /* Report assignment coverage, isolation, capacity excess, delivery shortfall,
               pressure and residuals by district and interval. Compare inclusive limits. A known
               breach dominates incomplete data across districts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R226";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy districtVerdicts by player;
    verification def DistrictVerdicts {
        subject sut : Orion;
        doc /* Check equality at both pressure bounds, an isolated service, missing intervals and
               recovery to a complete pass. */
        objective { verify districtVerdicts; }
        @VerificationTrace {
            requirementId = "R226";
            subsystem = "districtVerdicts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An exact pressure boundary is within inclusive limits.";
            smtProof = "verification/smt/R226.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R227> classConservation {
        subject system : Orion;
        doc /* Reconcile opening stock, external credits, external debits, typed conversions and
               closing stock in whole microlitres for each class and the independent combined
               ledger on every tick. Reject negative quantities, overflow and duplicate transfer
               identities. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R227";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy classConservation by editor;
    verification def ClassConservation {
        subject sut : Orion;
        doc /* Mask a one-unit class loss with another class gain. Duplicate a conversion and
               overflow a combined stock. */
        objective { verify classConservation; }
        @VerificationTrace {
            requirementId = "R227";
            subsystem = "classConservation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal opposite class errors cannot satisfy per-class balance.";
            smtProof = "verification/smt/R227.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R228> enduranceContinuity {
        subject system : Orion;
        doc /* Require at least two complete periods with continuous class stocks across
               boundaries. Compare every tick with a restarted series from the same opening and
               retain the first missing, divergent or unbalanced tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R228";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy enduranceContinuity by player;
    verification def EnduranceContinuity {
        subject sut : Orion;
        doc /* Replay two periods, break continuity at the boundary and truncate or change only
               the restart. */
        objective { verify enduranceContinuity; }
        @VerificationTrace {
            requirementId = "R228";
            subsystem = "enduranceContinuity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Complete periods alone cannot excuse a stock discontinuity.";
            smtProof = "verification/smt/R228.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R229> workloadProcesses {
        subject system : Orion;
        doc /* Run generation, loading, warm-up and coupled ticks in a fresh process per trial.
               Retain workload version, graph counts, build, machine, renderer, process identity,
               peak resident bytes and raw nanosecond samples. Reject child failure. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R229";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy workloadProcesses by editor;
    verification def WorkloadProcesses {
        subject sut : Orion;
        doc /* Observe distinct child processes, check warm-up exclusion and reject an interrupted
               load. */
        objective { verify workloadProcesses; }
        @VerificationTrace {
            requirementId = "R229";
            subsystem = "workloadProcesses";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two accepted trials require distinct child processes and complete timings.";
            smtProof = "verification/smt/R229.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R230> workloadSeries {
        subject system : Orion;
        doc /* Require matching workload metadata and exact trial and sample counts. Withhold
               timing approval on incomplete or mixed evidence. Apply inclusive generation, memory
               and nearest-rank p95 ceilings per trial and report loading separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R230";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy workloadSeries by player;
    verification def WorkloadSeries {
        subject sut : Orion;
        doc /* Mix renderers and truncate one series. Test equality and one nanosecond over the
               latency budget. */
        objective { verify workloadSeries; }
        @VerificationTrace {
            requirementId = "R230";
            subsystem = "workloadSeries";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Nearest rank p95 leaves at most five percent above its rank.";
            smtProof = "verification/smt/R230.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R231> acceptanceIdentity {
        subject system : Orion;
        doc /* Bind each named scenario and benchmark result to a versioned policy, candidate and
               source digests and independently pinned exact report bytes including verdict. Treat
               stale or substituted evidence as unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R231";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy acceptanceIdentity by editor;
    verification def AcceptanceIdentity {
        subject sut : Orion;
        doc /* Change a candidate, policy, report body or verdict. Substitute a proxy workload and
               restore matching evidence. */
        objective { verify acceptanceIdentity; }
        @VerificationTrace {
            requirementId = "R231";
            subsystem = "acceptanceIdentity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Passing evidence from a different candidate cannot authorise release.";
            smtProof = "verification/smt/R231.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R232> acceptanceDecision {
        subject system : Orion;
        doc /* Require a nonempty mandatory register including scenario and benchmark evidence.
               Preserve supplied reports, missing checks and measured failures. Authorise only
               complete passing mandatory evidence. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R232";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy acceptanceDecision by player;
    verification def AcceptanceDecision {
        subject sut : Orion;
        doc /* Combine failed and missing results, restore a matching pass and retain optional
               evidence for review. */
        objective { verify acceptanceDecision; }
        @VerificationTrace {
            requirementId = "R232";
            subsystem = "acceptanceDecision";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Mandatory failures and missing results both withhold acceptance.";
            smtProof = "verification/smt/R232.py";
            component = "include/orion/Acceptance.h, src/orion/Acceptance.cpp";
            runtimeTest = "tests/AcceptanceTests.cpp";
        }
    }

    requirement <R233> serviceCensus {
        subject system : Orion;
        doc /* Require one nonempty canonical consumer and service pair per request. Retain every
               key once in lexical order. Partition the selected central volumes into positive,
               explicit zero and unknown. Count no unknown volume in any band. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R233";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy serviceCensus by editor;
    verification def ServiceCensus {
        subject sut : Orion;
        doc /* Shuffle two services at one consumer with a zero and an unknown. Reject a duplicate
               and restore the census. */
        objective { verify serviceCensus; }
        @VerificationTrace {
            requirementId = "R233";
            subsystem = "serviceCensus";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unknown request cannot disappear from a complete census.";
            smtProof = "verification/smt/R233.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R234> censusTotals {
        subject system : Orion;
        doc /* Add selected daily low, central and high volumes separately by service in checked
               whole microlitres. Omit totals for entirely unknown services. Refuse signed
               64-bit overflow before returning any census. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R234";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy censusTotals by player;
    verification def CensusTotals {
        subject sut : Orion;
        doc /* Combine the largest valid estimate with zero and one. Separate two services, then
               retry without the overflow. */
        objective { verify censusTotals; }
        @VerificationTrace {
            requirementId = "R234";
            subsystem = "censusTotals";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A positive addition to a maximum service total exceeds signed storage.";
            smtProof = "verification/smt/R234.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R235> demandObservations {
        subject system : Orion;
        doc /* Retain original source values, dataset, feature, datum and scope for each direct
               field. Accept only direct whole uL/day quantities from zero through 9007199254740991
               on the matching consumer and service. Reject preselected measurements.
               Preserve conflicting measurements for review without automatic imputation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R235";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy demandObservations by editor;
    verification def DemandObservations {
        subject sut : Orion;
        doc /* Retain two conflicting meters and an adjacent observed outline. Omit a source
               context, restore it and confirm the conflicting readings remain unresolved.
               Reject preselection, fractions and the first out-of-range integer. */
        objective { verify demandObservations; }
        @VerificationTrace {
            requirementId = "R235";
            subsystem = "demandObservations";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A geometrically coincident inferred asset lacks direct observation authority.";
            smtProof = "verification/smt/R235.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R236> demandLineage {
        subject system : Orion;
        doc /* Validate field parents, units and method versions through the generation contract.
               Require an explicit list of considered alternatives for each inferred field,
               possibly empty. Keep unknown fields unclassified. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R236";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy demandLineage by player;
    verification def DemandLineage {
        subject sut : Orion;
        doc /* Infer a category from a derived field with a surveyed ancestor. Remove its source
               or alternatives, then restore both and inspect the ancestry. */
        objective { verify demandLineage; }
        @VerificationTrace {
            requirementId = "R236";
            subsystem = "demandLineage";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A parent without evidence blocks a supported derivation.";
            smtProof = "verification/smt/R236.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R237> envelopeBounds {
        subject system : Orion;
        doc /* Validate each supplied profile revision, eligibility category and uL/day units.
               Require nonnegative whole low, central and high values in ascending inclusive
               order. Keep estimates separate from direct quantities. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R237";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy envelopeBounds by editor;
    verification def EnvelopeBounds {
        subject sut : Orion;
        doc /* Reverse bounds and change units, then allow three equal values. Confirm a measured
               zero overrides an eligible estimate. */
        objective { verify envelopeBounds; }
        @VerificationTrace {
            requirementId = "R237";
            subsystem = "envelopeBounds";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A central estimate is bounded by the ordered endpoints.";
            smtProof = "verification/smt/R237.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R238> profileEligibility {
        subject system : Orion;
        doc /* Use a profile only when the consumer classification matches its declared category.
               Preserve eligible assumptions with their revision. Keep unprofiled, unmatched and
               unresolved requests unknown in the absence of a measurement. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R238";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy profileEligibility by player;
    verification def ProfileEligibility {
        subject sut : Orion;
        doc /* Withhold a profile and change its classification. Restore the match and compare
               selected volumes without changing observed fields. */
        objective { verify profileEligibility; }
        @VerificationTrace {
            requirementId = "R238";
            subsystem = "profileEligibility";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unmatched profile cannot supply a missing measurement.";
            smtProof = "verification/smt/R238.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R239> weightedShares {
        subject system : Orion;
        doc /* Split a nonnegative daily volume between unique eligible keys of one service by
               integer weight. Award spare microlitres by descending exact fractional remainder
               and lexical key. Retain zero-weight rows. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R239";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy weightedShares by editor;
    verification def WeightedShares {
        subject sut : Orion;
        doc /* Permute tied keys, compare unequal fractions and verify an exact sum at maximum
               budget. */
        objective { verify weightedShares; }
        @VerificationTrace {
            requirementId = "R239";
            subsystem = "weightedShares";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An odd equal split requires a remainder award.";
            smtProof = "verification/smt/R239.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R240> shareValidation {
        subject system : Orion;
        doc /* Reject negative volumes or weights, duplicate or mixed service keys,
               weight sums above 4294967295 and positive budgets without positive weight.
               Permit a zero total for a zero budget. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R240";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy shareValidation by player;
    verification def ShareValidation {
        subject sut : Orion;
        doc /* Submit empty, mixed, duplicate and all-zero sets. Repair the weights and compare
               the allocation with a clean run. */
        objective { verify shareValidation; }
        @VerificationTrace {
            requirementId = "R240";
            subsystem = "shareValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A positive allocation requires positive total weight.";
            smtProof = "verification/smt/R240.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R241> dailyPulses {
        subject system : Orion;
        doc /* Construct independent playback for each known service from a selected envelope
               band. Require equal intervals dividing 5184000 ticks at 60 Hz and an expanded
               weight sum from 1 to 4294967295. Carry division remainders into the next tick.
               Reject invalid bands or incompatible schedules. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R241";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dailyPulses by editor;
    verification def DailyPulses {
        subject sut : Orion;
        doc /* Reconcile a non-divisible daily budget at midnight across equal intervals
               with unequal weights. Check explicit zero, unknown exclusion and all three bands. */
        objective { verify dailyPulses; }
        @VerificationTrace {
            requirementId = "R241";
            subsystem = "dailyPulses";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Quotient and carry reconstruct the supplied daily volume.";
            smtProof = "verification/smt/R241.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R242> pulseContinuity {
        subject system : Orion;
        doc /* Preserve the next tick and exact remainder across pause, interval boundaries and
               independent session copies. Reset phase and carry on explicit restart. Retain one-
               tick weights for existing load cycles. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R242";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy pulseContinuity by player;
    verification def PulseContinuity {
        subject sut : Orion;
        doc /* Pause mid-interval, copy the cursor, cross an interval and restart one copy.
               Compare repeated slots with explicit expansion and check midnight continuity. */
        objective { verify pulseContinuity; }
        @VerificationTrace {
            requirementId = "R242";
            subsystem = "pulseContinuity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A paused cursor preserves its fractional remainder.";
            smtProof = "verification/smt/R242.py";
            component = "include/orion/Demand.h, src/orion/Demand.cpp, include/orion/Routing.h, src/orion/Routing.cpp";
            runtimeTest = "tests/DemandTests.cpp";
        }
    }

    requirement <R243> feedPortfolio {
        subject system : Orion;
        doc /* Require unique explicit boundary IDs with typed offers, availability, permission,
               nonnegative per-tick limit and finite whole microlitre budget. Retain direct source
               references separately from versioned inferred feeds and assumed imports. No
               proximity binding. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R243";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy feedPortfolio by editor;
    verification def FeedPortfolio {
        subject sut : Orion;
        doc /* Reject an unbound marker and duplicate feed. Repair the portfolio and inspect the
               original evidence labels. */
        objective { verify feedPortfolio; }
        @VerificationTrace {
            requirementId = "R243";
            subsystem = "feedPortfolio";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An explicit surveyed port without permission cannot admit an offer.";
            smtProof = "verification/smt/R243.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R244> feedBudget {
        subject system : Orion;
        doc /* Cap each offer by remaining budget, tick limit and receiving room. Debit actual
               admitted volume once. Keep unavailable imports and rejected volume external across
               consecutive ticks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R244";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy feedBudget by player;
    verification def FeedBudget {
        subject sut : Orion;
        doc /* Fill a boundary partly, interrupt admission, resume and exhaust its budget. Check
               rejection leaves the next opening unchanged. */
        objective { verify feedBudget; }
        @VerificationTrace {
            requirementId = "R244";
            subsystem = "feedBudget";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Unadmitted offers leave the finite budget available.";
            smtProof = "verification/smt/R244.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R245> mainFrontiers {
        subject system : Orion;
        doc /* Extend explicitly eligible potable sources through permitted directed corridors of
               matching fluid only. Reject invalid edges. Preserve excluded and incompatible
               corridors without treating geometry as connectivity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R245";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy mainFrontiers by editor;
    verification def MainFrontiers {
        subject sut : Orion;
        doc /* Pass over a cheaper forbidden shortcut, a raw crossing and a reverse-only link.
               Open a valid extension and replay. */
        objective { verify mainFrontiers; }
        @VerificationTrace {
            requirementId = "R245";
            subsystem = "mainFrontiers";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A cheaper forbidden route cannot lower an eligible route cost.";
            smtProof = "verification/smt/R245.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R246> mainPaths {
        subject system : Orion;
        doc /* Retain each requested key with a directed source path or explicit hold. Minimise
               positive integer cost with stable source and corridor identity ties. Preserve route
               decisions under input permutation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R246";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy mainPaths by player;
    verification def MainPaths {
        subject sut : Orion;
        doc /* Shuffle equal paths through a loop and restore an isolated request. Compare edge
               order, source and unresolved reasons. */
        objective { verify mainPaths; }
        @VerificationTrace {
            requirementId = "R246";
            subsystem = "mainPaths";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A positive loop cannot improve a shortest path.";
            smtProof = "verification/smt/R246.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R247> jointMainLoads {
        subject system : Orion;
        doc /* Accumulate concurrent whole service grants and refill at each routed reach exactly
               once per demand key. Require common time grids, reject overflow and recompute all
               peaks after rerouting. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R247";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy jointMainLoads by editor;
    verification def JointMainLoads {
        subject sut : Orion;
        doc /* Offset two peaks, add reserve refill and reroute a branch. Verify the controlling
               slot and test overflow. */
        objective { verify jointMainLoads; }
        @VerificationTrace {
            requirementId = "R247";
            subsystem = "jointMainLoads";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two positive simultaneous grants exceed either grant alone.";
            smtProof = "verification/smt/R247.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R248> mainHolds {
        subject system : Orion;
        doc /* Size each used reach once against the supplied catalogue and velocity, loss and
               rating limits. Retain observed bores with their basis. Withhold all dependent
               branches on inadequate or missing options. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R248";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy mainHolds by player;
    verification def MainHolds {
        subject sut : Orion;
        doc /* Exercise equality, an undersized observed bore and a depleted catalogue. Restore a
               feasible bore and verify unrelated routes. */
        objective { verify mainHolds; }
        @VerificationTrace {
            requirementId = "R248";
            subsystem = "mainHolds";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An inadequate observed bore cannot pass the peak rating check.";
            smtProof = "verification/smt/R248.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R249> potableSearch {
        subject system : Orion;
        doc /* Evaluate ordered named head, storage, valve and boost alternatives from independent
               openings. Bound candidate and hydraulic iterations with finite inclusive residual
               tolerances. Stop repeated choice identities as a cycle. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R249";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy potableSearch by editor;
    verification def PotableSearch {
        subject sut : Orion;
        doc /* Try a closed valve then an open boosted supply. Repeat a failing choice and exhaust
               a one-attempt budget. Confirm no partial candidate is published. */
        objective { verify potableSearch; }
        @VerificationTrace {
            requirementId = "R249";
            subsystem = "potableSearch";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A small residual cannot excuse an iteration overrun.";
            smtProof = "verification/smt/R249.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R250> potableDecision {
        subject system : Orion;
        doc /* Publish only the first choice meeting pressure, actual delivery and reserve targets
               at every interval. Retain failed constraints and solver diagnostics. Distinguish
               complete infeasibility from incomplete demand, numerical nonconvergence and budget
               exhaustion. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R250";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy potableDecision by player;
    verification def PotableDecision {
        subject sut : Orion;
        doc /* Test both pressure limits, an unknown request, a singular solve and a fully
               rejected search. Reuse the original opening after correction. */
        objective { verify potableDecision; }
        @VerificationTrace {
            requirementId = "R250";
            subsystem = "potableDecision";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A single pressure breach excludes an otherwise feasible choice.";
            smtProof = "verification/smt/R250.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R251> potableDispatch {
        subject system : Orion;
        doc /* Commit each 60 Hz interval with admission, actual delivery, pressure, reachability,
               stock and reserve deficits in whole microlitres and metres. Use stored volume only
               once. Preserve state and budget on invalid controls or failed solve. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R251";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy potableDispatch by editor;
    verification def PotableDispatch {
        subject sut : Orion;
        doc /* Exhaust a reserve during a feed outage. Check partial, zero and unknown requests.
               Retry after rejection and compare a clean replay. */
        objective { verify potableDispatch; }
        @VerificationTrace {
            requirementId = "R251";
            subsystem = "potableDispatch";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A depleted reserve leaves positive demand unmet.";
            smtProof = "verification/smt/R251.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R252> potableRecovery {
        subject system : Orion;
        doc /* Apply source, valve and pump outages to the current tick. Block both directions
               across closed sections and restore configured controls on recovery without
               resetting stocks. Keep unrelated districts independent. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R252";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy potableRecovery by player;
    verification def PotableRecovery {
        subject sut : Orion;
        doc /* Trip each control, exercise reverse pressure across a closed main and reopen.
               Compare unaffected service against baseline and preserve prior readings. */
        objective { verify potableRecovery; }
        @VerificationTrace {
            requirementId = "R252";
            subsystem = "potableRecovery";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A closed section has zero transfer even under reverse head.";
            smtProof = "verification/smt/R252.py";
            component = "include/orion/Potable.h, src/orion/Potable.cpp, include/orion/Distribution.h, src/orion/Distribution.cpp";
            runtimeTest = "tests/PotableTests.cpp";
        }
    }

    requirement <R253> foulGrants {
        subject system : Orion;
        doc /* Bind each potable site once to a sanitary class and a fraction from zero through
               10000 basis points. Use actual committed delivery alone. Unknown demand creates no
               volume. Reject inconsistent grants and uncommitted frames. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R253";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulGrants by editor;
    verification def FoulGrants {
        subject sut : Orion;
        doc /* Over-request a limited stock. Compare granted, consumed and queued amounts. Reject
               altered delivery and retry. */
        objective { verify foulGrants; }
        @VerificationTrace {
            requirementId = "R253";
            subsystem = "foulGrants";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A partial delivery cannot authorise returns on the full request.";
            smtProof = "verification/smt/R253.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R254> foulCarry {
        subject system : Orion;
        doc /* Retain fractional carry by site. Route the prior tick share once to its declared
               same-class origin or report disconnected returns separately at generation. Reject
               repeated or skipped ticks without changing state. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R254";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulCarry by player;
    verification def FoulCarry {
        subject sut : Orion;
        doc /* Split a fractional return across two ticks. Replay the same frame, disconnect one
               site and verify no double credit. */
        objective { verify foulCarry; }
        @VerificationTrace {
            requirementId = "R254";
            subsystem = "foulCarry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Fractional carry preserves the exact scaled return across division.";
            smtProof = "verification/smt/R254.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R255> foulPaths {
        subject system : Orion;
        doc /* Evaluate supplied alternatives from the declared frontier through permitted
               directed sanitary reaches to a matching terminal. Keep route identities and first
               failed reach. Rank feasible paths by total cost then stable key within each mode. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R255";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulPaths by editor;
    verification def FoulPaths {
        subject sut : Orion;
        doc /* Reverse a reach, exclude a shortcut and permute equal alternatives. Restore a valid
               terminal and verify stable selection. */
        objective { verify foulPaths; }
        @VerificationTrace {
            requirementId = "R255";
            subsystem = "foulPaths";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A fixed invert above the cover limit is infeasible.";
            smtProof = "verification/smt/R255.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R256> foulGeometry {
        subject system : Orion;
        doc /* Require continuous invert, inclusive cover, bore, fall and wall clearance checks
               over the full gravity chain. Retain fixed observations, failed profiles and
               conflicting reaches. Never alter the obstacle or measured invert to force passage. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R256";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulGeometry by player;
    verification def FoulGeometry {
        subject sut : Orion;
        doc /* Vary cover at a fixed invert and obstruct the preferred route. Inspect the failed
               reach and select an unobstructed alternative. */
        objective { verify foulGeometry; }
        @VerificationTrace {
            requirementId = "R256";
            subsystem = "foulGeometry";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A wall gap below the required clearance cannot pass.";
            smtProof = "verification/smt/R256.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R257> foulLiftOrder {
        subject system : Orion;
        doc /* Evaluate lifts only when all submitted gravity alternatives fail. Require explicit
               permission, a supported site and receiver, and a declared power binding. An
               observation alone cannot commission a pump. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R257";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulLiftOrder by editor;
    verification def FoulLiftOrder {
        subject sut : Orion;
        doc /* Offer an unbound lift beside feasible gravity. Withdraw gravity and restore power
               and permission independently. */
        objective { verify foulLiftOrder; }
        @VerificationTrace {
            requirementId = "R257";
            subsystem = "foulLiftOrder";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Head below required lift cannot authorise a powered transfer.";
            smtProof = "verification/smt/R257.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R258> foulLiftDuty {
        subject system : Orion;
        doc /* Require a directed rising first reach, valid wet well thresholds and sufficient
               gain for static rise and design loss within the installed ceiling. Validate any
               downstream gravity chain before accepting a lift. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R258";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulLiftDuty by player;
    verification def FoulLiftDuty {
        subject sut : Orion;
        doc /* Check exact head and a small deficit. Reject a reversed main, insufficient well and
               an obstructed downstream reach. */
        objective { verify foulLiftDuty; }
        @VerificationTrace {
            requirementId = "R258";
            subsystem = "foulLiftDuty";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A wet well cannot reach a start threshold above its capacity.";
            smtProof = "verification/smt/R258.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R259> foulReservations {
        subject system : Orion;
        doc /* Reserve one end-to-end grant per origin in stable identity order against opening
               stock, duty, shared links and terminal room. Report unused capacity, blocked stock
               and excess. Keep preview independent of committed state. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R259";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulReservations by editor;
    verification def FoulReservations {
        subject sut : Orion;
        doc /* Reverse competing submissions, saturate intake and change one upstream capacity.
               Compare both reservations and retained stock. */
        objective { verify foulReservations; }
        @VerificationTrace {
            requirementId = "R259";
            subsystem = "foulReservations";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Shared intake cannot grant two claims each equal to the full capacity.";
            smtProof = "verification/smt/R259.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R260> foulReceipts {
        subject system : Orion;
        doc /* Commit only an exact complete terminal receipt map for the current tick including
               declared zero receipts. Reject missing, extra or altered amounts atomically. Retry
               from the identical opening. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R260";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulReceipts by player;
    verification def FoulReceipts {
        subject sut : Orion;
        doc /* Remove and alter a saturated receipt and verify unchanged stock, pending returns
               and tick before a successful retry. */
        objective { verify foulReceipts; }
        @VerificationTrace {
            requirementId = "R260";
            subsystem = "foulReceipts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An understated receipt cannot reconcile committed branch debits.";
            smtProof = "verification/smt/R260.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R261> foulRecovery {
        subject system : Orion;
        doc /* Persist wet well stock, level calls, pending returns and unplaced inflow across
               power loss and terminal closure. Retry unplaced volumes without recounting
               delivery. Keep independent infiltration separate from customer volumes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R261";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulRecovery by editor;
    verification def FoulRecovery {
        subject sut : Orion;
        doc /* Block power and receiving duty independently. Restore each in turn and compare
               uninterrupted execution with a copied session. */
        objective { verify foulRecovery; }
        @VerificationTrace {
            requirementId = "R261";
            subsystem = "foulRecovery";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unpumped inflow increases stored sewage when no exit is available.";
            smtProof = "verification/smt/R261.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R262> foulSurface {
        subject system : Orion;
        doc /* Route surcharge only through an explicitly declared sanitary outlet into its own
               matching finite receiving store. Bound transfers by outlet rating and remaining
               room. Retain unplaced quantities for later ticks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R262";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy foulSurface by player;
    verification def FoulSurface {
        subject sut : Orion;
        doc /* Fill a surface store, reject absent and mismatched receivers, then verify finite
               deposits, retained excess and recovery. */
        objective { verify foulSurface; }
        @VerificationTrace {
            requirementId = "R262";
            subsystem = "foulSurface";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A finite receiving store retains excess beyond its remaining room.";
            smtProof = "verification/smt/R262.py";
            component = "include/orion/Foul.h, src/orion/Foul.cpp, include/orion/Collection.h, src/orion/Collection.cpp, include/orion/Operation.h, src/orion/Operation.cpp";
            runtimeTest = "tests/FoulTests.cpp";
        }
    }

    requirement <R263> surfaceMask {
        subject system : Orion;
        doc /* Require unique square addresses inside an explicit mask. Count every square in
               integer square millimetres, with missing terrain and unmounted tiles reported as
               unsampled. Separate sampled but unclassified area from unsampled area. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R263";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surfaceMask by editor;
    verification def SurfaceMask {
        subject sut : Orion;
        doc /* Withhold and restore one tile, omit another terrain sample and compare exact mask
               totals. Reject duplicate square positions. */
        objective { verify surfaceMask; }
        @VerificationTrace {
            requirementId = "R263";
            subsystem = "surfaceMask";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An unresolved patch prevents full sampled coverage.";
            smtProof = "verification/smt/R263.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R264> surfaceOwnership {
        subject system : Orion;
        doc /* Clip supplied half-open rectangular footprints to sampled squares. Assign each
               fragment once in roof, hard, permeable priority then stable key order. Preserve the
               measured inputs and report owned area per claim and unresolved remainder. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R264";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy surfaceOwnership by player;
    verification def SurfaceOwnership {
        subject sut : Orion;
        doc /* Permute partially overlapping claims across a tile edge. Check same-class ties,
               exact union, clipping and recovery after malformed bounds. */
        objective { verify surfaceOwnership; }
        @VerificationTrace {
            requirementId = "R264";
            subsystem = "surfaceOwnership";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Removing overlap counts a shared footprint only once.";
            smtProof = "verification/smt/R264.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R265> tileRegistration {
        subject system : Orion;
        doc /* Require matching origin, positive pitch and axis directions on every registered
               tile. Validate cell area, unique footprint, cardinal adjacency and identical exit
               declarations. Reject inconsistent seams without relocating observations. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R265";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy tileRegistration by editor;
    verification def TileRegistration {
        subject sut : Orion;
        doc /* Reverse a tile axis, shift its origin, vary pitch, declare a diagonal and remove a
               named outlet. Restore compatible registration. */
        objective { verify tileRegistration; }
        @VerificationTrace {
            requirementId = "R265";
            subsystem = "tileRegistration";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A retained edge volume cannot also be counted as an exit.";
            smtProof = "verification/smt/R265.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R266> seamRouting {
        subject system : Orion;
        doc /* Use only declared unblocked neighbours on a common level. Route non-increasing
               terrain by fewest hops then terminal identity. Report blocked edges, incomplete
               joins, ponds and active destinations. No implicit export through missing tiles. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R266";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy seamRouting by player;
    verification def SeamRouting {
        subject sut : Orion;
        doc /* Route a flat to competing terminals, reverse seam order, obstruct an edge and
               restore a missing neighbour. Keep a depression local. */
        objective { verify seamRouting; }
        @VerificationTrace {
            requirementId = "R266";
            subsystem = "seamRouting";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A blocked seam cannot transfer a positive runoff volume.";
            smtProof = "verification/smt/R266.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R267> captureOwnership {
        subject system : Orion;
        doc /* Require a single commissioned device per inlet target. Bind each contributing cell
               once to the device at its active destination. Keep uncommissioned observations
               independent of inferred connections and ratings. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R267";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy captureOwnership by editor;
    verification def CaptureOwnership {
        subject sut : Orion;
        doc /* Duplicate a claim, remove it, reorder devices and inspect owner identities. Closing
               the inferred device must preserve observed evidence and pond its water. */
        objective { verify captureOwnership; }
        @VerificationTrace {
            requirementId = "R267";
            subsystem = "captureOwnership";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Capture and retained runoff partition the original offer.";
            smtProof = "verification/smt/R267.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R268> captureClasses {
        subject system : Orion;
        doc /* Permit surface ports and expressly authorised combined interfaces only. Reject foul
               stores, unmatched combined declarations and nonpositive commissioned ratings.
               Preserve class-specific returned stocks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R268";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy captureClasses by player;
    verification def CaptureClasses {
        subject sut : Orion;
        doc /* Remove and restore combined permission. Reject a foul receiver and isolate a
               combined return from a separate runoff device. */
        objective { verify captureClasses; }
        @VerificationTrace {
            requirementId = "R268";
            subsystem = "captureClasses";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A combined port without explicit permission cannot receive runoff.";
            smtProof = "verification/smt/R268.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R269> stormReservations {
        subject system : Orion;
        doc /* Reserve shared inlet ratings and opening queue room before capture. Limit each
               return by remaining opening stock and receiving room. Leave rejected quantities
               with their sender. Reconcile both inventories on every successful step. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R269";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormReservations by editor;
    verification def StormReservations {
        subject sut : Orion;
        doc /* Contend for the last queue and surface spaces. Reject an invalid return without
               debit. Compare actual accepted amounts to closing stocks. */
        objective { verify stormReservations; }
        @VerificationTrace {
            requirementId = "R269";
            subsystem = "stormReservations";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A full receiving store admits no positive surcharge.";
            smtProof = "verification/smt/R269.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R270> stormRecession {
        subject system : Orion;
        doc /* Move opening mobile runoff toward active destinations before capture. Credit
               accepted returns only after all capture reservations. Prevent same-tick reuse in
               either direction and never drain retained or mixed stock as ordinary runoff. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R270";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stormRecession by player;
    verification def StormRecession {
        subject sut : Orion;
        doc /* Empty a full port into the inlet, observe no immediate recapture, then admit on the
               next dry tick. Reopen a blocked exit and check a single recession loss. */
        objective { verify stormRecession; }
        @VerificationTrace {
            requirementId = "R270";
            subsystem = "stormRecession";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A return credited after capture stays outside that capture budget.";
            smtProof = "verification/smt/R270.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R271> weatherSeries {
        subject system : Orion;
        doc /* Require successive positive 60 Hz ticks and source identity, revision and surveyed
               or assumed basis. Require exactly one nonnegative nanometre increment per active
               sampled tile, including explicit dry weather. Preserve the last committed frame on
               rejection. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R271";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy weatherSeries by editor;
    verification def WeatherSeries {
        subject sut : Orion;
        doc /* Reject a missing revision, repeated tick and missing depth. Retry with distinct
               measured and assumed inputs and verify provenance and midnight slot. */
        objective { verify weatherSeries; }
        @VerificationTrace {
            requirementId = "R271";
            subsystem = "weatherSeries";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A recession without new rain retains the unexported balance.";
            smtProof = "verification/smt/R271.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R272> weatherContinuity {
        subject system : Orion;
        doc /* Preserve fractional rain, infiltration, retention, mobile and port inventories over
               remounts and accounting boundaries. Carry time independently of ledger closure.
               Account only named exports and maintain exact storm balance. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R272";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy weatherContinuity by player;
    verification def WeatherContinuity {
        subject sut : Orion;
        doc /* Compare one pulse with split rain across midnight and a tile change. Check carry,
               dry recession and cumulative losses against uninterrupted operation. */
        objective { verify weatherContinuity; }
        @VerificationTrace {
            requirementId = "R272";
            subsystem = "weatherContinuity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Splitting scaled precipitation preserves whole volume with carry.";
            smtProof = "verification/smt/R272.py";
            component = "include/orion/Surface.h, src/orion/Surface.cpp, include/orion/Storm.h, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/SurfaceTests.cpp";
        }
    }

    requirement <R273> facilityScreen {
        subject system : Orion;
        doc /* Screen each candidate independently for access, usable square metres, explicit
               exclusion and exact process interface. Retain every failing reason. Never infer
               capacity or permission from a surveyed outline. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R273";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy facilityScreen by editor;
    verification def FacilityScreen {
        subject sut : Orion;
        doc /* Reject a surveyed outline without access beside an eligible inferred alternative.
               Check equality on pad area and all simultaneous holds. */
        objective { verify facilityScreen; }
        @VerificationTrace {
            requirementId = "R273";
            subsystem = "facilityScreen";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A pad smaller than the required area cannot qualify by footprint alone.";
            smtProof = "verification/smt/R273.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R274> facilityRanking {
        subject system : Orion;
        doc /* Keep the original site identity, evidence class and reference for each alternative.
               Require distinct keys and versioned inferred references. Rank eligible sites by
               increasing project cost then stable key. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R274";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy facilityRanking by player;
    verification def FacilityRanking {
        subject sut : Orion;
        doc /* Restore access, reverse equal cost sites and compare retained references. Reject
               duplicate identities and recover. */
        objective { verify facilityRanking; }
        @VerificationTrace {
            requirementId = "R274";
            subsystem = "facilityRanking";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal cost candidates are ordered by their distinct stable ranks.";
            smtProof = "verification/smt/R274.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R275> dutySizing {
        subject system : Orion;
        doc /* Aggregate whole accepted microlitres by unique terminal and equal slot index. Add
               the cycle reserve once and round total required throughput up over available duty
               slots excluding outages. Reject negative, unaligned or overflowing loads. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R275";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dutySizing by editor;
    verification def DutySizing {
        subject sut : Orion;
        doc /* Combine two coincident branch profiles, an outage and reserve. Restore a duty slot,
               reject duplicate submissions and exercise checked addition. */
        objective { verify dutySizing; }
        @VerificationTrace {
            requirementId = "R275";
            subsystem = "dutySizing";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Rounding up a non-divisible load covers the required duty.";
            smtProof = "verification/smt/R275.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R276> processCatalogue {
        subject system : Orion;
        doc /* Keep potable and wastewater process types and feed and product classes distinct.
               Select the smallest permitted compatible catalogue rating meeting required
               throughput. Distinguish zero duty, catalogue exhaustion and idle demand. Retain
               excluded alternatives. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R276";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy processCatalogue by player;
    verification def ProcessCatalogue {
        subject sut : Orion;
        doc /* Remove every duty slot, restore partial operation and compare exact and one-unit-
               short options. Exclude a cheaper incompatible recipe. */
        objective { verify processCatalogue; }
        @VerificationTrace {
            requirementId = "R276";
            subsystem = "processCatalogue";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A smaller rating below the duty ceiling cannot meet the cycle load.";
            smtProof = "verification/smt/R276.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R277> bufferEnvelope {
        subject system : Orion;
        doc /* Replay accepted arrivals, available processing and downstream withdrawals in slot
               order. Compute peak feed and product storage from opening stock and closing
               balances without clipping at proposed limits. Report each first overflow
               separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R277";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy bufferEnvelope by editor;
    verification def BufferEnvelope {
        subject sut : Orion;
        doc /* Shift maintenance with equal totals. Check carry-in, downstream closure, exact
               capacity and a one-unit deficit. */
        objective { verify bufferEnvelope; }
        @VerificationTrace {
            requirementId = "R277";
            subsystem = "bufferEnvelope";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A positive cycle surplus raises the next opening stock.";
            smtProof = "verification/smt/R277.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R278> bufferDrift {
        subject system : Orion;
        doc /* Carry stocks and conversion fractions across repeated cycles. Report signed feed
               and product change for each cycle independently of peak capacity. Keep persistent
               backlog visible even if the finite horizon fits. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R278";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy bufferDrift by player;
    verification def BufferDrift {
        subject sut : Orion;
        doc /* Repeat a cycle with a closed outlet, distinguish feed backlog from product drift
               and recover under sufficient processing and withdrawal. */
        objective { verify bufferDrift; }
        @VerificationTrace {
            requirementId = "R278";
            subsystem = "bufferDrift";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two closed cycles accumulate both product credits despite finite capacity.";
            smtProof = "verification/smt/R278.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R279> releasePolicy {
        subject system : Orion;
        doc /* Deny release by default. Require a matching product or secondary store, typed
               simulated receiver, nonempty revision and explicit non-overlapping inclusive tick
               window. Keep real permissions outside the simulation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R279";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy releasePolicy by editor;
    verification def ReleasePolicy {
        subject sut : Orion;
        doc /* Leave a product unbound, reject a class mismatch and overlapping windows. Verify
               both window endpoints and denial outside them. */
        objective { verify releasePolicy; }
        @VerificationTrace {
            requirementId = "R279";
            subsystem = "releasePolicy";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A zero outlet budget blocks positive product discharge.";
            smtProof = "verification/smt/R279.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R280> releaseQuota {
        subject system : Orion;
        doc /* Allocate each receiver window budget once in stable store order. Debit only actual
               releases from opening product or secondary stock. Keep ungranted volume stored.
               Renew only on entering a separately declared window. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R280";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy releaseQuota by player;
    verification def ReleaseQuota {
        subject sut : Orion;
        doc /* Compete for one shared quota, reverse requests, exhaust the window, suspend
               permission and reopen under a new budget. */
        objective { verify releaseQuota; }
        @VerificationTrace {
            requirementId = "R280";
            subsystem = "releaseQuota";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two grants drawn from one remaining quota cannot exceed it.";
            smtProof = "verification/smt/R280.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R281> processSettlement {
        subject system : Orion;
        doc /* Reserve opening feed and actual product and secondary headroom across stages in ID
               order. Respect repeating duty, outage and installed rating. Split converted feed
               into product, declared loss and secondary volume with exact basis-point carries.
               Account by fluid. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R281";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy processSettlement by editor;
    verification def ProcessSettlement {
        subject sut : Orion;
        doc /* Limit conversion by product and secondary space, share a feed across stages and
               verify whole-volume conservation and fractional carry during an outage. */
        objective { verify processSettlement; }
        @VerificationTrace {
            requirementId = "R281";
            subsystem = "processSettlement";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Product, secondary output and declared loss account for the full converted volume.";
            smtProof = "verification/smt/R281.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R282> treatmentReceipts {
        subject system : Orion;
        doc /* Accept exactly one same-tick typed receipt per declared feed terminal including
               zero. Post arrivals after processing opening feed. Reject missing, duplicate,
               stale, incompatible and excessive receipts without advancing stores, stage carries,
               time or release budgets. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R282";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy treatmentReceipts by player;
    verification def TreatmentReceipts {
        subject sut : Orion;
        doc /* Inject a duplicate and a late over-capacity receipt after provisional release and
               conversion. Correct the receipt and compare every account against an uninterrupted
               replay. */
        objective { verify treatmentReceipts; }
        @VerificationTrace {
            requirementId = "R282";
            subsystem = "treatmentReceipts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A rejected duplicate leaves opening inventory unchanged.";
            smtProof = "verification/smt/R282.py";
            component = "include/orion/Treatment.h, src/orion/Treatment.cpp, src/orion/Operation.cpp, src/orion/Utility.cpp";
            runtimeTest = "tests/TreatmentTests.cpp";
        }
    }

    requirement <R283> revisionJoin {
        subject system : Orion;
        doc /* Join exactly one supply, foul, surface and treatment revision plus any regional revision on a common project
               frame and 60 Hz clock. Match each decoded revision to its pinned payload and reject
               stale register or profile digests. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R283";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy revisionJoin by editor;
    verification def RevisionJoin {
        subject sut : Orion;
        doc /* Shuffle pinned inputs, change a subsystem revision, clock and frame separately and
               recover the same opening identity. */
        objective { verify revisionJoin; }
        @VerificationTrace {
            requirementId = "R283";
            subsystem = "revisionJoin";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A revision mismatch prevents a consistent join.";
            smtProof = "verification/smt/R283.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R284> stockOwnership {
        subject system : Orion;
        doc /* Assign a unique owner to every supply store, collection origin, relief store, storm
               port, well, main and treatment store. Require exact service and return keys, sewer classes and
               typed direct or regional bindings before opening. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R284";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy stockOwnership by player;
    verification def StockOwnership {
        subject sut : Orion;
        doc /* Alias stores across subsystems, disconnect a service or change terminal class.
               Reject an orphan feed and restore the typed join. */
        objective { verify stockOwnership; }
        @VerificationTrace {
            requirementId = "R284";
            subsystem = "stockOwnership";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two distinct owners cannot both be the sole owner of one store.";
            smtProof = "verification/smt/R284.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R285> rebuildClosure {
        subject system : Orion;
        doc /* Default payloads to local use and require clearance on every ancestor before
               sharing a descendant. Export only independently cleared retrieval instructions even
               for withheld inputs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R285";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy rebuildClosure by editor;
    verification def RebuildClosure {
        subject sut : Orion;
        doc /* Withhold an input under two generations of products. Check the independent
               instruction and restore permission. */
        objective { verify rebuildClosure; }
        @VerificationTrace {
            requirementId = "R285";
            subsystem = "rebuildClosure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One uncleared ancestor prevents complete redistribution clearance.";
            smtProof = "verification/smt/R285.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R286> rebuildIdentity {
        subject system : Orion;
        doc /* Pin the complete local byte set, provider, retrieval method, date, licence,
               attribution, frame, transformation, policy, permissions and direct parent digests.
               Verify offline against an independent canonical digest before decoding. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R286";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy rebuildIdentity by player;
    verification def RebuildIdentity {
        subject sut : Orion;
        doc /* Remove a licence, alter an ancestor and change a policy. Reject stale pins, cycles
               and unexpected bytes. Compare reversed insertion order. */
        objective { verify rebuildIdentity; }
        @VerificationTrace {
            requirementId = "R286";
            subsystem = "rebuildIdentity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An altered direct parent cannot satisfy its original pin.";
            smtProof = "verification/smt/R286.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R287> jointRollback {
        subject system : Orion;
        doc /* Advance only by committing one complete next frame with all session states.
               Reject incorrect terminal acknowledgements, conflicting receipt writers and invalid
               final intake without changing clocks, budgets, stocks, queues or carries. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R287";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy jointRollback by editor;
    verification def JointRollback {
        subject sut : Orion;
        doc /* Fail at final intake after provisional weather and delivery. Retry from the same
               opening and compare with a clean session. */
        objective { verify jointRollback; }
        @VerificationTrace {
            requirementId = "R287";
            subsystem = "jointRollback";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A rejected step leaves the committed clock unchanged.";
            smtProof = "verification/smt/R287.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R288> jointDispatch {
        subject system : Orion;
        doc /* For each internal tick run one consecutive 60 Hz weather pulse and current supply controls, settle
               previous return queues against actual deliveries and forward only confirmed
               terminal admissions to transfer settlement. Publish all ledgers at the same closing tick
               after every internal step in the submission succeeds. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R288";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy jointDispatch by player;
    verification def JointDispatch {
        subject sut : Orion;
        doc /* Vary demand and weather. Check delayed returns and once-only intake, no same-tick
               reprocessing and rejection of skipped pulses. */
        objective { verify jointDispatch; }
        @VerificationTrace {
            requirementId = "R288";
            subsystem = "jointDispatch";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A confirmed intake posts once after the opening feed debit.";
            smtProof = "verification/smt/R288.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R289> readingScope {
        subject system : Orion;
        doc /* Attach simulated readings only to the current immutable frame of the selected
               session and installation. Suppress stale readings after advancement, restart or
               replacement without removing static evidence. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R289";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy readingScope by player;
    verification def ReadingScope {
        subject sut : Orion;
        doc /* Compare equal ticks from separate sessions. Replace an installation with the same
               digest and reject stale frames. */
        objective { verify readingScope; }
        @VerificationTrace {
            requirementId = "R289";
            subsystem = "readingScope";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Equal tick numbers cannot bridge different sessions.";
            smtProof = "verification/smt/R289.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R290> evidenceView {
        subject system : Orion;
        doc /* Inspect by asset and field independently of location. Preserve unknown values,
               direct observations, local source pins, parent closure, method and profile revision and distinct
               inference alternatives separately from live volumes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R290";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy evidenceView by player;
    verification def EvidenceView {
        subject sut : Orion;
        doc /* Select collocated surveyed and inferred geometry, trace its parents and
               alternatives, verify the source licence, inspect an unknown field and reject an invalid binding. */
        objective { verify evidenceView; }
        @VerificationTrace {
            requirementId = "R290";
            subsystem = "evidenceView";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Two collocated fields with distinct asset keys remain distinct.";
            smtProof = "verification/smt/R290.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R291> verifiedOpening {
        subject system : Orion;
        doc /* Require explicit opt-in and complete validation before replacing an installation.
               Preserve the prior reader and active sessions on failed replacement. Do not edit
               authored data. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R291";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy verifiedOpening by editor;
    verification def VerifiedOpening {
        subject sut : Orion;
        doc /* Try disabled publication, bad bytes and invalid decoded plans while readers retain
               the original verified opening. */
        objective { verify verifiedOpening; }
        @VerificationTrace {
            requirementId = "R291";
            subsystem = "verifiedOpening";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A rejected replacement preserves the installed revision.";
            smtProof = "verification/smt/R291.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R292> independentPlay {
        subject system : Orion;
        doc /* Start independent disposable sessions from one immutable opening. Pausing preserves
               the exact frame. Restart clears all live state and restores initial stocks and
               quotas without disturbing another session. Permit one outstanding background
               interval per session. Reject submissions while paused. While busy reject additional
               submissions and synchronous steps. A normal poll never waits for computation.
               An explicit waiting poll may finish a pending interval. Both polls preserve
               pending work while paused. Publish only on a successful unpaused owner poll.
               Report worker failure once and allow retry. Join and discard pending work on
               restart or destruction.
               Hand off at most one superseded state and frame to the next worker for release. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R292";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy independentPlay by player;
    verification def IndependentPlay {
        subject sut : Orion;
        doc /* Pause one session, restart another, compare the repeated first tick and ensure
               prior readers survive replacement. Check deferred publication, overlap rejection,
               paused polling, explicit waiting, failed work, retry and restart with an
               outstanding interval. */
        objective { verify independentPlay; }
        @VerificationTrace {
            requirementId = "R292";
            subsystem = "independentPlay";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Only a successful unpaused poll publishes pending work and restart clears one session in isolation.";
            smtProof = "verification/smt/R292.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/OperatingBundle.cpp, src/orion/Generation.cpp, src/orion/Surface.cpp, src/orion/Potable.cpp, src/orion/Foul.cpp, src/orion/Treatment.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R293> directIncident {
        subject system : Orion;
        doc /* Bind a declared intervention to an installed supply site, source, open link,
               powered booster, collector lift, regional station or sampled weather tile. Apply the actual control
               only within the declared interval. Treat absent targets, substitutes and incomplete forcing as
               unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R293";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy directIncident by editor;
    verification def DirectIncident {
        subject sut : Orion;
        doc /* Substitute a valve for a powered pump, remove the power binding and restore it.
               Apply actual rain, demand, drought and leakage. Verify normal operation resumes. */
        objective { verify directIncident; }
        @VerificationTrace {
            requirementId = "R293";
            subsystem = "directIncident";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A proxy cannot complete the direct incident count.";
            smtProof = "verification/smt/R293.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Continuity.cpp, src/orion/Potable.cpp, src/orion/Surface.cpp, src/orion/Foul.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R294> recoveryTrace {
        subject system : Orion;
        doc /* Compare two independent challenged sessions and a reference from one opening.
               Retain every site request, delivery, reachability and pressure through recovery.
               Require disjoint affected and unaffected controls, stable unaffected readings and
               recovery by the inclusive deadline. For a regional station outage also
               require baseline well stocks, pipeline batches and treatment inventories. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R294";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy recoveryTrace by player;
    verification def RecoveryTrace {
        subject sut : Orion;
        doc /* Replay a closure and recovery. Compare equal traces, a missed deadline and a
               changed control. Reject an incomplete service register. */
        objective { verify recoveryTrace; }
        @VerificationTrace {
            requirementId = "R294";
            subsystem = "recoveryTrace";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Recovery after the inclusive deadline misses the target.";
            smtProof = "verification/smt/R294.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Continuity.cpp, src/orion/Potable.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R295> observationSplit {
        subject system : Orion;
        doc /* Pin observation identity by provider, variable, site and half-open interval
               independently of sample aliases. Reject overlap between fitting and validation. Use
               only independent measured hydraulic values in declared units. Missing observations
               leave calibration unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R295";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy observationSplit by editor;
    verification def ObservationSplit {
        subject sut : Orion;
        doc /* Alias an overlapping interval into the holdout. Restore adjacent independent
               intervals and remove all validation measurements. */
        objective { verify observationSplit; }
        @VerificationTrace {
            requirementId = "R295";
            subsystem = "observationSplit";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A shared observation reduces independent sample count.";
            smtProof = "verification/smt/R295.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R296> boundedCalibration {
        subject system : Orion;
        doc /* Preserve the baseline, immutable observations, profile revision, parameter bounds,
               units, mean absolute error objective and candidate residuals. Choose the smallest
               fitting error with stable key ties without using validation to select. Never
               upgrade inferred evidence. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R296";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy boundedCalibration by player;
    verification def BoundedCalibration {
        subject sut : Orion;
        doc /* Compare bounded candidates with conflicting training and holdout ranks, reject out-
               of-range parameters and retain sensitivity results without validation. */
        objective { verify boundedCalibration; }
        @VerificationTrace {
            requirementId = "R296";
            subsystem = "boundedCalibration";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A worse fitting error cannot win by improving validation alone.";
            smtProof = "verification/smt/R296.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R297> dispatchHorizon {
        subject system : Orion;
        doc /* Stream two independent full dispatch sessions from the same approved opening.
               Require at least 10368000 consecutive 60 Hz commits each. Preserve the first
               failure or missing tick. Keep truncated and reduced studies unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R297";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dispatchHorizon by editor;
    verification def DispatchHorizon {
        subject sut : Orion;
        doc /* Stop early, omit input from the second session and check the exact two-day
               threshold independently of the short replay. */
        objective { verify dispatchHorizon; }
        @VerificationTrace {
            requirementId = "R297";
            subsystem = "dispatchHorizon";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A shortened run cannot meet two complete daily periods.";
            smtProof = "verification/smt/R297.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Continuity.cpp, src/orion/Acceptance.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R298> dispatchBalance {
        subject system : Orion;
        doc /* Check each fluid and regional inventory against its prior closing every tick. Count
               mobile and retained surface stock, port inventories, unplaced returns, queued
               volumes, external imports, well and pipeline stocks and conversions. Compare
               batch deadlines, pump grants, level calls, stores and carries between runs without
               cancelling opposite class errors. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R298";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dispatchBalance by player;
    verification def DispatchBalance {
        subject sut : Orion;
        doc /* Inject opposing class errors, queue and fractional differences in a snapshot
               labelled at midnight. Check combined capture and diverging maintenance inputs. */
        objective { verify dispatchBalance; }
        @VerificationTrace {
            requirementId = "R298";
            subsystem = "dispatchBalance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Opposite class errors cancel regionally while violating both classes.";
            smtProof = "verification/smt/R298.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Continuity.cpp, src/orion/Acceptance.cpp, src/orion/Storm.cpp, src/orion/Drainage.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R299> workloadIdentity {
        subject system : Orion;
        doc /* Measure an installed candidate and distinct stress opening using fresh processes.
               Bind exact manifest digests, build, machine, renderer, graph counts and sample
               schedule. Include each regional well and main inventory as a node, each
               station arc and main delivery as a link. Preserve generation, loading,
               peak resident bytes and raw step times. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R299";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy workloadIdentity by editor;
    verification def WorkloadIdentity {
        subject sut : Orion;
        doc /* Measure direct and pumped openings. Omit transfer dimensions, substitute a graph, reuse a process or mix renderers
               and verify that the pair cannot qualify. */
        objective { verify workloadIdentity; }
        @VerificationTrace {
            requirementId = "R299";
            subsystem = "workloadIdentity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A single missing measurement prevents a complete series.";
            smtProof = "verification/smt/R299.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Continuity.cpp, src/orion/Acceptance.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R300> workloadLimits {
        subject system : Orion;
        doc /* Require at least two complete trials per workload and disjoint process IDs. Apply
               separately pinned inclusive generation, loading, memory and nearest-rank p95 limits
               to each trial. Reject proxies and incomplete series as unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R300";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy workloadLimits by player;
    verification def WorkloadLimits {
        subject sut : Orion;
        doc /* Test equality and a one-unit excess in every limit, truncate samples and restore a
               complete series. */
        objective { verify workloadLimits; }
        @VerificationTrace {
            requirementId = "R300";
            subsystem = "workloadLimits";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A single unit over a performance limit fails the inclusive check.";
            smtProof = "verification/smt/R300.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Acceptance.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R301> commissionPins {
        subject system : Orion;
        doc /* Bind independently supplied report pins to candidate, source and policy SHA-256
               identities. Require complete service identities and mandatory incident, district,
               endurance and workload reports. Reject stale, substituted or missing evidence as
               unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R301";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy commissionPins by editor;
    verification def CommissionPins {
        subject sut : Orion;
        doc /* Verify a complete pinned review. Omit a registered service and change report
               bytes independently. Neither incomplete review may pass. */
        objective { verify commissionPins; }
        @VerificationTrace {
            requirementId = "R301";
            subsystem = "commissionPins";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Any mandatory failure prevents unanimous acceptance.";
            smtProof = "verification/smt/R301.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Continuity.cpp, src/orion/Acceptance.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R302> commissionOutcome {
        subject system : Orion;
        doc /* Keep mandatory failures, missing outcomes, optional evidence and residual risks
               independently visible. Failure takes precedence over unknown. Pass only a complete
               verified review. Produce a deterministic record without installation or evidence
               changes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R302";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy commissionOutcome by player;
    verification def CommissionOutcome {
        subject sut : Orion;
        doc /* Combine a mandatory failure with a missing report and an optional failure.
               Check separate outcomes, retained risks and the unchanged opening. */
        objective { verify commissionOutcome; }
        @VerificationTrace {
            requirementId = "R302";
            subsystem = "commissionOutcome";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A measured failure remains decisive alongside missing reports.";
            smtProof = "verification/smt/R302.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp, src/orion/Acceptance.cpp";
            runtimeTest = "tests/CommissioningTests.cpp";
        }
    }

    requirement <R303> transferBindings {
        subject system : Orion;
        doc /* For regional routes match each local terminal to one compatible wet well and cover each wastewater feed once. Reject duplicate inlets and incompatible classes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R303";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferBindings by player;
    verification def TransferBindings {
        subject sut : Orion;
        doc /* Exercise mismatched handoffs and restore a complete route. */
        objective { verify transferBindings; }
        @VerificationTrace {
            requirementId = "R303";
            subsystem = "transferBindings";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A second inlet exceeds the single owner limit.";
            smtProof = "verification/smt/R303.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R304> transferProvenance {
        subject system : Orion;
        doc /* Require an inference rule per well and main. Keep optional documentary role references independent of simulated geometry, ratings and duty. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R304";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferProvenance by player;
    verification def TransferProvenance {
        subject sut : Orion;
        doc /* Remove a rule while retaining the document reference. */
        objective { verify transferProvenance; }
        @VerificationTrace {
            requirementId = "R304";
            subsystem = "transferProvenance";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Documentary support alone cannot enable a simulated asset.";
            smtProof = "verification/smt/R304.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R305> transferCascade {
        subject system : Orion;
        doc /* Allow staged pumping only along acyclic routes ending at treatment. Dispatch only opening stock at each stage. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R305";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferCascade by player;
    verification def TransferCascade {
        subject sut : Orion;
        doc /* Reject a loop and trace a second lift after an intervening arrival. */
        objective { verify transferCascade; }
        @VerificationTrace {
            requirementId = "R305";
            subsystem = "transferCascade";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An empty relay cannot forward new arrivals immediately.";
            smtProof = "verification/smt/R305.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R306> regionalPumps {
        subject system : Orion;
        doc /* Apply power, duty, latch and shared reach budgets once in stable well order. Retain blocked stock. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R306";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy regionalPumps by player;
    verification def RegionalPumps {
        subject sut : Orion;
        doc /* Interrupt one pump then restore it under contention. */
        objective { verify regionalPumps; }
        @VerificationTrace {
            requirementId = "R306";
            subsystem = "regionalPumps";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The priority grant leaves only residual budget.";
            smtProof = "verification/smt/R306.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R307> transferTransit {
        subject system : Orion;
        doc /* Retain admitted microlitres in finite mains until at least the configured positive tick delay elapses. Reject overflowing deadlines. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R307";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferTransit by player;
    verification def TransferTransit {
        subject sut : Orion;
        doc /* Check due ticks, stock and delayed arrival. */
        objective { verify transferTransit; }
        @VerificationTrace {
            requirementId = "R307";
            subsystem = "transferTransit";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A newly admitted batch is immature.";
            smtProof = "verification/smt/R307.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R308> transferPressure {
        subject system : Orion;
        doc /* Hold blocked mature batches in deadline order. Bound admission by remaining main space and local handoff by opening well space. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R308";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferPressure by player;
    verification def TransferPressure {
        subject sut : Orion;
        doc /* Fill a main, suspend delivery and resume without duplication. */
        objective { verify transferPressure; }
        @VerificationTrace {
            requirementId = "R308";
            subsystem = "transferPressure";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A full blocked main grants no new space.";
            smtProof = "verification/smt/R308.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R309> transferImports {
        subject system : Orion;
        doc /* Admit only typed declared external inputs within opening room. Distinguish omitted observations from measured zero. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R309";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferImports by player;
    verification def TransferImports {
        subject sut : Orion;
        doc /* Reject undeclared imports and retry with an explicit zero. */
        objective { verify transferImports; }
        @VerificationTrace {
            requirementId = "R309";
            subsystem = "transferImports";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A positive import above free space overfills the well.";
            smtProof = "verification/smt/R309.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R310> transferSettlement {
        subject system : Orion;
        doc /* Settle direct receipts or mature volumes exactly once by feed and tick after opening treatment. Reject competing writers. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R310";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferSettlement by player;
    verification def TransferSettlement {
        subject sut : Orion;
        doc /* Retry a conflicting receipt and check conversion timing. */
        objective { verify transferSettlement; }
        @VerificationTrace {
            requirementId = "R310";
            subsystem = "transferSettlement";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Processing opening stock preserves the new arrival.";
            smtProof = "verification/smt/R310.py";
            component = "include/orion/Transfer.h, src/orion/Transfer.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R311> transferOpening {
        subject system : Orion;
        doc /* Pin regional plans on the common frame and reject stock aliases across subsystems. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R311";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferOpening by player;
    verification def TransferOpening {
        subject sut : Orion;
        doc /* Reject a missing pin then install the same route with its revision. */
        objective { verify transferOpening; }
        @VerificationTrace {
            requirementId = "R311";
            subsystem = "transferOpening";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "One regional revision increases the core revision count by one.";
            smtProof = "verification/smt/R311.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R312> transferCommit {
        subject system : Orion;
        doc /* Commit local confirmation, pump state, transit and downstream settlement together or retain the entire prior frame. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R312";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferCommit by player;
    verification def TransferCommit {
        subject sut : Orion;
        doc /* Reject a late confirmation and retry the tick. */
        objective { verify transferCommit; }
        @VerificationTrace {
            requirementId = "R312";
            subsystem = "transferCommit";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Rejected publication preserves prior stock.";
            smtProof = "verification/smt/R312.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R313> transferAudit {
        subject system : Orion;
        doc /* Include external credits, wells and in-flight inventory by class in commissioning accounts and compare batch deadlines on replay. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R313";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferAudit by player;
    verification def TransferAudit {
        subject sut : Orion;
        doc /* Balance imported volume and compare altered deadlines. */
        objective { verify transferAudit; }
        @VerificationTrace {
            requirementId = "R313";
            subsystem = "transferAudit";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Moving a grant into transit preserves total stock.";
            smtProof = "verification/smt/R313.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R314> transferIncident {
        subject system : Orion;
        doc /* Support a timed regional pump outage and compare recovery of well and pipeline stocks to baseline. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R314";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy transferIncident by player;
    verification def TransferIncident {
        subject sut : Orion;
        doc /* Disable a powered station and check the recovery gate. */
        objective { verify transferIncident; }
        @VerificationTrace {
            requirementId = "R314";
            subsystem = "transferIncident";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A disabled station keeps its opening inventory.";
            smtProof = "verification/smt/R314.py";
            component = "include/orion/Commissioning.h, src/orion/Commissioning.cpp, src/orion/CommissioningReport.cpp";
            runtimeTest = "tests/TransferTests.cpp";
        }
    }

    requirement <R315> waterSecond {
        subject system : Orion;
        doc /* Accept exactly sixty consecutive 1/60 s inputs starting at the next tick.
               Advance weather, supply, foul, transfer and treatment in order within each service.
               Publish only the last frame, marked with its span. Preserve short events, opening
               limits, carries and delays. Keep synchronous and single tick calls available. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R315";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy waterSecond by player;
    verification def WaterSecond {
        subject sut : Orion;
        doc /* Compare two seconds against individual steps and resume single stepping. */
        objective { verify waterSecond; }
        @VerificationTrace {
            requirementId = "R315";
            subsystem = "waterSecond";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Sixty consecutive slots advance the previous closing by exactly one second.";
            smtProof = "verification/smt/R315.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/WaterInterval.h, src/orion/WaterInterval.cpp, src/orion/Surface.cpp, src/orion/Foul.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R316> waterWorkers {
        subject system : Orion;
        doc /* Reuse a bounded worker pool across second submissions. Accept one to eight
               workers. Schedule independent surface work and disjoint prescribed head components.
               Preserve link priority within each component and merge by stable service identity.
               Use ordinary solves for unsupported controls or changing heads. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R316";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy waterWorkers by player;
    verification def WaterWorkers {
        subject sut : Orion;
        doc /* Compare single and multiple workers, changing controls and invalid worker counts. */
        objective { verify waterWorkers; }
        @VerificationTrace {
            requirementId = "R316";
            subsystem = "waterWorkers";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A split across workers preserves the total for independent disjoint balances.";
            smtProof = "verification/smt/R316.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/WaterInterval.h, src/orion/WaterInterval.cpp, src/orion/Surface.cpp, src/orion/Foul.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R317> waterRollback {
        subject system : Orion;
        doc /* Reject incomplete spans and overlapping work. On any worker or receipt error
               discard the full interval, drain workers, retain prior readings and allow retry.
               Pause holds publication. Restart discards pending work without changing other sessions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R317";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy waterRollback by player;
    verification def WaterRollback {
        subject sut : Orion;
        doc /* Fail late, retry, pause a completed interval and restart with work pending. */
        objective { verify waterRollback; }
        @VerificationTrace {
            requirementId = "R317";
            subsystem = "waterRollback";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A rejected second cannot advance a committed tick even after partial progress.";
            smtProof = "verification/smt/R317.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/WaterInterval.h, src/orion/WaterInterval.cpp, src/orion/Surface.cpp, src/orion/Foul.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R318> dryRecession {
        subject system : Orion;
        doc /* Skip repeated dry surface dispatch only after an unchanged dry recession with
               identical closures and no returns. Validate each weather record and advance its
               absolute clock, day slot and ledger. Invalidate on remount, rain or changed controls. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Verification map";
            clause = "R318";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy dryRecession by player;
    verification def DryRecession {
        subject sut : Orion;
        doc /* Advance dry ticks, reject an invalid closure without advancing and resume with rain. */
        objective { verify dryRecession; }
        @VerificationTrace {
            requirementId = "R318";
            subsystem = "dryRecession";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A dry interval with no mobility or capture change preserves total stored water.";
            smtProof = "verification/smt/R318.py";
            component = "include/orion/Continuity.h, src/orion/Continuity.cpp, src/orion/WaterInterval.h, src/orion/WaterInterval.cpp, src/orion/Surface.cpp, src/orion/Foul.cpp";
            runtimeTest = "tests/ContinuityTests.cpp";
        }
    }

    requirement <R319> quantityDimensions {
        subject system : Orion;
        doc /* Quantities shall represent all seven SI base dimensions with signed integer exponents. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R319";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy quantityDimensions by player;
    verification def QuantityDimensions {
        subject sut : Orion;
        doc /* Check signed powers for all seven axes. */
        objective { verify quantityDimensions; }
        @VerificationTrace {
            requirementId = "R319";
            subsystem = "quantityDimensions";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Each signed exponent survives a seven-axis projection and replacement of its own coordinate.";
            smtProof = "verification/smt/R319.py";
            component = "include/orion/Quantity.h";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R320> quantityAddition {
        subject system : Orion;
        doc /* Arithmetic shall reject addition or subtraction across incompatible dimensions at compile time. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R320";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy quantityAddition by player;
    verification def QuantityAddition {
        subject sut : Orion;
        doc /* Compile a valid sum and reject different dimensions. */
        objective { verify quantityAddition; }
        @VerificationTrace {
            requirementId = "R320";
            subsystem = "quantityAddition";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An accepted sum has the same exponent on every input axis.";
            smtProof = "verification/smt/R320.py";
            component = "include/orion/Quantity.h";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R321> quantityProducts {
        subject system : Orion;
        doc /* Multiplication and division shall derive result dimensions by adding or subtracting corresponding exponents. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R321";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy quantityProducts by player;
    verification def QuantityProducts {
        subject sut : Orion;
        doc /* Form acceleration and recover length. */
        objective { verify quantityProducts; }
        @VerificationTrace {
            requirementId = "R321";
            subsystem = "quantityProducts";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Division by the second factor recovers the first exponent after multiplication.";
            smtProof = "verification/smt/R321.py";
            component = "include/orion/Quantity.h";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R322> quantityTemperatureOffsets {
        subject system : Orion;
        doc /* Temperature conversions shall distinguish absolute temperatures from temperature differences. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R322";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy quantityTemperatureOffsets by player;
    verification def QuantityTemperatureOffsets {
        subject sut : Orion;
        doc /* Compare the ice point with a one degree interval. */
        objective { verify quantityTemperatureOffsets; }
        @VerificationTrace {
            requirementId = "R322";
            subsystem = "quantityTemperatureOffsets";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "The difference of two Celsius points equals their difference in kelvins.";
            smtProof = "verification/smt/R322.py";
            component = "include/orion/Quantity.h";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R323> physicalConstantsCatalogue {
        subject system : Orion;
        doc /* The constants catalogue shall record each value, SI unit, source edition and uncertainty or exact status. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R323";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy physicalConstantsCatalogue by player;
    verification def PhysicalConstantsCatalogue {
        subject sut : Orion;
        doc /* Check seven exact definitions and one measurement. */
        objective { verify physicalConstantsCatalogue; }
        @VerificationTrace {
            requirementId = "R323";
            subsystem = "physicalConstantsCatalogue";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Only the measured entry has positive uncertainty in the eight-entry catalogue.";
            smtProof = "verification/smt/R323.py";
            component = "src/orion/PhysicalConstants.cpp, include/orion/PhysicalProfile.h";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R324> physicalProfileSessionConstants {
        subject system : Orion;
        doc /* Each Play session shall use one immutable set of universal constants and one validated environment profile. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R324";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy physicalProfileSessionConstants by editor;
    verification def PhysicalProfileSessionConstants {
        subject sut : Orion;
        doc /* Change a selection across pause and restart. */
        objective { verify physicalProfileSessionConstants; }
        @VerificationTrace {
            requirementId = "R324";
            subsystem = "physicalProfileSessionConstants";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A fresh session keeps the selected value when the next selection changes.";
            smtProof = "verification/smt/R324.py";
            component = "src/orion/PhysicalProfile.cpp, include/orion/PhysicalProfile.h, include/orion/Simulation.h, src/orion/Simulation.cpp";
            tlaModel = "verification/tla/Profile.tla";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R325> physicalProfileDefaultGravity {
        subject system : Orion;
        doc /* The Earth profile shall default to gravitational acceleration of 9.81 m/s² along negative Y. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R325";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy physicalProfileDefaultGravity by player;
    verification def PhysicalProfileDefaultGravity {
        subject sut : Orion;
        doc /* Check the sign and magnitude of gravity. */
        objective { verify physicalProfileDefaultGravity; }
        @VerificationTrace {
            requirementId = "R325";
            subsystem = "physicalProfileDefaultGravity";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Downward Earth acceleration reduces vertical speed by 981 centimetres per second in one second.";
            smtProof = "verification/smt/R325.py";
            component = "src/orion/PhysicalProfile.cpp, include/orion/PhysicalProfile.h";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R326> physicalProfileProfileValidation {
        subject system : Orion;
        doc /* Profile validation shall reject non-finite values, incompatible units and invalid physical ranges before replacing session state. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R326";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy physicalProfileProfileValidation by editor;
    verification def PhysicalProfileProfileValidation {
        subject sut : Orion;
        doc /* Reject invalid fields and recover with a valid selection. */
        objective { verify physicalProfileProfileValidation; }
        @VerificationTrace {
            requirementId = "R326";
            subsystem = "physicalProfileProfileValidation";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "An invalid humidity or unit leaves the selected profile identifier unchanged.";
            smtProof = "verification/smt/R326.py";
            component = "src/orion/PhysicalProfile.cpp, include/orion/PhysicalProfile.h, include/orion/Simulation.h, src/orion/Simulation.cpp, src/orion/ProfileFields.h";
            bmcProof = "verification/bmc/Profile.cpp";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R327> physicalClockSubtick {
        subject system : Orion;
        doc /* Solvers shall synchronise internal time with each 60 Hz tick boundary without rounding event times to whole ticks. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R327";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy physicalClockSubtick by editor;
    verification def PhysicalClockSubtick {
        subject sut : Orion;
        doc /* Compare events inside one tick and across an endpoint. */
        objective { verify physicalClockSubtick; }
        @VerificationTrace {
            requirementId = "R327";
            subsystem = "physicalClockSubtick";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "Every interior event lies strictly between consecutive tick boundaries.";
            smtProof = "verification/smt/R327.py";
            component = "src/orion/PhysicalClock.cpp, include/orion/PhysicalProfile.h, include/orion/Simulation.h, src/orion/Simulation.cpp";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }

    requirement <R328> physicalProfileLegacyLoad {
        subject system : Orion;
        doc /* Orion shall apply Earth defaults to worlds that lack profiles without changing saved data. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Physical quantities and session profiles";
            clause = "R328";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    assert satisfy physicalProfileLegacyLoad by player;
    verification def PhysicalProfileLegacyLoad {
        subject sut : Orion;
        doc /* Load an empty project and compare the file bytes. */
        objective { verify physicalProfileLegacyLoad; }
        @VerificationTrace {
            requirementId = "R328";
            subsystem = "physicalProfileLegacyLoad";
            status = "verified";
            targetPhase = "Model invariant";
            proofScope = "A missing selection returns the Earth identity independent of the previous session.";
            smtProof = "verification/smt/R328.py";
            component = "src/orion/PhysicalProfile.cpp, include/orion/PhysicalProfile.h, include/orion/Simulation.h, src/orion/Simulation.cpp";
            runtimeTest = "tests/CorePhysics001Tests.cpp";
        }
    }
}
