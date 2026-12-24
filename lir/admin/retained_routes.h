//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <cstddef>

#include "dannan/admin/lists.h"
#include "lir/contract/retained_admin.h"

// The admin API's retained messages (TODO/2026-12-23-admin-plugin.md,
// "Routes"): the list, one, its payload and its removal.
namespace lir::admin {

// The list's fields and JSON.
dannan::admin::ListSpec<contract::RetainedEntry> retained_spec();

// The retained messages as the kit's lists read them. The port reads in topic
// order; any other order reads every part and holds only the best `most` of
// what it has seen, never the whole list. Thread-safe as the port is.
class RetainedSource final : public dannan::admin::ListSource<contract::RetainedEntry> {
 public:
  // The most messages asked of the port at once.
  static constexpr size_t part = 1000;

  // Both outlive every read.
  RetainedSource(const dannan::admin::ListSpec<contract::RetainedEntry>& spec, contract::RetainedAdmin& retained) : _spec(spec), _retained(retained) {}

  void read(const dannan::admin::ListQuery& query, size_t most, boost::asio::any_io_executor executor,
            std::function<void(std::optional<std::vector<contract::RetainedEntry>>, std::string)> done) override;

 private:
  const dannan::admin::ListSpec<contract::RetainedEntry>& _spec;
  contract::RetainedAdmin& _retained;
};

// The four routes. It outlives the Api it adds them to, and `retained`
// outlives it.
class RetainedRoutes {
 public:
  RetainedRoutes(dannan::admin::Api& api, contract::RetainedAdmin& retained);
  RetainedRoutes(const RetainedRoutes&) = delete;
  RetainedRoutes& operator=(const RetainedRoutes&) = delete;

 private:
  const dannan::admin::ListSpec<contract::RetainedEntry> _spec = retained_spec();
  RetainedSource _source;
};

}  // namespace lir::admin
