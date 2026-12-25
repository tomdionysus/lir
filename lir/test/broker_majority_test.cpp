//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include "lir/broker/majority.h"

namespace lir::broker {
namespace {

using Turned = NotYetSafe::Turned;

dagda::RegisterEvidence commit(uint64_t stamp, bool majority) {
  dagda::RegisterEvidence out;
  out.mutation.finished = majority;
  out.mutation.short_of_majority = !majority;
  out.written["t"].stamp = stamp;
  return out;
}

TEST(Majority, TheSpacesAskForOneAndTheLaterWrite) {
  EXPECT_TRUE(majority_registers().majority);
  EXPECT_EQ(majority_registers().form.concurrent, dagda::heads::ConcurrentRule::later_write_wins);
}

TEST(Majority, AFinishedCommitMakesTheEarlierOnesSafe) {
  NotYetSafe writes;
  EXPECT_EQ(writes.ended(commit(1, true), 1), Turned::no);
  EXPECT_EQ(writes.ended(commit(2, false), 3), Turned::unsafe);
  EXPECT_EQ(writes.ended(commit(3, false), 1), Turned::no);
  EXPECT_EQ(writes.unsafe(), 4u);
  EXPECT_EQ(writes.ended(commit(4, true), 1), Turned::safe);
  EXPECT_EQ(writes.unsafe(), 0u);
}

// Answers out of order: a finished commit says nothing of a later one, and
// one already carried by a finished commit is safe when it is told of.
TEST(Majority, OnlyALaterCommitMakesOneSafe) {
  NotYetSafe writes;
  writes.ended(commit(5, false), 1);
  EXPECT_EQ(writes.ended(commit(4, true), 1), Turned::no);
  EXPECT_EQ(writes.unsafe(), 1u);
  EXPECT_EQ(writes.ended(commit(7, true), 1), Turned::safe);
  EXPECT_EQ(writes.ended(commit(6, false), 1), Turned::no);
  EXPECT_EQ(writes.unsafe(), 0u);
}

// A commit that failed, or may yet land, is not one that is kept.
TEST(Majority, ACommitThatDoesNotStandChangesNothing) {
  NotYetSafe writes;
  writes.ended(commit(1, false), 1);
  dagda::RegisterEvidence failed;
  EXPECT_FALSE(stands(failed.mutation));
  EXPECT_EQ(writes.ended(failed, 1), Turned::no);
  EXPECT_EQ(writes.unsafe(), 1u);
}

}  // namespace
}  // namespace lir::broker
