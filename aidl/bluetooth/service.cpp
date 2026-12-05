/*
 * Copyright (C) 2024 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "android.hardware.bluetooth-service.qti"

#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android/binder_ibinder_platform.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <cstring>
#include <fcntl.h>
#include <hidl/HidlSupport.h>
#include <hidl/HidlTransportSupport.h>
#include <hidl/LegacySupport.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "BluetoothHci.h"

// Disassembled from android.hardware.bluetooth@1.0-service-qti:
// IOCTL 0xbfaf queries the Bluetooth chipset compatible string from /dev/btpower
#define BT_CMD_GET_CHIPSET_ID 0xbfaf

using aidl::android::hardware::bluetooth::impl::BluetoothHci;

static void setVendorPropertiesDefault() {
    int fd = open("/dev/btpower", O_RDWR | O_NONBLOCK);
    char soc_buf[128] = {0};
    bool soc_detected = false;

    if (fd >= 0) {
        int ret = ioctl(fd, BT_CMD_GET_CHIPSET_ID, soc_buf);
        close(fd);
        if (ret >= 0) {
            LOG(INFO) << "BT power driver returned SoC string: " << soc_buf;
            if (strstr(soc_buf, "qca6490") || strstr(soc_buf, "qca6390") ||
                strstr(soc_buf, "hastings")) {
                ::android::base::SetProperty("persist.vendor.qcom.bluetooth.soc", "hastings");
                soc_detected = true;
            } else if (strstr(soc_buf, "cherokee")) {
                ::android::base::SetProperty("persist.vendor.qcom.bluetooth.soc", "cherokee");
                soc_detected = true;
            } else if (strstr(soc_buf, "wcn3990")) {
                ::android::base::SetProperty("persist.vendor.qcom.bluetooth.soc", "wcn3990");
                soc_detected = true;
            } else if (strstr(soc_buf, "wcn6750")) {
                ::android::base::SetProperty("persist.vendor.qcom.bluetooth.soc", "wcn6750");
                soc_detected = true;
            } else if (strstr(soc_buf, "moselle")) {
                ::android::base::SetProperty("persist.vendor.qcom.bluetooth.soc", "moselle");
                soc_detected = true;
            }
        } else {
            PLOG(WARNING) << "ioctl(BT_CMD_GET_CHIPSET_ID) on /dev/btpower failed";
        }
    } else {
        PLOG(WARNING) << "Failed to open /dev/btpower";
    }

    // Default fallback for SM8350: Hastings (WCN6856)
    if (!soc_detected && ::android::base::GetProperty("persist.vendor.qcom.bluetooth.soc", "").empty()) {
        LOG(INFO) << "Setting default fallback persist.vendor.qcom.bluetooth.soc = hastings";
        ::android::base::SetProperty("persist.vendor.qcom.bluetooth.soc", "hastings");
    }
}

int main(int, char** argv) {
    ::android::base::InitLogging(argv, ::android::base::LogdLogger());
    LOG(INFO) << "Bluetooth AIDL service starting...";

    // Forensic Step 1: Detect SoC & set persist property (critical for impl-qti.so)
    setVendorPropertiesDefault();

    // Forensic Step 2: Set Real-Time thread priority (SCHED_FIFO 1)
    struct sched_param param = {.sched_priority = 1};
    if (sched_setscheduler(0, SCHED_FIFO, &param) != 0) {
        PLOG(WARNING) << "Unable to set SCHED_FIFO for Bluetooth AIDL service";
    }

    // Forensic Step 3: Configure HwBinder threadpool in background for passthrough ANT+
    ::android::hardware::configureRpcThreadpool(1, false /* callerWillJoin */);

    auto antStatus = ::android::hardware::registerPassthroughServiceImplementation(
            "com.dsi.ant@1.0::IAnt");
    if (antStatus != ::android::OK) {
        LOG(WARNING) << "Unable to register ANT+ 1.0 passthrough service: " << antStatus;
    }

    // Forensic Step 4: Register AIDL BluetoothHci on standard Binder with 4 threads for concurrent ACL/SCO
    ABinderProcess_setThreadPoolMaxThreadCount(4);
    ABinderProcess_startThreadPool();
    auto service = ndk::SharedRefBase::make<BluetoothHci>();
    const std::string instance = std::string(BluetoothHci::descriptor) + "/default";

    auto binder = service->asBinder();
    AIBinder_setInheritRt(binder.get(), true);
    binder_status_t status = AServiceManager_addService(binder.get(), instance.c_str());
    CHECK_EQ(status, STATUS_OK);

    LOG(INFO) << "Bluetooth AIDL service registered successfully on " << instance;

    ABinderProcess_joinThreadPool();
    return -1;
}

