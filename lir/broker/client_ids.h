//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include "dagda/context.h"
#include "dannan/context.h"
#include "dannan/status/log.h"
#include "lir/contract/client_ids.h"

// One connection per client id on Dagda's register map
// (TODO/2026-12-02-client-ids.md): one register space, `client_id_space`,
// opened by every node, a client id's register naming the connection that
// holds it. Two claims are ordered by D6's (hlc stamp, node id), on any nodes
// and across a split; a node learns that another took a client id from its
// watch on the space, which its store's maintenance passes move for peers'
// commits and after a heal. A claim is put once and stands until its connection
// ends: the node that made it removes it then, or when it is back from a stop
// that left it. Nothing here is stored, replicated or merged by Lir.
namespace lir::broker {

inline constexpr std::string_view client_id_space = "lir/clients";

class ClientIdSpace final : public contract::ClientIds {
 public:
  // Commits register operations to a space, all or nothing: the store's own
  // Registers::commit, which the composition root hands over.
  using Commit = std::function<void(const dagda::heads::SpaceId& space, std::vector<dagda::heads::RegisterOp> ops, std::chrono::milliseconds deadline,
                                    boost::asio::any_io_executor executor, dagda::Context::Registers::Committed done)>;
  static Commit commits_of(dagda::Context& store);

  // The bytes of a claim, as the limits count them: its client id, and the
  // token of the connection that claims it.
  static constexpr size_t owner_token_bytes = 32;
  static constexpr size_t longest_claim_bytes = client_id_max_bytes + owner_token_bytes;

  struct Limits {
    // Each read of the store, and its open.
    std::chrono::milliseconds deadline{10000};
    // A claim is answered within these two: the longest it waits to be in a
    // commit, and the deadline of a commit.
    std::chrono::milliseconds wait{5000};
    std::chrono::milliseconds commit{5000};
    // One commit's most claims, and bytes of their keys and values; then the
    // same of the claims waiting for one, past which a claim is refused as
    // busy (the coordinator, 2026-12-11, measured:
    // TODO/2026-12-11-joined-claims.md).
    size_t claims_per_commit = 1000;
    size_t bytes_per_commit = 1024 * 1024;
    size_t claims_waiting = 3000;
    size_t bytes_waiting = 2 * 1024 * 1024;
    // Keys one read of the changes or of the list visits, a page at a time.
    size_t page = 256;
    // Before what could not be read, or removed or claimed again, is tried
    // again.
    std::chrono::milliseconds retry{1000};
  };

  // `self` is this node. `store` and `time` outlive it, and `executor`'s context, where every
  // completion runs, outlives the store's work. Opens nothing: open() does.
  ClientIdSpace(dagda::Context& store, Commit commit, dagda::heads::NodeId self, dannan::Time& time, boost::asio::any_io_executor executor,
                dannan::status::ScopedLogger logger, Limits limits);
  ClientIdSpace(dagda::Context& store, Commit commit, dagda::heads::NodeId self, dannan::Time& time, boost::asio::any_io_executor executor,
                dannan::status::ScopedLogger logger)
      : ClientIdSpace(store, std::move(commit), self, time, std::move(executor), std::move(logger), Limits{}) {}
  // Withdraws the watch and refuses the claims waiting.
  ~ClientIdSpace() override;
  ClientIdSpace(const ClientIdSpace&) = delete;
  ClientIdSpace& operator=(const ClientIdSpace&) = delete;

  // Opens or joins the space on this node, with Dagda's defaults and a
  // majority asked of each commit (majority.h), watches it, starts removing the
  // claims this node left when it last stopped, and posts what the open came to
  // to the executor. Until it has opened, every claim fails, saying so.
  void open(std::function<void(dagda::SpaceOpened)> done);

  uint64_t claim(std::string client_id, boost::asio::any_io_executor executor, std::function<void(Claim)> done, std::function<void()> taken) override;
  void release(uint64_t token) override;

  // `node` has left the cluster for good, so no connection holds the claims it
  // made: they are removed. A node that is only down or cut off is not gone.
  void node_gone(dagda::heads::NodeId node);

  // Claims that stand on this node, and connections ended for a later claim,
  // since it was made; and the registers written, removals included, that no
  // majority is known to hold yet. A claim of those is accepted: both sides of
  // a split serve, and the later claim ends the earlier connection after it.
  // Waits on nothing.
  uint64_t claimed() const noexcept;
  uint64_t taken() const noexcept;
  uint64_t not_yet_safe() const noexcept override;

 private:
  struct Inner;
  std::shared_ptr<Inner> _inner;
};

}  // namespace lir::broker
