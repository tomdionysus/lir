//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "dagda/context_v10.h"
#include "dannan/context.h"
#include "dannan/status/log.h"

namespace lir::broker {

// Answers for the writes a node made while it was away longer than the store
// can tell a late write from a removed one, which Dagda hands over and does
// not merge. Each is kept with its original stamp, so the later write stands.
// Left out, and logged where it is a message: one the cluster does not hold
// and may have removed since, and one whose payload is gone.
class LateData {
 public:
  struct Space {
    dagda::heads::SpaceId id;
    // As the log names one of its writes: "the retained message on".
    std::string what;
    // A write left out is logged, by its key.
    bool log_left_out = false;
  };
  struct Limits {
    // Each call into the store.
    std::chrono::milliseconds deadline{10000};
    // Keys one list call asks for.
    uint32_t page = 256;
    // Before a batch not settled is tried again; doubles up to the most.
    std::chrono::milliseconds delay{1000};
    std::chrono::milliseconds delay_most{60000};
  };

  // `port` and `time` outlive it. A batch of any space but `spaces`, or one
  // that must be decided on rather than merged, is left for an operator.
  LateData(dagda::v10::LateDataPort& port, std::vector<Space> spaces, dannan::Time& time, boost::asio::any_io_executor executor,
           dannan::status::ScopedLogger logger, Limits limits);
  // From any thread but the port's notice. Waits for a notice in flight. A
  // batch not yet answered stays with the store.
  ~LateData();
  LateData(const LateData&) = delete;
  LateData& operator=(const LateData&) = delete;

  // Called once: the batches waiting, then each as it is handed over, one at a
  // time. Waits on nothing.
  void start();

 private:
  struct Inner;
  std::shared_ptr<Inner> _inner;
  uint64_t _watch = 0;
  bool _watching = false;
};

}  // namespace lir::broker
