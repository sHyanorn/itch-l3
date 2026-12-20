#include "itchl3/gzip_reader.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <filesystem>
#endif

namespace itchl3 {

struct GzipReader::Stream {
  z_stream z{};
};

namespace {

// Paths are UTF-8. Windows' fopen reads them in the ANSI code page, which cannot hold every name,
// so there the file is opened by the path's UTF-16 form (D046).
std::FILE* open_for_reading(const std::string& path) {
#ifdef _WIN32
  return ::_wfopen(std::filesystem::path(std::u8string(path.begin(), path.end())).c_str(), L"rb");
#else
  return std::fopen(path.c_str(), "rb");
#endif
}

}  // namespace

GzipReader::GzipReader(const std::string& path)
    : file_(open_for_reading(path)), stream_(std::make_unique<Stream>()), input_(kInputBlock) {
  if (file_ == nullptr) {
    throw std::runtime_error("cannot open " + path + ": " + std::strerror(errno));
  }
  // 16 + MAX_WBITS: expect a gzip header and check the gzip trailer.
  if (inflateInit2(&stream_->z, 16 + MAX_WBITS) != Z_OK) {
    std::fclose(file_);
    throw std::runtime_error("inflateInit2 failed");
  }
  // The first two bytes tell gzip from plain; they stay in input_ to be read first either way.
  const std::size_t n = std::fread(input_.data(), 1, 2, file_);
  compressed_bytes_ = n;
  if (std::ferror(file_)) pending_error_ = "read error on the input";
  gzip_ = n == 2 && input_[0] == 0x1f && input_[1] == 0x8b;
  if (gzip_) {
    stream_->z.next_in = input_.data();
    stream_->z.avail_in = static_cast<uInt>(n);
  } else {
    head_ = n;
  }
}

GzipReader::~GzipReader() {
  inflateEnd(&stream_->z);
  std::fclose(file_);
}

std::size_t GzipReader::read(std::uint8_t* out, std::size_t cap) {
  if (!pending_error_.empty()) throw GzipError(pending_error_);
  if (compressed_bytes_ == 0) throw GzipError("the input is empty");
  if (!gzip_) return read_plain(out, cap);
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

void GzipReader::expect_gzip() const {
  if (gzip_) return;
  if (head_ == 0) throw GzipError("the input is empty");
  std::string first;
  for (std::size_t i = 0; i < head_; ++i) {
    std::array<char, 4> hex{};
    std::snprintf(hex.data(), hex.size(), i == 0 ? "%02x" : " %02x", input_[i]);
    first += hex.data();
  }
  throw GzipError("the input is not gzip: it starts with " + first + ", not 1f 8b");
}

std::size_t GzipReader::read_plain(std::uint8_t* out, std::size_t cap) {
  std::size_t n = std::min(cap, head_);
  std::memcpy(out, input_.data(), n);
  std::memmove(input_.data(), input_.data() + n, head_ - n);
  head_ -= n;
  while (n < cap && !eof_) {
    const std::size_t got = std::fread(out + n, 1, cap - n, file_);
    compressed_bytes_ += got;
    n += got;
    if (n < cap) {
      eof_ = true;
      if (std::ferror(file_)) {
        // As for gzip input: the bytes before the error first, the error at the next call.
        if (n == 0) throw GzipError("read error on the input");
        pending_error_ = "read error on the input";
      }
    }
  }
  return n;
}

void GzipReader::fill() {
  z_stream& z = stream_->z;
  while (z.avail_out > 0) {
    if (z.avail_in == 0 && !eof_) {
      const std::size_t n = std::fread(input_.data(), 1, input_.size(), file_);
      if (n < input_.size()) {
        if (std::ferror(file_)) throw GzipError("read error on the compressed input");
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
