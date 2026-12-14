// SPDX-License-Identifier: MPL-2.0
// IOViewPro — binary capture container (".iovcap") + text export formatting.
//
// File layout (all integers little-endian):
//   magic "IOVCAP" (6 bytes) | u32 format version (= 1)
//   records until EOF:
//     i64  timestamp epoch milliseconds
//     u8   direction (0 = Rx, 1 = Tx)
//     u32  source length, then UTF-8 source bytes
//     u32  payload length, then raw payload bytes
// The container is deliberately boring: append-only records, no index, so a
// truncated tail (crash mid-write) costs at most the last record.
#pragma once

#include "core/TrafficEntry.h"

#include <QVector>

namespace ioview {

/// Write entries as a binary capture file. False + *error on I/O failure.
bool writeCaptureFile(const QString &path, const QVector<TrafficEntry> &entries, QString *error = nullptr);
/// Read a binary capture file. Strict: bad magic/version or a truncated
/// record fails the whole read (no partial silent data).
bool readCaptureFile(const QString &path, QVector<TrafficEntry> *out, QString *error = nullptr);

/// CSV rendering shared by Session export and capture-file export
/// (columns: timestamp,direction,source,hex,text).
QString captureToCsv(const QVector<TrafficEntry> &entries);
/// TSV rendering (header comment lines + timestamp/dir/source/hex rows).
QString captureToTsv(const QVector<TrafficEntry> &entries);

} // namespace ioview
