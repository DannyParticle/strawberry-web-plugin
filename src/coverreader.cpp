#include "coverreader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <taglib/attachedpictureframe.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4coverart.h>
#include <taglib/mp4file.h>
#include <taglib/mp4item.h>
#include <taglib/mp4tag.h>
#include <taglib/mpegfile.h>
#include <taglib/aifffile.h>
#include <taglib/wavfile.h>
#include <taglib/tag.h>
#include <taglib/tbytevector.h>
#include <taglib/tfile.h>
#include <taglib/tfilestream.h>
#include <taglib/xiphcomment.h>

namespace {

QByteArray GuessMime(const QByteArray &bytes) {

  if (bytes.size() >= 3 && static_cast<unsigned char>(bytes.at(0)) == 0xFF &&
      static_cast<unsigned char>(bytes.at(1)) == 0xD8) {
    return QByteArrayLiteral("image/jpeg");
  }
  if (bytes.size() >= 8 && bytes.startsWith(QByteArray::fromHex("89504e47"))) {
    return QByteArrayLiteral("image/png");
  }
  if (bytes.startsWith("GIF8")) {
    return QByteArrayLiteral("image/gif");
  }
  if (bytes.size() >= 12 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP") {
    return QByteArrayLiteral("image/webp");
  }
  return QByteArrayLiteral("image/jpeg");

}

QByteArray FromTagLib(const TagLib::String &string) {
  return QByteArray::fromStdString(string.to8Bit(true));
}

CoverData FromByteVector(const TagLib::ByteVector &data, const QByteArray &mime_hint) {

  if (data.isEmpty()) {
    return CoverData();
  }

  CoverData cover;
  cover.bytes = QByteArray(data.data(), static_cast<int>(data.size()));
  cover.mime = mime_hint.isEmpty() ? GuessMime(cover.bytes) : mime_hint;
  return cover;

}

CoverData ReadSidecar(const QString &file_path) {

  const QFileInfo info(file_path);
  QDir directory = info.absoluteDir();
  if (!directory.exists()) {
    return CoverData();
  }

  QStringList stems = {QStringLiteral("cover"), QStringLiteral("folder"), QStringLiteral("front"),
                       QStringLiteral("albumart"), QStringLiteral("albumartsmall")};
  stems.append(info.completeBaseName());

  const QStringList extensions = {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
                                  QStringLiteral("webp")};

  for (const QString &stem : stems) {
    for (const QString &extension : extensions) {
      const QFileInfo candidate(directory.filePath(stem + QStringLiteral(".") + extension));
      if (!candidate.exists() || !candidate.isFile()) {
        continue;
      }
      QFile file(candidate.absoluteFilePath());
      if (!file.open(QIODevice::ReadOnly)) {
        continue;
      }
      CoverData cover;
      cover.bytes = file.readAll();
      file.close();
      if (!cover.bytes.isEmpty()) {
        cover.mime = GuessMime(cover.bytes);
        return cover;
      }
    }
  }

  return CoverData();

}

}  // namespace

