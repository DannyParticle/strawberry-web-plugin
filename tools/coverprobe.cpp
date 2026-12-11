// Dev tool: verify embedded artwork extraction on a real file, with TagLib diagnostics.
#include <QCoreApplication>
#include <QFile>
#include <QString>
#include <QTextStream>

#include <typeinfo>

#include <taglib/attachedpictureframe.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>
#include <taglib/tag.h>
#include <taglib/tbytevector.h>
#include <taglib/tfile.h>
#include <taglib/tfilestream.h>

#include "coverreader.h"

int main(int argc, char **argv) {

  QCoreApplication app(argc, argv);
  const QStringList arguments = QCoreApplication::arguments();
  QTextStream out(stdout);

  if (arguments.size() < 2) {
    out << "usage: coverprobe <media file>\n";
    return 2;
  }

  const QString path = arguments.at(1);

  {
    QFile raw(path);
    if (raw.open(QIODevice::ReadOnly)) {
      out << "header   : " << raw.read(10).toHex(' ') << "\n";
      raw.close();
    }
  }

  {
    TagLib::FileStream stream(TagLib::FileName(path.toStdWString().c_str()), true);
    out << "stream   : " << (stream.isOpen() ? "open" : "closed") << "\n";

    TagLib::FileRef reference(&stream, true, TagLib::AudioProperties::Fast);
    out << "file kind: " << (dynamic_cast<TagLib::MPEG::File *>(reference.file()) ? "MPEG" : "other") << "\n";

    if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(reference.file())) {
      out << "has id3v2: " << (mpeg->hasID3v2Tag() ? "yes" : "no") << "\n";
      out << "has ape  : " << (mpeg->hasAPETag() ? "yes" : "no") << "\n";
      out << "has id3v1: " << (mpeg->hasID3v1Tag() ? "yes" : "no") << "\n";
      if (TagLib::ID3v2::Tag *id3 = mpeg->ID3v2Tag()) {
        const TagLib::ID3v2::FrameList frames = id3->frameList(TagLib::ByteVector("APIC"));
        out << "apic     : " << frames.size() << "\n";
        for (TagLib::ID3v2::Frame *frame : frames) {
          auto *picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame);
          out << "  cast   : " << (picture ? "ok" : "FAILED") << "\n";
          if (picture) {
            out << "  bytes  : " << picture->picture().size()
                << " mime=" << QString::fromLatin1(picture->mimeType().toCString(true)) << "\n";
          }
        }
      }
    }

    TagLib::Tag *tag = reference.tag();
    out << "tag type : " << (tag ? QString::fromLatin1(typeid(*tag).name()) : QStringLiteral("null")) << "\n";
  }

  const CoverData cover = CoverReader::Read(path);
  out << "--- CoverReader ---\n";
  out << "ok    : " << (cover.ok() ? "yes" : "no") << "\n";
  out << "bytes : " << cover.bytes.size() << "\n";
  out << "mime  : " << QString::fromUtf8(cover.mime) << "\n";
  out.flush();

  return cover.ok() ? 0 : 1;

}
