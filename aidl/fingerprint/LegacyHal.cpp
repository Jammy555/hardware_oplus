/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "android.hardware.biometrics.fingerprint-service.oplus"

#include "LegacyHal.h"

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <fcntl.h>
#include <oplus/oplus_display_panel.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace aidl::android::hardware::biometrics::fingerprint {

std::mutex LegacyHal::sListenerMutex;
std::weak_ptr<ILegacyHalListener> LegacyHal::sListener;

namespace {

void seedDefaultProperties() {
    std::string fpId;
    if (::android::base::ReadFileToString("/proc/fp_id", &fpId)) {
        fpId = ::android::base::Trim(fpId);
        if (::android::base::GetProperty("persist.vendor.fingerprint.fp_id", "").empty() &&
            !fpId.empty()) {
            ::android::base::SetProperty("persist.vendor.fingerprint.fp_id", fpId);
        }
    }

    if (::android::base::GetProperty("persist.vendor.fingerprint.sensor_type", "").empty()) {
        ::android::base::SetProperty("persist.vendor.fingerprint.sensor_type", "optical");
    }
    if (::android::base::GetProperty("persist.vendor.fingerprint.optical.iconlocation", "")
                .empty()) {
        ::android::base::SetProperty("persist.vendor.fingerprint.optical.iconlocation", "194");
    }
    if (::android::base::GetProperty("persist.vendor.fingerprint.optical.iconsize", "").empty()) {
        ::android::base::SetProperty("persist.vendor.fingerprint.optical.iconsize", "192");
    }
}

const char* resolveHalId() {
    std::string fpId;
    if (::android::base::ReadFileToString("/proc/fp_id", &fpId)) {
        if (fpId.find("G3S") != std::string::npos || fpId.find("G3") != std::string::npos) {
            return "fingerprint.goodix_G3";
        }
        if (fpId.find("G7") != std::string::npos) {
            return "fingerprint.goodix_G7";
        }
        if (fpId.find("G6") != std::string::npos) {
            return "fingerprint.goodix_G6";
        }
        if (fpId.find("G5") != std::string::npos) {
            return "fingerprint.goodix_G5";
        }
    }
    return "fingerprint.goodix_G3";
}

}  // namespace

LegacyHal::~LegacyHal() {
    clearListener(nullptr);
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    if (mDevice != nullptr) {
        if (mDevice->base.common.close != nullptr) {
            mDevice->base.common.close(&mDevice->base.common);
        }
        mDevice = nullptr;
    }
    if (mDisplayFd >= 0) {
        close(mDisplayFd);
        mDisplayFd = -1;
    }
}

bool LegacyHal::init() {
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    if (mDevice != nullptr) {
        return true;
    }

    seedDefaultProperties();
    const std::string sensorType =
            ::android::base::GetProperty("persist.vendor.fingerprint.sensor_type", "optical");
    mIsOptical = (sensorType == "optical");

    openDisplayFdLocked();

    const hw_module_t* hwModule = nullptr;
    const char* moduleId = resolveHalId();
    int rc = hw_get_module(moduleId, &hwModule);
    if (rc != 0 || hwModule == nullptr) {
        LOG(WARNING) << "hw_get_module(" << moduleId << ") failed (" << rc
                     << "), falling back to " << FINGERPRINT_HARDWARE_MODULE_ID;
        rc = hw_get_module(FINGERPRINT_HARDWARE_MODULE_ID, &hwModule);
    }
    if (rc != 0 || hwModule == nullptr) {
        LOG(ERROR) << "Failed to locate fingerprint HAL module: " << rc;
        return false;
    }

    hw_device_t* device = nullptr;
    rc = hwModule->methods->open(hwModule, nullptr, &device);
    if (rc != 0 || device == nullptr) {
        LOG(ERROR) << "Failed to open fingerprint HAL device: " << rc;
        return false;
    }

    mDevice = reinterpret_cast<oplus_fingerprint_device_t*>(device);
    if (mDevice->base.set_notify == nullptr) {
        LOG(ERROR) << "Fingerprint HAL device missing set_notify";
        return false;
    }

    rc = mDevice->base.set_notify(&mDevice->base, &LegacyHal::dispatchMessage);
    if (rc != 0) {
        LOG(ERROR) << "Failed to register notify callback: " << rc;
        return false;
    }

    LOG(INFO) << "Opened legacy HAL module " << moduleId
              << " (api version=0x" << std::hex << mDevice->base.common.version << std::dec << ")";
    return true;
}

bool LegacyHal::isOpen() const {
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    return mDevice != nullptr;
}

