// SPDX-License-Identifier: MPL-2.0
// IOViewPro — POSIX baud-rate constant mapping.
#include "io/SerialBaud.h"

#include <termios.h>

namespace ioview {

speed_t serialBaudCode(int baud)
{
#ifdef B4000000
    switch (baud) {
    case 50:
        return B50;
    case 110:
        return B110;
    case 134:
        return B134;
    case 150:
        return B150;
    case 200:
        return B200;
    case 300:
        return B300;
    case 600:
        return B600;
    case 1200:
        return B1200;
    case 1800:
        return B1800;
    case 2400:
        return B2400;
    case 4800:
        return B4800;
    case 9600:
        return B9600;
    case 19200:
        return B19200;
    case 38400:
        return B38400;
    case 57600:
        return B57600;
    case 115200:
        return B115200;
    case 230400:
        return B230400;
    case 460800:
        return B460800;
    case 500000:
        return B500000;
    case 576000:
        return B576000;
    case 921600:
        return B921600;
#ifdef B1000000
    case 1000000:
        return B1000000;
#endif
    default:
        return B115200;
    }
#else
    (void)baud;
    return B115200;
#endif
}

} // namespace ioview

