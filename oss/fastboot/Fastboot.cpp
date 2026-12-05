/*
 * Copyright (C) 2020-2022 The Android Open Source Project
 * Copyright (C) 2026 The LineageOS Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "Fastboot.h"

#include <android-base/properties.h>
#include <android-base/strings.h>

using ndk::ScopedAStatus;

namespace aidl::android::hardware::fastboot {

namespace {
constexpr const char kOemGetPropCmd[] = "getprop";
}  // namespace

ScopedAStatus Fastboot::getPartitionType(const std::string& in_partitionName,
                                         FileSystemType* _aidl_return) {
    if (in_partitionName.empty()) {
        return ScopedAStatus::fromExceptionCodeWithMessage(EX_ILLEGAL_ARGUMENT,
                                                           "Invalid partition name");
    }
    *_aidl_return = FileSystemType::RAW;
    return ScopedAStatus::ok();
}

ScopedAStatus Fastboot::doOemCommand(const std::string& in_oemCmd, std::string* _aidl_return) {
    *_aidl_return = "";
    auto args = ::android::base::Split(in_oemCmd, " ");
    if (args.size() < 2) {
        return ScopedAStatus::fromExceptionCodeWithMessage(EX_ILLEGAL_ARGUMENT,
                                                           "Invalid OEM command");
    }

    // args[0] is "oem", args[1] is the subcommand matching fastboot@1.1-impl.custom.
    if (args[1] == kOemGetPropCmd) {
        if (args.size() < 3 || args[2].empty()) {
            return ScopedAStatus::fromExceptionCodeWithMessage(EX_ILLEGAL_ARGUMENT,
                                                               "Property unspecified");
        }
        auto value = ::android::base::GetProperty(args[2], "");
        if (value.empty()) {
            return ScopedAStatus::fromServiceSpecificErrorWithMessage(BnFastboot::FAILURE_UNKNOWN,
                                                                      "Unable to get property");
        }
        *_aidl_return = args[2] + ": " + value;
        return ScopedAStatus::ok();
    }

    return ScopedAStatus::fromExceptionCodeWithMessage(EX_UNSUPPORTED_OPERATION,
                                                       "Unknown OEM command");
}

ScopedAStatus Fastboot::getVariant(std::string* _aidl_return) {
    *_aidl_return = "NA";
    return ScopedAStatus::ok();
}

ScopedAStatus Fastboot::getOffModeChargeState(bool* _aidl_return) {
    *_aidl_return = false;
    return ScopedAStatus::ok();
}

ScopedAStatus Fastboot::getBatteryVoltageFlashingThreshold(int32_t* _aidl_return) {
    *_aidl_return = 0;
    return ScopedAStatus::ok();
}

ScopedAStatus Fastboot::doOemSpecificErase() {
    return ScopedAStatus::fromExceptionCodeWithMessage(EX_UNSUPPORTED_OPERATION,
                                                       "Command not supported");
}

}  // namespace aidl::android::hardware::fastboot
