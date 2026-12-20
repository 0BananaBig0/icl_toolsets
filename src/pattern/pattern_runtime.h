// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_RUNTIME_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_RUNTIME_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "pattern/pattern_design.h"

namespace pattern {
struct Netlist;
// One executed main command, including its nested operations.
struct SourceAction {
  size_t source = 0, offset = 0, begin = 0, end = 0;
  std::string prefix;
  // Source positions requiring vector-literal protection in Tcl wrappers.
  std::vector<size_t> vector_brackets;
  // Evaluated caller arguments, excluding the command word.
  std::vector<std::string> arguments{};
};
struct CallbackFillProjection {
  size_t node;
  bool redundant = false;
};

struct Operation {
  std::string command;
  std::vector<std::string> arguments;
  std::string origin;
  std::vector<std::string> call_stack;
  // Logical callback request; endpoint operations are appended at Apply.
  bool callback = false;
  // Invocation context survives resets inside callback bodies.
  bool callback_execution = false;
  // Actually invoked ReadCallBack context, including nested calls and resets.
  bool callback_read_execution = false;
  // Desired caller masks at native boundaries, never observed device values.
  std::map<size_t, std::string> callback_preserved{};
  // Actual automatic write-callback invocation, distinct from queued intent.
  bool callback_prerequisite = false;
  // Logical request indexes consumed by this callback expansion.
  std::vector<size_t> callback_consumed{};
  // Physical-only raw scan, or its consumed scope note; comparisons still run.
  bool raw_history_omitted = false;
  // Validated post-CSU intent for a static modeled child.
  bool modeled_raw_history = false;
  // Original canonical root scan identity; survives stream lowering.
  std::optional<size_t> modeled_history_source{};
  // Non-owning identity of a completed dynamic raw route; never serialized.
  std::weak_ptr<const void> modeled_history_route{};
  // Resolve at Apply, after effective writes and callback dispatch are known.
  std::shared_ptr<CallbackFillProjection> callback_fill{};
  // ICL scope of the invoking procedure, independent of iPrefix.
  size_t procedure_scope = 0;
  // Original commit site of an access combined with a different iApply.
  std::shared_ptr<const Operation> merged_apply{};
};

struct ReadbackUpdate {
  size_t node = 0;
  int64_t index = 0;
  char read = '?', miscompare = '?';
};
struct ScanReadbackUpdate {
  std::string target, chain, read, miscompare;
};
struct ReadbackUpdates {
  std::vector<ReadbackUpdate> bits;
  std::optional<uint64_t> failures;
  std::vector<ScanReadbackUpdate> scans{};
};

enum class SourceCheck { kFragment, kStrictFragment, kStandalone, kValidated };

// Check declarations together while retaining file-local Tcl boundaries.
bool ValidateVersionedStream(const std::vector<std::string>& paths,
                             const std::vector<std::string>& texts);

// Only the generator evaluates PDL. Editor tools continue using Document alone.
class Runtime {
 public:
  // Updates are deltas for this append-only stream, valid until the next call.
  using Readback = std::function<const ReadbackUpdates*(
      const std::vector<Operation>&, bool clear_status)>;
  // Preview status without publishing history or recording an observation.
  using StatusReadback =
      std::function<std::optional<uint64_t>(const std::vector<Operation>&)>;
  using HistoryReadback =
      std::function<bool(const std::vector<Operation>&, const Operation&)>;
  Runtime(const Design& design, const std::string& top);
  Runtime(const Design& design, const Netlist& netlist,
          bool trace_source = false, Readback readback = {},
          StatusReadback status_readback = {},
          HistoryReadback history_readback = {},
          uint64_t active_tck_period = 0);
  ~Runtime();
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;
  void Execute(const std::string& path, const std::string& text,
               SourceCheck check = SourceCheck::kFragment);
  // Validate the complete ordered stream, allowing queues across input files.
  bool HasPending() const;
  const std::string& TopPrefix() const;
  void CheckBoundary();
  void Finish();
  const std::vector<Operation>& operations() const;
  const std::vector<std::string>& warnings() const;
  int Level() const;
  bool CallbacksExecuted() const;
  bool ReadCallbacksExecuted() const;
  std::vector<SourceAction> SourceActions(bool whole_commands = false) const;

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_RUNTIME_H_
