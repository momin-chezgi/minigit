#include "src/repository/detail/sha256.hpp"

#include <openssl/evp.h>

#include <memory>
#include <stdexcept>

namespace minigit::repository_detail {
namespace {
struct EvpContextDeleter {
    void operator()(EVP_MD_CTX* context) const noexcept {
        EVP_MD_CTX_free(context);
    }
};
}

std::string sha256_hex(std::string_view bytes) {
    std::unique_ptr<EVP_MD_CTX, EvpContextDeleter> context(EVP_MD_CTX_new());
    if (!context)
        throw std::runtime_error("unable to allocate SHA-256 context");
    if (EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1 ||
        (!bytes.empty() &&
         EVP_DigestUpdate(context.get(), bytes.data(), bytes.size()) != 1))
        throw std::runtime_error("unable to compute SHA-256");

    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_size = 0;
    if (EVP_DigestFinal_ex(context.get(), digest, &digest_size) != 1)
        throw std::runtime_error("unable to compute SHA-256");

    static constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(digest_size * 2);
    for (unsigned int index = 0; index < digest_size; ++index) {
        result.push_back(digits[digest[index] >> 4]);
        result.push_back(digits[digest[index] & 0x0f]);
    }
    return result;
}

} // namespace minigit::repository_detail
