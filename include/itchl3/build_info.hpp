#pragma once

namespace itchl3 {

struct BuildInfo {
  const char* commit;  // "unknown" outside a git checkout
  bool clean;          // no change to tracked or untracked files when built
  bool frozen;         // the commit contains the tag protocol-freeze
};

// Written at every build by cmake/BuildInfo.cmake.
extern const BuildInfo kBuildInfo;

}  // namespace itchl3