namespace CoverReader {

CoverData Read(const QString &file_path) {

  if (file_path.isEmpty()) {
    return CoverData();
  }

  const QFileInfo info(file_path);
  if (!info.exists() || !info.isFile()) {
    return CoverData();
  }

  TagLib::FileStream stream(TagLib::FileName(file_path.toStdWString().c_str()), true);
  if (!stream.isOpen()) {
    return ReadSidecar(file_path);
  }

  TagLib::FileRef reference(&stream, true, TagLib::AudioProperties::Fast);
  if (reference.isNull() || !reference.file()) {
    return ReadSidecar(file_path);
  }

  // NOTE: FileRef::tag() returns a TagUnion wrapper in TagLib 2.x, so it cannot
  // be dynamic_cast to ID3v2::Tag / MP4::Tag. Always go through the concrete
  // File subclass instead.
  TagLib::File *file = reference.file();

  // 1) ID3v2 (MP3, WAV, AIFF, ...)
  TagLib::ID3v2::Tag *id3 = nullptr;
  if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file)) {
    id3 = mpeg->ID3v2Tag();
  }
  else if (auto *wav = dynamic_cast<TagLib::RIFF::WAV::File *>(file)) {
    id3 = wav->ID3v2Tag();
  }
  else if (auto *aiff = dynamic_cast<TagLib::RIFF::AIFF::File *>(file)) {
    // AIFF exposes its ID3v2 tag directly through tag().
    id3 = aiff->tag();
  }

  if (id3) {
    const TagLib::ID3v2::FrameList frames = id3->frameList(TagLib::ByteVector("APIC"));
    TagLib::ID3v2::AttachedPictureFrame *best = nullptr;
    for (TagLib::ID3v2::Frame *frame : frames) {
      auto *picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame);
      if (!picture) {
        continue;
      }
      if (picture->type() == TagLib::ID3v2::AttachedPictureFrame::FrontCover) {
        best = picture;
        break;
      }
      if (!best) {
        best = picture;
      }
    }
    if (best) {
      CoverData cover = FromByteVector(best->picture(), FromTagLib(best->mimeType()).toLower());
      if (cover.ok()) {
        return cover;
      }
    }
  }

  // 2) FLAC picture blocks
  if (auto *flac = dynamic_cast<TagLib::FLAC::File *>(file)) {
    const TagLib::List<TagLib::FLAC::Picture *> pictures = flac->pictureList();
    TagLib::FLAC::Picture *fallback = nullptr;
    for (TagLib::FLAC::Picture *picture : pictures) {
      if (!picture) {
        continue;
      }
      if (picture->type() == TagLib::FLAC::Picture::FrontCover) {
        CoverData cover = FromByteVector(picture->data(), FromTagLib(picture->mimeType()).toLower());
        if (cover.ok()) {
          return cover;
        }
      }
      if (!fallback) {
        fallback = picture;
      }
    }
    if (fallback) {
      CoverData cover = FromByteVector(fallback->data(), FromTagLib(fallback->mimeType()).toLower());
      if (cover.ok()) {
        return cover;
      }
    }
  }

  // 3) Ogg / Opus / Vorbis (Xiph comment)
  if (auto *xiph = dynamic_cast<TagLib::Ogg::XiphComment *>(file->tag())) {
    const TagLib::List<TagLib::FLAC::Picture *> pictures = xiph->pictureList();
    TagLib::FLAC::Picture *fallback = nullptr;
    for (TagLib::FLAC::Picture *picture : pictures) {
      if (!picture) {
        continue;
      }
      if (picture->type() == TagLib::FLAC::Picture::FrontCover) {
        CoverData cover = FromByteVector(picture->data(), FromTagLib(picture->mimeType()).toLower());
        if (cover.ok()) {
          return cover;
        }
      }
      if (!fallback) {
        fallback = picture;
      }
    }
    if (fallback) {
      CoverData cover = FromByteVector(fallback->data(), FromTagLib(fallback->mimeType()).toLower());
      if (cover.ok()) {
        return cover;
      }
    }
  }

  // 4) MP4 / M4A covr atom
  if (auto *mp4 = dynamic_cast<TagLib::MP4::File *>(file)) {
    TagLib::MP4::Tag *mp4_tag = mp4->tag();
    if (mp4_tag && mp4_tag->contains("covr")) {
      const TagLib::MP4::CoverArtList covers = mp4_tag->item("covr").toCoverArtList();
      if (!covers.isEmpty()) {
        const TagLib::MP4::CoverArt &art = covers.front();
        QByteArray mime;
        switch (art.format()) {
          case TagLib::MP4::CoverArt::PNG: mime = QByteArrayLiteral("image/png"); break;
          case TagLib::MP4::CoverArt::GIF: mime = QByteArrayLiteral("image/gif"); break;
          case TagLib::MP4::CoverArt::BMP: mime = QByteArrayLiteral("image/bmp"); break;
          default: mime = QByteArrayLiteral("image/jpeg"); break;
        }
        CoverData cover = FromByteVector(art.data(), mime);
        if (cover.ok()) {
          return cover;
        }
      }
    }
  }

  return ReadSidecar(file_path);

}

}  // namespace CoverReader
