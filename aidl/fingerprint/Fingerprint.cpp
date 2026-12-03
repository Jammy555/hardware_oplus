/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "android.hardware.biometrics.fingerprint-service.oplus"

#include "Fingerprint.h"

#include <aidl/android/hardware/biometrics/common/CommonProps.h>
#include <aidl/android/hardware/biometrics/common/ComponentInfo.h>
#include <aidl/android/hardware/biometrics/common/SensorStrength.h>
#include <aidl/android/hardware/biometrics/fingerprint/FingerprintSensorType.h>
#include <aidl/android/hardware/biometrics/fingerprint/SensorLocation.h>
#include <aidl/android/hardware/biometrics/fingerprint/SensorShape.h>
#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <android/binder_ibinder_platform.h>
#include <sys/stat.h>
#include <unistd.h>

#include <optional>
#include <string>
#include <utility>

namespace aidl::android::hardware::biometrics::fingerprint {

namespace {

using ::aidl::android::hardware::biometrics::common::ComponentInfo;
using ::aidl::android::hardware::biometrics::common::SensorStrength;

constexpr int32_t kDefaultSensorX = 540;
constexpr int32_t kDefaultSensorY = 2206;
constexpr int32_t kDefaultSensorRadius = 96;

std::optional<std::pair<int32_t, int32_t>> readScreenResolution() {
    std::string value;
    if (!::android::base::ReadFileToString("/sys/class/drm/card0-DSI-1/modes", &value)) {
        return std::nullopt;
    }
    const auto lines = ::android::base::Split(::android::base::Trim(value), "\n");
    if (lines.empty()) {
        return std::nullopt;
    }
    const auto parts = ::android::base::Split(lines.back(), "x");
    if (parts.size() < 2) {
        return std::nullopt;
    }
    int32_t width = 0;
    int32_t height = 0;
    if (!::android::base::ParseInt(parts[0], &width) ||
        !::android::base::ParseInt(parts[1], &height)) {
        return std::nullopt;
    }
    return std::make_pair(width, height);
}

std::string resolveStorePath(int32_t userId) {
    const std::string primary = "/data/vendor_de/" + std::to_string(userId) + "/fpdata";
    if (access(primary.c_str(), R_OK | W_OK | X_OK) == 0) {
        return primary;
    }
    const std::string fallback = "/data/vendor/fingerprint/" + std::to_string(userId);
    mkdir(fallback.c_str(), 0770);
    return fallback;
}

}  // namespace

Fingerprint::Fingerprint() = default;

bool Fingerprint::init() {
    return mHal.init();
}

SensorProps Fingerprint::buildSensorProps() {
    SensorProps props = {};
    props.commonProps.sensorId = 0;
    props.commonProps.sensorStrength = SensorStrength::STRONG;
    props.commonProps.maxEnrollmentsPerUser = 5;

    ComponentInfo hwInfo;
    hwInfo.componentId = "fingerprint";
    hwInfo.hardwareVersion = ::android::base::GetProperty("ro.boot.prjname", "unknown");
    hwInfo.firmwareVersion = ::android::base::GetProperty("persist.vendor.fingerprint.fp_id",
                                                          "G_OPTICAL_G3S");
    hwInfo.serialNumber = ::android::base::GetProperty("oplus.fingerprint.qrcode.value", "");
    hwInfo.softwareVersion =
            ::android::base::GetProperty("oplus.fingerprint.gf.package.version", "");
    props.commonProps.componentInfo = {hwInfo};

    const std::string type =
            ::android::base::GetProperty("persist.vendor.fingerprint.sensor_type", "optical");
    if (type == "back") {
        props.sensorType = FingerprintSensorType::REAR;
    } else if (type == "ultrasonic") {
        props.sensorType = FingerprintSensorType::UNDER_DISPLAY_ULTRASONIC;
    } else if (type == "side") {
        props.sensorType = FingerprintSensorType::POWER_BUTTON;
    } else if (type == "front") {
        props.sensorType = FingerprintSensorType::HOME_BUTTON;
    } else {
        props.sensorType = FingerprintSensorType::UNDER_DISPLAY_OPTICAL;
    }

    const int32_t iconLoc =
            ::android::base::GetIntProperty("persist.vendor.fingerprint.optical.iconlocation", 0);
    const std::string locProp = ::android::base::GetProperty(
            "persist.vendor.fingerprint.optical.sensorlocation",
            ::android::base::GetProperty("persist.vendor.fingerprint.side.sensorlocation", ""));
    const auto screen = readScreenResolution();
    auto makeLocation = [](int32_t x, int32_t y, int32_t radius, std::string display) {
        SensorLocation loc;
        loc.sensorLocationX = x;
        loc.sensorLocationY = y;
        loc.sensorRadius = radius;
        loc.display = std::move(display);
        loc.sensorShape = SensorShape::CIRCLE;
        return loc;
    };

    if (iconLoc > 0 && screen.has_value() &&
        (props.sensorType == FingerprintSensorType::UNDER_DISPLAY_OPTICAL ||
         props.sensorType == FingerprintSensorType::UNDER_DISPLAY_ULTRASONIC)) {
        props.sensorLocations = {
                makeLocation(screen->first / 2, screen->second - iconLoc, kDefaultSensorRadius,
                             "")};
    } else if (!locProp.empty()) {
        for (const auto& entry : ::android::base::Tokenize(locProp, "|")) {
            const auto parts = ::android::base::Tokenize(entry, "::");
            if (parts.size() >= 2) {
                int32_t x = 0;
                int32_t y = 0;
                if (::android::base::ParseInt(parts[0], &x) &&
                    ::android::base::ParseInt(parts[1], &y)) {
                    std::string display;
                    if (parts.size() >= 3 && !parts[2].empty()) {
                        display = "local:" + parts[2];
                    }
                    props.sensorLocations.push_back(
                            makeLocation(x, y, kDefaultSensorRadius, std::move(display)));
                }
            }
        }
    }

    if (props.sensorLocations.empty()) {
        props.sensorLocations = {
                makeLocation(kDefaultSensorX, kDefaultSensorY, kDefaultSensorRadius, "")};
    }

    const int32_t iconSize =
            ::android::base::GetIntProperty("persist.vendor.fingerprint.optical.iconsize", 0);
    if (iconSize > 0) {
        props.sensorLocations[0].sensorRadius = iconSize / 2;
    }

    props.supportsNavigationGestures = false;
    props.supportsDetectInteraction = false;
    // Framework must forward display touch events (onPointerDownWithContext / onUiReady)
    // so Goodix G3 HAL receives PANEL_IOCTL_SET_DIMLAYER_HBM / FP_PRESS / touchDown.
    props.halHandlesDisplayTouches = false;
    props.halControlsIllumination = false;

    return props;
}

ndk::ScopedAStatus Fingerprint::getSensorProps(std::vector<SensorProps>* out) {
    if (out == nullptr) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    out->clear();
    out->push_back(buildSensorProps());
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Fingerprint::createSession(int32_t sensorId, int32_t userId,
                                              const std::shared_ptr<ISessionCallback>& cb,
                                              std::shared_ptr<ISession>* out) {
    if (cb == nullptr || out == nullptr || sensorId != 0) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }

    if (!mHal.isOpen() && !mHal.init()) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
    }

    const std::string storePath = resolveStorePath(userId);
    const int rc = mHal.setActiveGroup(static_cast<uint32_t>(userId), storePath.c_str());
    if (rc != 0) {
        LOG(WARNING) << "setActiveGroup(" << userId << ", " << storePath << ") returned " << rc;
    }

    std::lock_guard<std::mutex> lock(mSessionMutex);
    auto session = ndk::SharedRefBase::make<Session>(&mHal, userId, cb);
    AIBinder_setInheritRt(session->asBinder().get(), true);
    mHal.setListener(session);
    mActiveSession = session;
    *out = session;
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::biometrics::fingerprint
