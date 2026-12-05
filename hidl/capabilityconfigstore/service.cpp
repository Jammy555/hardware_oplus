/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "vendor.qti.hardware.capabilityconfigstore@1.0-service"

#include <android-base/logging.h>
#include <hidl/HidlTransportSupport.h>
#include <hidl/LegacySupport.h>
#include <vendor/qti/hardware/capabilityconfigstore/1.0/ICapabilityConfigStore.h>

using android::hardware::configureRpcThreadpool;
using android::hardware::joinRpcThreadpool;
using android::hardware::registerPassthroughServiceImplementation;
using vendor::qti::hardware::capabilityconfigstore::V1_0::ICapabilityConfigStore;

int main(int /* argc */, char* argv[]) {
    android::base::InitLogging(argv);

    configureRpcThreadpool(10, false /* callerWillJoin */);

    const android::status_t status =
            registerPassthroughServiceImplementation<ICapabilityConfigStore>();
    if (status != android::OK) {
        LOG(ERROR) << "Failed to register ICapabilityConfigStore passthrough service: " << status;
        return 1;
    }

    joinRpcThreadpool();
    return 1;  // Unreachable
}
