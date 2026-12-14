// SPDX-License-Identifier: MPL-2.0
// IOViewPro — POSIX baud-rate decimal -> termios Bxxx mapping (POSIX only).
#pragma once

#include <termios.h>

namespace ioview {

/// Map a decimal baud rate to the termios speed constant.
/// Unknown rates fall back to B115200, matching the historical behavior.
speed_t serialBaudCode(int baud);

} // namespace ioview
