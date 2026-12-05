/*
 * Copyright (C) 2024 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <aidl/vendor/qti/hardware/alarm/BnAlarm.h>
#include <android-base/unique_fd.h>

namespace aidl::vendor::qti::hardware::alarm {

class Alarm : public BnAlarm {
  public:
    Alarm() = default;
    ~Alarm() override = default;

    ::ndk::ScopedAStatus setAlarm(int64_t in_time, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getAlarm(int64_t* _aidl_return) override;
    ::ndk::ScopedAStatus cancelAlarm(int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getRtcTime(int64_t* _aidl_return) override;

  private:
    ::android::base::unique_fd openRtcDev() const;
};

}  // namespace aidl::vendor::qti::hardware::alarm

