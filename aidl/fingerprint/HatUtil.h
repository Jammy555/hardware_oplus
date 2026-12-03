/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <aidl/android/hardware/keymaster/HardwareAuthToken.h>
#include <aidl/android/hardware/keymaster/HardwareAuthenticatorType.h>
#include <endian.h>
#include <hardware/hw_auth_token.h>

#include <algorithm>
#include <cstring>

namespace aidl::android::hardware::biometrics::fingerprint {

inline hw_auth_token_t toLegacyHat(const ::aidl::android::hardware::keymaster::HardwareAuthToken& hat) {
    hw_auth_token_t legacy = {};
    legacy.version = HW_AUTH_TOKEN_VERSION;
    legacy.challenge = static_cast<uint64_t>(hat.challenge);
    legacy.user_id = static_cast<uint64_t>(hat.userId);
    legacy.authenticator_id = static_cast<uint64_t>(hat.authenticatorId);
    legacy.authenticator_type = htobe32(static_cast<uint32_t>(hat.authenticatorType));
    legacy.timestamp = htobe64(static_cast<uint64_t>(hat.timestamp.milliSeconds));
    const size_t macLen = std::min(hat.mac.size(), sizeof(legacy.hmac));
    if (macLen > 0) {
        std::memcpy(legacy.hmac, hat.mac.data(), macLen);
    }
    return legacy;
}

inline ::aidl::android::hardware::keymaster::HardwareAuthToken toAidlHat(
        const hw_auth_token_t& legacy) {
    ::aidl::android::hardware::keymaster::HardwareAuthToken hat;
    hat.challenge = static_cast<int64_t>(legacy.challenge);
    hat.userId = static_cast<int64_t>(legacy.user_id);
    hat.authenticatorId = static_cast<int64_t>(legacy.authenticator_id);
    hat.authenticatorType =
            static_cast<::aidl::android::hardware::keymaster::HardwareAuthenticatorType>(
                    be32toh(legacy.authenticator_type));
    hat.timestamp.milliSeconds = static_cast<int64_t>(be64toh(legacy.timestamp));
    hat.mac.assign(legacy.hmac, legacy.hmac + sizeof(legacy.hmac));
    return hat;
}

}  // namespace aidl::android::hardware::biometrics::fingerprint
