//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/opening.h"

#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <mutex>
#include <utility>

namespace lir::broker {

struct Opening::Inner : std::enable_shared_from_this<Opening::Inner> {
  Inner(std::vector<Space> given, dannan::Time& clock, boost::asio::any_io_executor executor, std::chrono::milliseconds delay, Told to)
      : spaces(std::move(given)), time(clock), strand(boost::asio::make_strand(std::move(executor))), retry(delay), told(std::move(to)) {}

  // On the strand, as all that follows. The lock is held through each call
  // out, so none is under way once the destructor has returned.
  void next() {
    std::lock_guard lock(mutex);
    if (stopped) return;
    if (at == spaces.size()) return told.opened();
    std::weak_ptr<Inner> weak = weak_from_this();
    spaces[at].open([weak](dagda::SpaceOpened opened) {
      if (auto self = weak.lock()) boost::asio::post(self->strand, [self, opened = std::move(opened)] { self->answered(opened); });
    });
  }

  void answered(const dagda::SpaceOpened& opened) {
    if (!opened.opened) return try_later(spaces[at].what + ": " + opened.why);
    ++at;
    next();
  }

  void try_later(const std::string& why) {
    {
      std::lock_guard lock(mutex);
      if (stopped) return;
      if (why != last_why) told.waiting(why);
      last_why = why;
    }
    std::weak_ptr<Inner> weak = weak_from_this();
    time.after(retry, [weak] {
      if (auto self = weak.lock()) boost::asio::post(self->strand, [self] { self->next(); });
    });
  }

  const std::vector<Space> spaces;
  dannan::Time& time;
  boost::asio::strand<boost::asio::any_io_executor> strand;
  const std::chrono::milliseconds retry;
  const Told told;
  size_t at = 0;
  std::string last_why;
  std::mutex mutex;
  // Guarded by `mutex`.
  bool stopped = false;
};

Opening::Opening(std::vector<Space> spaces, dannan::Time& time, boost::asio::any_io_executor executor, std::chrono::milliseconds retry, Told told)
    : _inner(std::make_shared<Inner>(std::move(spaces), time, std::move(executor), retry, std::move(told))) {}

Opening::~Opening() {
  std::lock_guard lock(_inner->mutex);
  _inner->stopped = true;
}

void Opening::start() {
  boost::asio::post(_inner->strand, [inner = _inner] { inner->next(); });
}

}  // namespace lir::broker
