// SPDX-License-Identifier: MPL-2.0
// IOViewPro — headless CLI modes (capture / send / Lua script) without a window.
// Returns the process exit code: 0 ok, 1 runtime failure, 2 usage error.
#pragma once

namespace ioview {

int runHeadless(int argc, char *argv[]);

} // namespace ioview
