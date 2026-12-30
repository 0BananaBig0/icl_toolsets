// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_SCHEDULER_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_SCHEDULER_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "pattern/pattern_netlist.h"
#include "pattern/pattern_runtime.h"
#include "pattern/pattern_stil.h"

namespace pattern {
struct ReadAhead {
  // Both pointers borrow from the caller's operation vector during Apply.
  const Operation* read = nullptr;
  const std::string* idle_count = nullptr;
};
struct ScanLane {
  std::string input, output, serial, serial_expected;
  // Empty clocks every shift. Otherwise each 1 pulses this lane on that slot.
  std::string shift_enable{};
};
struct PrimaryRead {
  BitReference bit;
  size_t route = 0;
};
struct ScanStep {
  bool instruction = false, together = false;
  // Continue the current PDL apply through the following physical step.
  bool defer_apply = false;
  std::string input, output, serial, serial_expected;
  // Simultaneous chains use lanes; scalar fields remain empty for those steps.
  std::vector<ScanLane> lanes;
  std::map<std::string, std::string> loads;
  std::map<std::string, std::string> writes, expected;
  // Selected routes when observing; not serialized as hardware or assumptions.
  std::vector<PrimaryRead> primary_reads;
  // Selected IR lanes; an empty set retains the scalar instruction flag.
  std::set<size_t> instruction_taps;
  std::vector<TapVector> tap_vectors;
  // Resolved 01x masks needed to reproduce extra shifts on logical replay.
  std::map<size_t, std::string> extended_holds;
  // Emit physical vectors while the logical apply infers setup or cleanup.
  bool implicit_setup = false;
};
struct RawHistoryProjection {
  std::string target, expected;
  size_t offset = 0;
  bool inverted = false;
};
// Plans serial transactions on SI/SO boundaries or common-phase TAPs, and
// writes through primary DataInPort networks or scan-driven DataRegisters.
// State assumptions are explicit PDL declarations, never inferred from
// ResetValue metadata.
// The borrowed netlist must outlive the scheduler.
class ScanScheduler {
 public:
  // Logical bits at their selected PIO frame or serial return.
  // State is committed before delivery; subscriber errors do not undo it.
  // Publish observations only after Apply returns successfully.
  using Observation =
      std::function<void(const std::vector<BitReference>&, const std::string&)>;
  using PioObservation = Observation;
  using RawObservation =
      std::function<void(const Operation&, const std::string&)>;
  explicit ScanScheduler(const Netlist& netlist, const TapStil* stil = nullptr);
  ScanScheduler(const ScanScheduler& other);
  ~ScanScheduler();
  bool HasOpaqueChild() const;
  // The most recent scalar raw CSU captured a dynamic route.
  bool DynamicRawHistory() const;
  // root_scan is the canonical result of the current successful raw CSU.
  // Saved dynamic results from another execution are rejected.
  std::optional<RawHistoryProjection> ModeledRawHistory(
      const Operation& note, const Operation& root_scan);
  void Reset(bool synchronous = false, bool physical = false,
             std::vector<TapVector>* vectors = nullptr);
  void CheckPhysicalWait() const;
  void CheckStationaryTap(const std::map<size_t, std::string>& preserved) const;
  // Returns whether a timed wait has capture links between root clocks.
  bool CheckActiveTckWait(bool allow_capture_links) const;
  // Capture the held pins after the stationary TAP check.
  TapVector CaptureIdleTap() const;
  // Preserved values use 'x' for unprotected bits, '0'/'1' for held bits.
  void Idle(uint64_t cycles,
            const std::map<size_t, std::string>& preserved = {},
            bool physical = false, TapVector* vector = nullptr);
  void TimedIdle(uint64_t ns, const TapClockTimings& timing,
                 const std::map<size_t, std::string>& preserved, bool physical,
                 std::vector<TapVector>* vectors);
  void Assume(const std::string& target, const std::string& bits);
  void Assume(const std::string& target, const std::string& bits,
              const std::map<size_t, std::string>& preserved);
  static ReadAhead AdjacentRead(const std::vector<Operation>& operations,
                                size_t apply);
  // Physical mode replays one exact binary TAP CSU; writes are scan loads.
  std::vector<ScanStep> Apply(
      const std::vector<Operation>& operations, bool together = false,
      const std::map<size_t, std::string>& preserved = {},
      bool explicit_writes = true, bool physical = false,
      const PioObservation& observe = {},
      const std::map<size_t, std::string>& caller_goals = {},
      ReadAhead next_read = {},
      // Only ordinary logical applies without outstanding reservations.
      bool allow_selectors = false);
  // Execute planned primary frames on actual state, validating actual routes.
  // DataRegister goal markers do not drive or assume storage.
  // Read steps require Apply with a nonempty observation callback to record
  // route metadata, even when its planned observation values are discarded.
  void ReplayPrimary(const std::vector<Operation>& operations,
                     const std::vector<ScanStep>& steps,
                     const std::map<size_t, std::string>& preserved = {},
                     const PioObservation& observe = {},
                     const std::map<size_t, std::string>& caller_goals = {});
  // Raw scans target a known root route or disjoint accessible child
  // intervals, or a known-binary IR/full-path DR on one bound root
  // client-TAP. An ordinary queue may prepare a modeled client before its
  // route/length check.
  void Override(const Operation& op);
  void CheckOverride(const Operation& op,
                     const std::vector<BitReference>& bits) const;
  Operation NormalizeScan(const Operation& operation,
                          bool defer_length = false);
  // Preserve stable knowledge and explicit opaque-child request identity.
  std::vector<Operation> OpaqueScanNotes() const;
  void RestoreOpaqueScanNote(const Operation& note);
  // Validated unknown observation; no hardware transaction or failure recount.
  std::optional<ScanReadbackUpdate> OpaqueRawHistory(
      const Operation& note) const;
  // Canonical fields of one raw CSU; the caller emits one following Apply.
  // Parallel fields retain distinct chain names and share concrete hardware
  // state.
  // Assigned reports explicitly addressed pre-CSU registers on success.
  // Preparations opts into child setup and receives every prefix CSU.
  // Vector export requires a TapStil and one exact physical TAP scan.
  std::vector<Operation> ApplyRawScans(
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& preserved = {},
      std::set<size_t>* assigned = nullptr,
      std::vector<ScanStep>* preparations = nullptr,
      const RawObservation& observe = {}, bool physical = false,
      std::vector<TapVector>* vectors = nullptr, bool together = false);
  std::string Value(const std::string& target) const;
  std::optional<size_t> TapOwner(size_t node) const;
  // Bits that steer scan muxes and (in scan procedures) select interfaces.
  std::map<size_t, std::string> RoutingBits(bool interfaces) const;
  // One representative register per local reset signal and receiving scope,
  // mapped to its storage and primary inputs. Read levels in one snapshot.
  using ResetControls = std::set<std::pair<size_t, int64_t>>;
  using ResetSources = std::map<size_t, ResetControls>;
  ResetSources LocalResetSources() const;
  ResetControls ActiveResetControls(const BitReference& reset) const;
  ResetControls ReleaseControls(const BitReference& reset) const;
  std::string ResetLevels(const std::vector<BitReference>& signals) const;
  // At each blocked access, retain only the pin bits already supplied by
  // the call. The other bits are still controlled by the caller.
  struct ResetPreview {
    ResetControls written;
    std::map<size_t, std::map<size_t, std::string>> blocked;
  };
  // Reset-only control writes, grouped by dependency depth; no SIB setup.
  // Unwritten masks use '1' for taken bits that must not be assigned.
  std::vector<std::vector<Operation>> ResetPrerequisites(
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& preserved = {},
      const std::map<size_t, std::string>& unwritten = {},
      const ResetPreview* preview = nullptr);
  // Order observed local reset controls by dependency. An x skips that bit.
  std::vector<std::vector<Operation>> GroupResetWrites(
      const std::map<size_t, std::string>& releases) const;
  // A caller preview collects blocked targets at their actual apply sites.
  // Without a collector, reject the first blocked access.
  void CheckLocalResets(const std::vector<Operation>& operations,
                        ResetPreview* preview = nullptr) const;

 private:
  Operation ApplyScansWithMode(const std::vector<Operation>& operations,
                               const std::map<size_t, std::string>& preserved,
                               std::set<size_t>* assigned,
                               std::vector<ScanStep>* preparations,
                               const RawObservation& observe, bool physical,
                               std::vector<TapVector>* vectors = nullptr,
                               bool together = false);
  class Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_SCHEDULER_H_
