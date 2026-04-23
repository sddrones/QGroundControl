---
name: strike-guidance-plan
overview: Implement a staged QGC workflow for third-party UDP multi-target input, multi-vehicle strike task orchestration, real-time latitude/longitude/altitude guidance, and red/blue trajectory visualization. The first delivery target is an operable FlyView MVP that remains compatible with PX4 and ArduPilot.
todos:
  - id: build-standalone-target-simulator
    content: Build a standalone target simulator with fixed rate, single target, straight-line constant-speed motion, and start-to-goal interpolation for early integration.
    status: pending
  - id: define-strike-domain
    content: Define the target data model, strike task model, state machine, and C++/QML event contract.
    status: pending
  - id: build-udp-target-ingest
    content: Implement TargetUdpBridge and TargetTrackManager for UDP multi-target parsing, track caching, and QML exposure.
    status: pending
  - id: implement-guidance-executor
    content: Implement a multi-vehicle guidance executor driven by third-party real-time latitude, longitude, and altitude data through the Vehicle guided interface.
    status: pending
  - id: add-flyview-ui-map-layer
    content: Add a FlyView strike task panel and red/blue trajectory map layers with task create, start, and stop controls.
    status: pending
  - id: validate-safety-and-tests
    content: Add safety constraints, logging, and SITL integration checks, then complete milestone acceptance.
    status: pending
isProject: false
---

# QGC Mid-Course Strike Guidance Implementation Plan

## Goals and Boundaries

- First-version goal: implement third-party UDP multi-target input, strike task creation for multiple vehicles and targets, guidance using each target's latest latitude/longitude/altitude, lock/miss event handling, manual task termination, and map display of blue vehicle tracks plus red target tracks.
- Compatibility scope: support both PX4 and ArduPilot through QGC's existing `Vehicle` and `FirmwarePlugin` abstractions, without assembling MAVLink directly in upper layers.
- Out of scope for this phase: weapon-specific details, high-fidelity ballistic solving, and a standalone replay system. Those can be expanded later.

## Existing Reusable Capabilities

- UDP business input pattern: [`D:/Work/QGroundControl/src/VideoManager/OnlyDigitalUdpBridge.cc`](D:/Work/QGroundControl/src/VideoManager/OnlyDigitalUdpBridge.cc) and [`D:/Work/QGroundControl/src/VideoManager/VideoManager.cc`](D:/Work/QGroundControl/src/VideoManager/VideoManager.cc).
- Guided flight chain: [`D:/Work/QGroundControl/src/FlyView/GuidedActionsController.qml`](D:/Work/QGroundControl/src/FlyView/GuidedActionsController.qml) -> [`D:/Work/QGroundControl/src/Vehicle/Vehicle.cc`](D:/Work/QGroundControl/src/Vehicle/Vehicle.cc) -> [`D:/Work/QGroundControl/src/FirmwarePlugin/APM/APMFirmwarePlugin.cc`](D:/Work/QGroundControl/src/FirmwarePlugin/APM/APMFirmwarePlugin.cc) / [`D:/Work/QGroundControl/src/FirmwarePlugin/PX4/PX4FirmwarePlugin.cc`](D:/Work/QGroundControl/src/FirmwarePlugin/PX4/PX4FirmwarePlugin.cc).
- Multi-vehicle selection entry point: [`D:/Work/QGroundControl/src/Vehicle/MultiVehicleManager.cc`](D:/Work/QGroundControl/src/Vehicle/MultiVehicleManager.cc) (`selectedVehicles`).
- Map trajectory drawing: [`D:/Work/QGroundControl/src/FlyView/FlyViewMap.qml`](D:/Work/QGroundControl/src/FlyView/FlyViewMap.qml) (`MapPolyline`).

## Implementation Phases

### Phase 0: Standalone Third-Party Target Simulator

- Deliver a standalone program outside the QGC process to emulate early third-party target input.
- First-version capabilities:
  - Fixed configurable send rate.
  - Single-target scenario.
  - Straight-line trajectory from a configured start latitude/longitude/altitude to a configured goal latitude/longitude/altitude.
  - Continuous UDP output of current target latitude, longitude, and altitude.
- Data contract alignment with QGC:
  - Use the same UDP port and message format as the formal third-party source.
  - Keep a timestamp field so QGC can evaluate timeout and freshness.

### Phase 1: Target UDP Ingest and Normalization

- Add an independent module, preferably `src/Strike/`, so task logic stays separate from the video domain.
- Add `TargetUdpBridge` based on the OnlyDigitalUdpBridge pattern:
  - Listen on a fixed UDP port and receive multi-target JSON packets.
  - Validate fields, debounce timestamps, deduplicate target IDs, and expire stale targets.
- Add `TargetTrackManager`:
  - Maintain target trajectory caches keyed by target ID.
  - Expose latest target state and historical track points to QML.

### Phase 2: Strike Task Domain Model and State Machine

