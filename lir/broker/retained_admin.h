//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include "lir/broker/delivery.h"
#include "lir/broker/retained.h"
#include "lir/contract/retained_admin.h"

namespace lir::broker {

// A node's retained messages for an administrator: read from and removed in
// the space its links retain in, a removal told to the subscribers connected
// now through its delivery. Holds no state of its own.
class RetainedAdministration final : public contract::RetainedAdmin {
 public:
  // `space` outlives it, and `delivery` the store's work: a removal under way
  // may still tell the subscribers after this has gone.
  RetainedAdministration(RetainedSpace& space, Delivery& delivery) : _space(space), _delivery(delivery) {}

  void page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(Page)> done) override;
  void one(std::string topic, boost::asio::any_io_executor executor, std::function<void(One)> done) override;
  void payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(Payload)> done) override;
  void remove(std::string topic, std::string version, boost::asio::any_io_executor executor, std::function<void(Removed)> done) override;

 private:
  RetainedSpace& _space;
  Delivery& _delivery;
};

}  // namespace lir::broker
