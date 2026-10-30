#pragma once
// Template for the public repository. Copy this file to include/secrets.h and set real values.
// include/secrets.h is git-ignored and must never be committed.

namespace secrets {

// WPA2 passphrase for the web access point. 8 to 63 characters.
constexpr const char* kApPassphrase = "CHANGE-ME-8+";

// Four-digit login PIN, asked once per access point session (design section 11.1).
constexpr const char* kLoginPin = "0000";

}  // namespace secrets
