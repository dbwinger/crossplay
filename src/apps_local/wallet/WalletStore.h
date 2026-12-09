#pragma once

// The wallet on the SD card, for LEARN and CAMP TO EMPIRE. The format and the
// rules are wallet:: (WalletCore.h); this file only moves bytes and reads the
// clock.

#include <cstddef>
#include <cstdint>

#include "WalletCore.h"

namespace walletstore {

// .json for the card layout named in the design; the content is WalletCore's
// line format.
constexpr const char* kPath = "/.crosspoint/wallet.json";

// True when `out` may be changed and saved: the file was read, or is missing
// (a fresh wallet), or was not a wallet at all, which is renamed to
// kPath + ".bad" so the evidence survives, logged, and replaced by a fresh one.
// False when it could not be read whole (wallet::Read::Damaged, or no bytes);
// then save nothing, or a passing SD error would overwrite his Money with zero.
bool load(wallet::Wallet& out);

// A power cut inside a replace leaves only `<path>.tmp`, which is complete
// (writeAtomic writes it whole before replacing). Puts it back as `path` and
// says so; true if it did. Call before deciding a file is missing.
bool recoverTmp(const char* module, const char* path);

// False, logged, when the write fails or the wallet came from a newer version.
bool save(const wallet::Wallet& w);

// The local day number, or -1 while the clock reads a year before 2026.
int32_t today();

// `<path>.tmp` then a replace, so a power cut leaves the old file or the new
// one and never half of either. Shared with CAMP TO EMPIRE's save.
bool writeAtomic(const char* module, const char* path, const char* data, size_t len);

}  // namespace walletstore
