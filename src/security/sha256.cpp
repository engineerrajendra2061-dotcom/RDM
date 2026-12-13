#include "rdm/security/sha256.hpp"

#include <openssl/evp.h>

#include <array>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace rdm::security {

struct Sha256Hasher::Impl {
    EVP_MD_CTX* ctx{nullptr};
    bool finalized{false};

    Impl() : ctx(EVP_MD_CTX_new()) {
        if (ctx != nullptr) {
            if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
                EVP_MD_CTX_free(ctx);
                ctx = nullptr;
            }
        }
    }

    ~Impl() {
        if (ctx != nullptr) {
            EVP_MD_CTX_free(ctx);
            ctx = nullptr;
        }
    }
};

Sha256Hasher::Sha256Hasher() : impl_(std::make_unique<Impl>()) {}
Sha256Hasher::~Sha256Hasher() = default;
Sha256Hasher::Sha256Hasher(Sha256Hasher&&) noexcept = default;
Sha256Hasher& Sha256Hasher::operator=(Sha256Hasher&&) noexcept = default;

rdm::core::Result<void> Sha256Hasher::Update(std::span<const std::byte> data) {
    if (!impl_ || impl_->ctx == nullptr) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InternalError,
            "SHA-256 EVP context initialization failed."};
    }
    if (impl_->finalized) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "Cannot update finalized SHA-256 hasher."};
    }
    if (data.empty()) {
        return rdm::core::Result<void>::Ok();
    }
    if (EVP_DigestUpdate(impl_->ctx, data.data(), data.size()) != 1) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InternalError,
            "EVP_DigestUpdate failed."};
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<std::string> Sha256Hasher::FinalizeHex() {
    if (!impl_ || impl_->ctx == nullptr) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InternalError,
            "SHA-256 EVP context initialization failed."};
    }
    if (impl_->finalized) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "SHA-256 hasher already finalized."};
    }

    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned int digest_len = 0;
    if (EVP_DigestFinal_ex(impl_->ctx, digest.data(), &digest_len) != 1) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InternalError,
            "EVP_DigestFinal_ex failed."};
    }
    impl_->finalized = true;

    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < digest_len; ++i) {
        oss << std::setw(2) << static_cast<unsigned int>(digest[i]);
    }
    return oss.str();
}

rdm::core::Result<std::string> Sha256Hasher::HashBytes(std::span<const std::byte> data) {
    Sha256Hasher hasher;
    auto update_res = hasher.Update(data);
    if (!update_res) {
        return update_res.GetError();
    }
    return hasher.FinalizeHex();
}

rdm::core::Result<std::string> Sha256Hasher::HashFile(const std::filesystem::path& file_path) {
    std::ifstream file(file_path, std::ios::binary);
    if (!file.is_open()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Unable to open file for SHA-256 verification: " + file_path.string()};
    }

    Sha256Hasher hasher;
    std::array<std::byte, 65536> buffer{};
    while (file) {
        file.read(reinterpret_cast<char*>(buffer.data()),
                  static_cast<std::streamsize>(buffer.size()));
        const std::streamsize count = file.gcount();
        if (count > 0) {
            auto update_res = hasher.Update(
                std::span<const std::byte>(buffer.data(), static_cast<std::size_t>(count)));
            if (!update_res) {
                return update_res.GetError();
            }
        }
    }
    if (file.bad()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Read error while computing SHA-256 for file: " + file_path.string()};
    }

    return hasher.FinalizeHex();
}

}  // namespace rdm::security
