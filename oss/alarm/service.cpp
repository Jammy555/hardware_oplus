/*
 * Copyright (C) 2024 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "Alarm.h"

#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

using aidl::vendor::qti::hardware::alarm::Alarm;

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(0);

    std::shared_ptr<Alarm> alarm = ndk::SharedRefBase::make<Alarm>();
    const std::string instance = std::string() + Alarm::descriptor + "/default";

    binder_status_t status = AServiceManager_addService(alarm->asBinder().get(), instance.c_str());
    CHECK_EQ(status, STATUS_OK) << "Failed to register AIDL alarm service " << instance;

    LOG(INFO) << "vendor.qti.hardware.alarm-service started and registered as " << instance;
    ABinderProcess_joinThreadPool();

    return EXIT_FAILURE; // Should not be reached
}

