#include "itchl3/gzip_reader.hpp"

#include <zlib.h>

#include <cerrno>
#include <cstring>

namespace itchl3 {

struct GzipReader::Stream {
  z_stream z{};
};

GzipReader::GzipReader(const std::string& path)
    : file_(std::fopen(path.c_str(), "rb")),
      stream_(std::make_unique<Stream>()),
      input_(kInputBlock) {
  if (file_ == nullptr) {
    throw std::runtime_error("cannot open " + path + ": " + std::strerror(errno));
  }
  // 16 + MAX_WBITS: expect a gzip header and check the gzip trailer.
  if (inflateInit2(&stream_->z, 16 + MAX_WBITS) != Z_OK) {
    std::fclose(file_);
    throw std::runtime_error("inflateInit2 failed");
  }
}

GzipReader::~GzipReader() {
  inflateEnd(&stream_->z);
  std::fclose(file_);
}

std::size_t GzipReader::read(std::uint8_t* out, std::size_t cap) {
  if (!pending_error_.empty()) throw GzipError(pending_error_);
  z_stream& z = stream_->z;
  z.next_out = out;
  z.avail_out = static_cast<uInt>(cap);
  try {
    fill();
  } catch (const GzipError& e) {
    // Hand out what was decompressed before the error, so that the frames in it are checked
    // (C1) before the damage is reported; the next call raises the error.
    if (z.avail_out == cap) throw;
    pending_error_ = e.what();
  }
  return cap - z.avail_out;
}

void GzipReader::fill() {
  z_stream& z = stream_->z;
  while (z.avail_out > 0) {
    if (z.avail_in == 0 && !eof_) {
      const std::size_t n = std::fread(input_.data(), 1, input_.size(), file_);
      if (n < input_.size()) {
        if (std::ferror(file_)) throw std::runtime_error("read error on compressed input");
        eof_ = true;
      }
      compressed_bytes_ += n;
      z.next_in = input_.data();
      z.avail_in = static_cast<uInt>(n);
    }
    if (z.avail_in == 0) {
      if (in_member_) throw GzipError("input ends inside a gzip member");
      break;
    }
    if (!in_member_) {
      if (members_ > 0 && inflateReset(&z) != Z_OK) throw GzipError("inflateReset failed");
      in_member_ = true;
    }
    const int rc = inflate(&z, Z_NO_FLUSH);
    if (rc == Z_STREAM_END) {
      in_member_ = false;
      ++members_;
    } else if (rc != Z_OK && !(rc == Z_BUF_ERROR && z.avail_in == 0)) {
      throw GzipError(std::string("gzip member ") + std::to_string(members_ + 1) + ": " +
                      (z.msg != nullptr ? z.msg : "inflate error " + std::to_string(rc)));
    }
  }
}

}  // namespace itchl3
