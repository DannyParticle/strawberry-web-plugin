// Reads embedded cover art from a media file using TagLib, with a sidecar
// (cover.jpg / folder.png / <basename>.jpg) fallback.
#pragma once

#include <QByteArray>
#include <QString>

struct CoverData {
  QByteArray bytes;
  QByteArray mime;
  bool ok() const { return !bytes.isEmpty(); }
};

namespace CoverReader {

/// Embedded picture (FLAC / Ogg-Xiph / ID3v2 APIC / MP4 covr), else a sibling
/// image file. Returns an empty CoverData when nothing is found.
CoverData Read(const QString &file_path);

}  // namespace CoverReader
