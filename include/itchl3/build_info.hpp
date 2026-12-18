#pragma once

namespace itchl3 {

struct BuildInfo {
  const char* commit;      // "unknown" outside a git checkout
  bool clean;              // no change to tracked or untracked files when built
  bool frozen;             // the commit contains the tag protocol-freeze
  bool v2_frozen = false;  // the commit contains the tag protocol-v2
  bool v3_frozen = false;  // the commit contains the tag protocol-v3
  bool v4_frozen = false;  // the commit contains the tag protocol-v4
};

// Written at every build by cmake/BuildInfo.cmake.
extern const BuildInfo kBuildInfo;

}  // namespace itchl3
