#pragma once

// The error correction of QR codes: Reed-Solomon codes over GF(256), made
// with the polynomial 0x11D.

#include <cstdint>
#include <span>
#include <vector>

namespace DekiQr::ReedSolomon
{

/// The `count` codewords that go after `data`.
std::vector<uint8_t> Check(std::span<const uint8_t> data, int count);

/// Puts `block` (data, then `check` codewords of error correction) right in
/// place. False when more of it is wrong than that can tell.
bool Repair(std::span<uint8_t> block, int check);

}  // namespace DekiQr::ReedSolomon
