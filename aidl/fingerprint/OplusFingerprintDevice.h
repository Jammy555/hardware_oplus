/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <hardware/fingerprint.h>

#include <cstddef>
#include <cstdint>

namespace aidl::android::hardware::biometrics::fingerprint {

// Extended Goodix G3 HAL device layout recovered from
// odm/lib64/hw/fingerprint.goodix_G3.default.so (0x188-byte allocation).
struct oplus_fingerprint_device_t {
    fingerprint_device_t base;  // 0x00..0xf0 (common.close @ 0x70 .. authenticate @ 0xc8 + reserved[4])
    void* reserved_ext[7];      // 0xf0..0x128
    int (*getEnrollmentTotalTimes)(struct oplus_fingerprint_device_t* dev);  // 0x128
    int (*authenticateAsType)(struct oplus_fingerprint_device_t* dev, uint64_t operationId,
                              uint32_t gid, uint32_t type);               // 0x130
    int (*setScreenState)(struct oplus_fingerprint_device_t* dev, uint32_t state);  // 0x138
    int (*touchDown)(struct oplus_fingerprint_device_t* dev);                       // 0x140
    int (*touchUp)(struct oplus_fingerprint_device_t* dev);                         // 0x148
    int (*sendFingerprintCmd)(struct oplus_fingerprint_device_t* dev, int32_t cmdId,
                              int8_t* result, uint32_t resultLen);                  // 0x150
    void* tail_pad[6];                                                              // 0x158..0x188
};

#if defined(__LP64__)
static_assert(sizeof(fingerprint_device_t) == 0xf0, "Unexpected fingerprint_device_t size");
static_assert(sizeof(oplus_fingerprint_device_t) == 0x188,
              "Unexpected oplus_fingerprint_device_t size");
static_assert(offsetof(oplus_fingerprint_device_t, base.common.close) == 0x70);
static_assert(offsetof(oplus_fingerprint_device_t, base.notify) == 0x78);
static_assert(offsetof(oplus_fingerprint_device_t, base.set_notify) == 0x80);
static_assert(offsetof(oplus_fingerprint_device_t, base.pre_enroll) == 0x88);
static_assert(offsetof(oplus_fingerprint_device_t, base.enroll) == 0x90);
static_assert(offsetof(oplus_fingerprint_device_t, base.post_enroll) == 0x98);
static_assert(offsetof(oplus_fingerprint_device_t, base.get_authenticator_id) == 0xa0);
static_assert(offsetof(oplus_fingerprint_device_t, base.cancel) == 0xa8);
static_assert(offsetof(oplus_fingerprint_device_t, base.enumerate) == 0xb0);
static_assert(offsetof(oplus_fingerprint_device_t, base.remove) == 0xb8);
static_assert(offsetof(oplus_fingerprint_device_t, base.set_active_group) == 0xc0);
static_assert(offsetof(oplus_fingerprint_device_t, base.authenticate) == 0xc8);
static_assert(offsetof(oplus_fingerprint_device_t, getEnrollmentTotalTimes) == 0x128);
static_assert(offsetof(oplus_fingerprint_device_t, setScreenState) == 0x138);
static_assert(offsetof(oplus_fingerprint_device_t, touchDown) == 0x140);
static_assert(offsetof(oplus_fingerprint_device_t, touchUp) == 0x148);
static_assert(offsetof(oplus_fingerprint_device_t, sendFingerprintCmd) == 0x150);
#endif

// OPlus Goodix G3 batch-enumeration callback message (msg.type == 11 / 0xb),
// verified from libgf_hal_G3.so (notifyEnumerate @ 0x38fc0) and
// vendor.oplus.hardware.biometrics.fingerprint@2.1-service (notify @ 0x2a2e4).
constexpr int kOplusFingerprintMsgEnumerated = 11;

struct oplus_fingerprint_enumerated_msg_t {
    int32_t type;                        // 0x00 (= 11)
    uint32_t reserved0;                  // 0x04 (8-byte union alignment)
    fingerprint_finger_id_t fingers[5];  // 0x08..0x2f
    uint32_t total_count;                // 0x30 (0..5)
    uint32_t gid;                        // 0x34
};

static_assert(offsetof(oplus_fingerprint_enumerated_msg_t, fingers) == 0x08);
static_assert(offsetof(oplus_fingerprint_enumerated_msg_t, total_count) == 0x30);
static_assert(offsetof(oplus_fingerprint_enumerated_msg_t, gid) == 0x34);
static_assert(sizeof(oplus_fingerprint_enumerated_msg_t) <= sizeof(fingerprint_msg_t));

}  // namespace aidl::android::hardware::biometrics::fingerprint
