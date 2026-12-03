/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "android.hardware.biometrics.fingerprint-service.oplus"

#include "Fingerprint.h"

#include <android-base/logging.h>
#include <android/binder_ibinder_platform.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include <string>

using aidl::android::hardware::biometrics::fingerprint::Fingerprint;

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(2);
    ABinderProcess_startThreadPool();

    auto hal = ndk::SharedRefBase::make<Fingerprint>();
    if (!hal->init()) {
        LOG(FATAL) << "Failed to initialize Goodix G3 legacy fingerprint HAL";
        return 1;
    }

    const std::string instance = std::string(Fingerprint::descriptor) + "/default";
    auto binder = hal->asBinder();
    AIBinder_setInheritRt(binder.get(), true);
    const binder_status_t status = AServiceManager_addService(binder.get(), instance.c_str());
    if (status != STATUS_OK) {
        LOG(FATAL) << "Failed to register " << instance << ": status=" << status;
        return 1;
    }

    LOG(INFO) << "Registered " << instance;
    ABinderProcess_joinThreadPool();
    return 0;
}
