#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>

namespace m3d {
// The packs are built with /fp:fast. Check the IEEE exponent directly
// so invalid data is rejected even when arithmetic assumes finite input.
inline bool finiteFloats(const void* values, size_t count) noexcept {
    const auto* bytes = static_cast<const uint8_t*>(values);
    for (size_t i = 0; i < count; ++i) {
        uint32_t bits{};
        std::memcpy(&bits, bytes + i * sizeof(bits), sizeof(bits));
        if ((bits & 0x7f800000u) == 0x7f800000u)
            return false;
    }
    return true;
}

inline void validateShader(const void* data, size_t length) {
    if (!data || length < 32 || std::memcmp(data, "DXBC", 4))
        throw std::runtime_error("Shader DXBC ausente ou truncado");
    const auto* bytes = static_cast<const uint8_t*>(data);
    auto read = [bytes](size_t offset) {
        uint32_t value;
        std::memcpy(&value, bytes + offset, sizeof(value));
        return value;
    };
    const size_t chunks = read(28);
    if (read(24) != length || !chunks || chunks > (length - 32) / 4)
        throw std::runtime_error("Tamanho inválido do shader DXBC");
    for (size_t index = 0; index < chunks; ++index) {
        const size_t start = read(32 + index * 4);
        if (start < 32 + chunks * 4 || start > length - 8 || read(start + 4) > length - start - 8)
            throw std::runtime_error("Bloco DXBC incompleto");
    }
}
} // namespace m3d