- Add `StrikeTaskManager` visible to QML:
  - Task structure: task ID, participating vehicles, targets, per-vehicle target binding, and task status.
  - State machine: `Created -> Running -> (LockedPerVehicle | MissedPerVehicle loop) -> Finished/Stopped`.
- Add task operations:
  - `createTask(selectedVehicles, selectedTargets)`
  - `startTask(taskId)`
  - `stopTask(taskId, reason)`
  - Event inputs: `onVehicleLocked(vehicleId)` and `onVehicleMissed(vehicleId)`.

### Phase 3: Real-Time Coordinate Guidance Executor

- Add `StrikeGuidanceExecutor`:
  - On each schedule tick, read the latest third-party target latitude, longitude, and altitude directly. Do not forecast trajectory.
  - Convert the real-time coordinate into the next guided target point and send it.
- Multi-vehicle dispatch strategy:
  - Periodically iterate participating vehicles and call `vehicle.guidedModeGotoLocation(...)`.
  - Stop updates for a vehicle after its lock event. Resume periodic guidance after its miss event.
- Firmware differences are absorbed through `Vehicle` and `FirmwarePlugin`:
  - PX4 and APM both use the public `Vehicle` interface and reuse existing `DO_REPOSITION` or fallback behavior.

### Phase 4: FlyView Task UI and Trajectory Visualization

- Add a strike task panel in FlyView:
  - Target list from UDP input, with multi-select support.
  - Vehicle list from `selectedVehicles`, with multi-select support.
  - Create task, start task, and manual stop controls.
- Add trajectory layers on the map:
  - Vehicle tracks in blue, one track per vehicle.
  - Target tracks in red, one track per target.
  - Use `MapItemView + MapPolyline` bound to manager data and keep a layer toggle.

### Phase 5: Safety and Engineering Hardening

- Runtime constraints:
  - Reject guidance and warn on distance, altitude, or no-fly-zone validation failure.
  - Pause guidance and warn on packet timeout or target invalidation when no fresh real-time coordinate is available.
- Logging and replay support:
  - Record task state transitions, every guidance command, and lock/miss events.
- Tests:
  - Unit scope: target parsing, state machine, real-time coordinate scheduling, and timeout handling.
  - Integration scope: SITL scripts for multi-vehicle and multi-target simulation.

## Suggested Data Flow

```mermaid
flowchart LR
udpSource[ThirdPartyUdpTargets] --> targetBridge[TargetUdpBridge]
targetBridge --> trackMgr[TargetTrackManager]
trackMgr --> taskMgr[StrikeTaskManager]
multiVeh[MultiVehicleManagerSelectedVehicles] --> taskMgr
taskMgr --> guidanceExec[StrikeGuidanceExecutor]
guidanceExec --> vehicleApi[VehicleGuidedModeGoto]
vehicleApi --> fwPlugin[FirmwarePluginPX4orAPM]
trackMgr --> flyMap[FlyViewMapTrajectories]
taskMgr --> flyPanel[FlyViewStrikePanel]
```

## Milestones and Acceptance

- M0 simulator: the standalone program outputs single-target straight-line constant-speed UDP data at a fixed rate, and QGC receives it reliably.
- M1 ingest: QGC parses target data reliably and displays target tracks.
- M2 closed loop: users can create and start multi-vehicle, multi-target tasks, and vehicles periodically execute guided flight.
- M3 events: after receiving lock or miss events, the state machine behaves as expected.
- M4 visualization: FlyView reliably displays blue vehicle tracks and red target tracks.
- M5 safety: manual termination takes effect immediately, abnormal links recover, and logs are clear.

## Accelerated Schedule

### Week 1: Required M0 + M1

- Day 1: Freeze UDP protocol fields, including target ID, latitude/longitude/altitude, timestamp, send rate, and sample packets.
- Day 2: Complete the standalone simulator foundation: configuration loading, UDP send loop, and logging.
- Day 3: Complete single-target straight-line constant-speed trajectory generation and stable sending.
- Day 4: Complete QGC `TargetUdpBridge` packet receive, validation, debounce, and freshness checks.
- Day 5: Complete basic target point/track display in QGC and verify simulator-to-map end-to-end flow.

### Week 2: Required M2 + M3 + Minimum M4

- Day 6: Complete the `StrikeTaskManager` task model for create, start, stop, and per-vehicle target binding.
- Day 7: Connect multi-vehicle selection and task dispatch entry points. Complete minimum task panel interactions.
- Day 8: Complete `StrikeGuidanceExecutor` periodic scheduling driven by real-time coordinates and `guidedModeGotoLocation`.
- Day 9: Connect lock/miss events and complete core state machine integration.
- Day 10: Complete FlyView red/blue trajectory visualization and basic exception handling for a demonstrable build.

### Week 3: Hardening M5

- Day 11-12: Harden exception and safety strategy for packet timeout, target invalidation, and distance/altitude constraints.
- Day 13-14: Run SITL regression checks for PX4/APM, multi-vehicle stability, and performance observations.
- Day 15: Close defects, tune default parameters, and prepare delivery documentation and integration notes.
