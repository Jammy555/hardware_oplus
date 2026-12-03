/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "LegacyHal.h"
#include "Session.h"

#include <aidl/android/hardware/biometrics/fingerprint/BnFingerprint.h>

#include <memory>
#include <mutex>

namespace aidl::android::hardware::biometrics::fingerprint {

class Fingerprint : public BnFingerprint {
  public:
    Fingerprint();
    ~Fingerprint() override = default;

    bool init();

    ndk::ScopedAStatus getSensorProps(std::vector<SensorProps>* out) override;
    ndk::ScopedAStatus createSession(int32_t sensorId, int32_t userId,
                                     const std::shared_ptr<ISessionCallback>& cb,
                                     std::shared_ptr<ISession>* out) override;

  private:
    static SensorProps buildSensorProps();

    LegacyHal mHal;
    std::mutex mSessionMutex;
    std::weak_ptr<Session> mActiveSession;
};

}  // namespace aidl::android::hardware::biometrics::fingerprint
