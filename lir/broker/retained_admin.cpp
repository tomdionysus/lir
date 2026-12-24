//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/retained_admin.h"

#include <utility>

namespace lir::broker {

void RetainedAdministration::page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(Page)> done) {
  _space.page(std::move(after), most, std::move(executor), std::move(done));
}

void RetainedAdministration::one(std::string topic, boost::asio::any_io_executor executor, std::function<void(One)> done) {
  _space.one(std::move(topic), std::move(executor), std::move(done));
}

void RetainedAdministration::payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(Payload)> done) {
  _space.payload(std::move(topic), std::move(executor), std::move(done));
}

void RetainedAdministration::remove(std::string topic, std::string version, boost::asio::any_io_executor executor, std::function<void(Removed)> done) {
  mqtt::Publish empty;
  empty.topic = topic;
  empty.retain = true;
  // No client published it, so No Local holds it back from none.
  auto cleared = [&delivery = _delivery, empty = std::move(empty)] { (void)delivery.publish(empty, ""); };
  _space.remove(std::move(topic), std::move(version), std::move(cleared), std::move(executor), std::move(done));
}

}  // namespace lir::broker
