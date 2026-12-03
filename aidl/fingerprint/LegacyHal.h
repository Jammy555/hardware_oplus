/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "OplusFingerprintDevice.h"

#include <memory>
#include <mutex>
#include <string>

namespace aidl::android::hardware::biometrics::fingerprint {

class ILegacyHalListener {
  public:
    virtual ~ILegacyHalListener() = default;
    virtual void onHalMessage(const fingerprint_msg_t& msg) = 0;
};

class LegacyHal {
  public:
    LegacyHal() = default;
    ~LegacyHal();

    LegacyHal(const LegacyHal&) = delete;
    LegacyHal& operator=(const LegacyHal&) = delete;

    bool init();
    bool isOpen() const;

    void setListener(const std::shared_ptr<ILegacyHalListener>& listener);
    void clearListener(const ILegacyHalListener* listener);

    uint64_t preEnroll();
    int enroll(const hw_auth_token_t& hat, uint32_t gid, uint32_t timeoutSec);
    int postEnroll();
    uint64_t getAuthenticatorId();
    int cancel();
    int enumerate();
    int remove(uint32_t gid, uint32_t fid);
    int setActiveGroup(uint32_t gid, const char* storePath);
    int authenticate(uint64_t operationId, uint32_t gid);

    bool setDimlayerHbm(bool enabled);
    bool setFpPress(bool pressed);
    void touchDown();
    void touchUp();
    bool isOpticalUdfps() const { return mIsOptical; }

    static void dispatchMessage(const fingerprint_msg_t* msg);

  private:
    bool openDisplayFdLocked();

    mutable std::mutex mDeviceMutex;
    oplus_fingerprint_device_t* mDevice = nullptr;
    int mDisplayFd = -1;
    bool mIsOptical = true;

    static std::mutex sListenerMutex;
    static std::weak_ptr<ILegacyHalListener> sListener;
};

}  // namespace aidl::android::hardware::biometrics::fingerprint
