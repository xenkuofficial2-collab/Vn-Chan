#pragma once

#include "nyan/common/file_source.hpp"

namespace nyan::yuris {

// A conservative folder probe for the YU-RIS runtime integration.
// This only identifies a structurally plausible YPF package; it does not
// claim that Nyanroid can execute the game's scripts yet.
bool isGameFolderCandidate(const GameFolder& folder);

}  // namespace nyan::yuris
