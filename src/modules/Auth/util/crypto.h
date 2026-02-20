#pragma once
#include <openssl/sha.h>
#include <iomanip>
#include <sstream>
#include <string>
#include <random>

namespace schichtid {

inline std::string sha256_hex(const std::string& s) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(s.data()), s.size(), hash);
    std::ostringstream oss;
    for (int i=0;i<SHA256_DIGEST_LENGTH;i++) {
        oss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    }
    return oss.str();
}

inline std::string random_numeric_code(int digits=6) {
    std::random_device rd;
    std::mt19937 gen(rd());
    int min = 1;
    for (int i=1;i<digits;i++) min *= 10;
    int max = min * 10 - 1;
    std::uniform_int_distribution<int> dis(min, max);
    return std::to_string(dis(gen));
}

inline std::string random_token(size_t n=32) {
    static const char* chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<size_t> dis(0, 61);

    std::string out;
    out.reserve(n);
    for (size_t i=0;i<n;i++) out.push_back(chars[dis(gen)]);
    return out;
}

} // namespace schichtid
