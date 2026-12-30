// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace pattern {
struct Netlist;
class NetworkState;
class TapExecution;

struct TapVector {
  std::string clocks, drives, compares;
  uint64_t duration = 0;
  uint64_t repetitions = 1;
  bool independent_idle = false;
};

// The scheduler captures vectors on its trial ScanSteps. Only committed steps
// are appended to the output.
class TapStil {
 public:
  using Timing = std::array<uint64_t, 4>;
  static void ValidateTiming(const Timing& timing);
  TapStil(const Netlist& netlist, const Timing& timing,
          const std::map<std::string, Timing>& overrides);
  TapVector Capture(const NetworkState& state,
                    const std::set<size_t>& clocks) const;
  TapVector CaptureLevels(const NetworkState& state, uint64_t duration) const;
  void Compare(const TapExecution& run, const std::string& pin, char value,
               TapVector* vector) const;
  bool HasDifferentTimeplates(const std::set<size_t>& active = {}) const;
  struct CascadeCycle {
    struct Event {
      std::set<size_t> rising, falling;
      std::string clocks;
      uint64_t duration;
      bool strobe;
    };
    std::string output;
    size_t return_index;
    std::vector<Event> events;
  };
  std::optional<CascadeCycle> CascadeTiming(
      const std::vector<std::string>& prefix, const std::set<size_t>& active,
      const TapExecution& start) const;
  void ReplayCascadeCycle(const CascadeCycle& cycle,
                          const std::map<size_t, std::string>& pins,
                          const TapVector& nominal, TapExecution& run,
                          const std::function<void(const NetworkState&)>& check,
                          std::vector<TapVector>* vectors) const;
  void Retime(std::vector<TapVector>* vectors, TapExecution& start,
              const TapExecution& reference,
              const std::function<void(const NetworkState&)>& check) const;
  void Append(const std::vector<TapVector>& vectors, bool reset = false);
  uint64_t TesterPeriod() const { return timings_.front()[0]; }
  uint64_t CommonWaitPeriod() const;
  void CheckActiveTckPeriod(uint64_t period) const;
  void AppendNote(const std::string& text);
  std::string Finish();

 private:
  struct Return {
    std::string tap;
    size_t index;
  };
  void CheckVector(const TapVector& vector) const;
  void CheckIsolation(const TapExecution& run) const;
  enum class ClockWaveform { kPulse, kLevel, kPerClockPulse };
  size_t AddTable(const Timing& timing, ClockWaveform waveform);
  const Netlist& netlist_;
  std::vector<size_t> clocks_, drives_, returns_, clock_tables_;
  std::vector<size_t> drive_domains_, return_domains_;
  std::vector<Timing> timings_;
  std::vector<std::string> clock_names_, table_names_;
  std::map<std::string, Return> return_pins_;
  std::map<uint64_t, size_t> event_tables_;
  std::optional<size_t> independent_idle_table_;
  std::string drive_group_, return_group_, text_, patterns_;
  size_t current_table_ = 0;
  bool has_vectors_ = false;
  mutable bool isolation_checked_ = false;
};

using TapClockTimings = std::map<size_t, TapStil::Timing>;
TapClockTimings ResolveTapTimings(
    const Netlist& netlist, const TapStil::Timing& timing,
    const std::map<std::string, TapStil::Timing>& overrides);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_
