//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dagda/context.h"
#include "dannan/context.h"

namespace lir::broker {

// Opens a node's spaces one after another, each tried until it opens. A node
// that is not yet founded, or whose store cannot be used yet, stays up
// meanwhile and says what it waits for.
class Opening {
 public:
  struct Space {
    std::string what;
    // Answers once, within a deadline of its own.
    std::function<void(std::function<void(dagda::SpaceOpened)>)> open;
  };
  // What became of it, each called on the executor: `waiting` with the reason
  // when a space did not open and the reason is not the one last told;
  // `opened` once, when all have.
  struct Told {
    std::function<void(const std::string& why)> waiting;
    std::function<void()> opened;
  };

  // `time`, and what the spaces refer to, outlive it. Destroying it, from any
  // thread but not from what it calls, stops the tries; an open under way may
  // still answer, and nothing is told of it.
  Opening(std::vector<Space> spaces, dannan::Time& time, boost::asio::any_io_executor executor, std::chrono::milliseconds retry, Told told);
  ~Opening();
  Opening(const Opening&) = delete;
  Opening& operator=(const Opening&) = delete;

  // Called once. Waits on nothing.
  void start();

 private:
  struct Inner;
  std::shared_ptr<Inner> _inner;
};

}  // namespace lir::broker
