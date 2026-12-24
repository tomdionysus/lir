//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <string>

#include "dannan/http/fields.h"

namespace lir::admin {

// The entity tag of what stands at `version`, as If-Match gives it back.
inline std::string etag_of(const std::string& version) { return "\"" + version + "\""; }

inline dannan::http::Headers with_etag(const std::string& version) {
  dannan::http::Headers out;
  out.set("ETag", etag_of(version));
  return out;
}

}  // namespace lir::admin
