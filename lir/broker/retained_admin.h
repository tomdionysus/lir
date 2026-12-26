//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <memory>

#include "lir/broker/delivery.h"
#include "lir/broker/retained.h"
#include "lir/contract/retained_admin.h"

namespace lir::broker {

// A node's retained messages for an administrator: read from and removed in
// the space its links retain in, a removal told to the subscribers connected
// now through its delivery. A removal may still be under way when this goes: it
// is finished all the same, and the subscribers are not told. Thread-safe.
class RetainedAdministration final : public contract::RetainedAdmin {
 public:
  // `space` and `delivery` outlive it.
  RetainedAdministration(RetainedSpace& space, Delivery& delivery);
  // Waits for a removal telling the subscribers now.
  ~RetainedAdministration() override;
  RetainedAdministration(const RetainedAdministration&) = delete;
  RetainedAdministration& operator=(const RetainedAdministration&) = delete;

  void page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(Page)> done) override;
  void one(std::string topic, boost::asio::any_io_executor executor, std::function<void(One)> done) override;
  void payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(Payload)> done) override;
  void remove(std::string topic, std::optional<std::string> version, boost::asio::any_io_executor executor, std::function<void(Removed)> done) override;

 private:
  RetainedSpace& _space;
  // What a removal under way tells the subscribers through, shared with it.
  struct Subscribers;
  std::shared_ptr<Subscribers> _subscribers;
};

}  // namespace lir::broker