bool LegacyHal::openDisplayFdLocked() {
    if (mDisplayFd >= 0) {
        return true;
    }
    mDisplayFd = open("/dev/oplus_display", O_RDWR | O_CLOEXEC);
    if (mDisplayFd < 0) {
        PLOG(WARNING) << "Failed to open /dev/oplus_display";
        return false;
    }
    return true;
}

void LegacyHal::setListener(const std::shared_ptr<ILegacyHalListener>& listener) {
    std::lock_guard<std::mutex> lock(sListenerMutex);
    sListener = listener;
}

void LegacyHal::clearListener(const ILegacyHalListener* listener) {
    std::lock_guard<std::mutex> lock(sListenerMutex);
    if (listener == nullptr) {
        sListener.reset();
        return;
    }
    if (auto current = sListener.lock(); current.get() == listener) {
        sListener.reset();
    }
}

void LegacyHal::dispatchMessage(const fingerprint_msg_t* msg) {
    if (msg == nullptr) {
        return;
    }
    std::shared_ptr<ILegacyHalListener> listener;
    {
        std::lock_guard<std::mutex> lock(sListenerMutex);
        listener = sListener.lock();
    }
    if (listener != nullptr) {
        listener->onHalMessage(*msg);
    }
}

uint64_t LegacyHal::preEnroll() {
    if (mDevice == nullptr || mDevice->base.pre_enroll == nullptr) {
        return 0;
    }
    setDimlayerHbm(true);
    return mDevice->base.pre_enroll(&mDevice->base);
}

int LegacyHal::enroll(const hw_auth_token_t& hat, uint32_t gid, uint32_t timeoutSec) {
    if (mDevice == nullptr || mDevice->base.enroll == nullptr) {
        return -EINVAL;
    }
    return mDevice->base.enroll(&mDevice->base, &hat, gid, timeoutSec);
}

int LegacyHal::postEnroll() {
    setDimlayerHbm(false);
    setFpPress(false);
    if (mDevice == nullptr || mDevice->base.post_enroll == nullptr) {
        return 0;
    }
    return mDevice->base.post_enroll(&mDevice->base);
}

uint64_t LegacyHal::getAuthenticatorId() {
    if (mDevice == nullptr || mDevice->base.get_authenticator_id == nullptr) {
        return 0;
    }
    return mDevice->base.get_authenticator_id(&mDevice->base);
}

int LegacyHal::cancel() {
    setDimlayerHbm(false);
    setFpPress(false);
    if (mDevice == nullptr || mDevice->base.cancel == nullptr) {
        return -EINVAL;
    }
    return mDevice->base.cancel(&mDevice->base);
}

int LegacyHal::enumerate() {
    if (mDevice == nullptr || mDevice->base.enumerate == nullptr) {
        return -EINVAL;
    }
    return mDevice->base.enumerate(&mDevice->base);
}

int LegacyHal::remove(uint32_t gid, uint32_t fid) {
    if (mDevice == nullptr || mDevice->base.remove == nullptr) {
        return -EINVAL;
    }
    return mDevice->base.remove(&mDevice->base, gid, fid);
}

int LegacyHal::setActiveGroup(uint32_t gid, const char* storePath) {
    if (mDevice == nullptr || mDevice->base.set_active_group == nullptr) {
        return -EINVAL;
    }
    return mDevice->base.set_active_group(&mDevice->base, gid, storePath);
}

int LegacyHal::authenticate(uint64_t operationId, uint32_t gid) {
    if (mDevice == nullptr || mDevice->base.authenticate == nullptr) {
        return -EINVAL;
    }
    return mDevice->base.authenticate(&mDevice->base, operationId, gid);
}

bool LegacyHal::setDimlayerHbm(bool enabled) {
    if (!mIsOptical) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    if (!openDisplayFdLocked()) {
        return false;
    }
    unsigned int value = enabled ? 1u : 0u;
    return ioctl(mDisplayFd, PANEL_IOCTL_SET_DIMLAYER_HBM, &value) == 0;
}

bool LegacyHal::setFpPress(bool pressed) {
    if (!mIsOptical) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    if (!openDisplayFdLocked()) {
        return false;
    }
    unsigned int value = pressed ? 1u : 0u;
    return ioctl(mDisplayFd, PANEL_IOCTL_SET_FP_PRESS, &value) == 0;
}

void LegacyHal::touchDown() {
    if (!mIsOptical || mDevice == nullptr || mDevice->touchDown == nullptr) {
        return;
    }
    mDevice->touchDown(mDevice);
}

void LegacyHal::touchUp() {
    if (!mIsOptical || mDevice == nullptr || mDevice->touchUp == nullptr) {
        return;
    }
    mDevice->touchUp(mDevice);
}

}  // namespace aidl::android::hardware::biometrics::fingerprint
