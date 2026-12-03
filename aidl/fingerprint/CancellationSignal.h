/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <aidl/android/hardware/biometrics/common/BnCancellationSignal.h>

#include <cstdint>
#include <memory>

namespace aidl::android::hardware::biometrics::fingerprint {

class Session;

class CancellationSignal : public ::aidl::android::hardware::biometrics::common::BnCancellationSignal {
  public:
    CancellationSignal(std::weak_ptr<Session> session, uint64_t opSeq);
    ~CancellationSignal() override = default;

    ndk::ScopedAStatus cancel() override;

  private:
    std::weak_ptr<Session> mSession;
    uint64_t mOpSeq;
};

}  // namespace aidl::android::hardware::biometrics::fingerprint
