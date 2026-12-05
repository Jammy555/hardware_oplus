/*
 * Copyright (C) 2024 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "Alarm.h"

#include <android-base/logging.h>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/rtc.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace aidl::vendor::qti::hardware::alarm {

namespace {
constexpr const char* kRtcDevPath = "/dev/rtc0";
}  // namespace

::android::base::unique_fd Alarm::openRtcDev() const {
    ::android::base::unique_fd fd(TEMP_FAILURE_RETRY(open(kRtcDevPath, O_RDONLY | O_CLOEXEC)));
    if (fd.get() < 0) {
        PLOG(ERROR) << "Failed to open " << kRtcDevPath;
    }
    return fd;
}

::ndk::ScopedAStatus Alarm::setAlarm(int64_t in_time, int32_t* _aidl_return) {
    if (in_time < 0) {
        LOG(ERROR) << "setAlarm: invalid alarm time " << in_time;
        *_aidl_return = -EINVAL;
        return ::ndk::ScopedAStatus::ok();
    }

    ::android::base::unique_fd fd = openRtcDev();
    if (fd.get() < 0) {
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    struct rtc_wkalrm rtcAlarm{};
    const time_t alarmSec = static_cast<time_t>(in_time);
    struct tm tmTime{};
    if (gmtime_r(&alarmSec, &tmTime) == nullptr) {
        LOG(ERROR) << "setAlarm: gmtime_r failed for time " << in_time;
        *_aidl_return = -EINVAL;
        return ::ndk::ScopedAStatus::ok();
    }

    rtcAlarm.time.tm_sec = tmTime.tm_sec;
    rtcAlarm.time.tm_min = tmTime.tm_min;
    rtcAlarm.time.tm_hour = tmTime.tm_hour;
    rtcAlarm.time.tm_mday = tmTime.tm_mday;
    rtcAlarm.time.tm_mon = tmTime.tm_mon;
    rtcAlarm.time.tm_year = tmTime.tm_year;
    rtcAlarm.enabled = 1;

    int rc = TEMP_FAILURE_RETRY(ioctl(fd.get(), RTC_WKALM_SET, &rtcAlarm));
    if (rc < 0) {
        PLOG(ERROR) << "setAlarm: RTC_WKALM_SET failed";
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    LOG(INFO) << "setAlarm: successfully set RTC alarm to " << in_time;
    *_aidl_return = 0;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Alarm::getAlarm(int64_t* _aidl_return) {
    ::android::base::unique_fd fd = openRtcDev();
    if (fd.get() < 0) {
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    struct rtc_wkalrm rtcAlarm{};
    int rc = TEMP_FAILURE_RETRY(ioctl(fd.get(), RTC_WKALM_RD, &rtcAlarm));
    if (rc < 0) {
        PLOG(ERROR) << "getAlarm: RTC_WKALM_RD failed";
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    struct tm tmTime{};
    tmTime.tm_sec = rtcAlarm.time.tm_sec;
    tmTime.tm_min = rtcAlarm.time.tm_min;
    tmTime.tm_hour = rtcAlarm.time.tm_hour;
    tmTime.tm_mday = rtcAlarm.time.tm_mday;
    tmTime.tm_mon = rtcAlarm.time.tm_mon;
    tmTime.tm_year = rtcAlarm.time.tm_year;
    tmTime.tm_isdst = -1;

    const time_t rtcSec = timegm(&tmTime);
    if (rtcSec == static_cast<time_t>(-1)) {
        LOG(ERROR) << "getAlarm: timegm conversion failed";
        *_aidl_return = -EINVAL;
        return ::ndk::ScopedAStatus::ok();
    }

    *_aidl_return = static_cast<int64_t>(rtcSec);
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Alarm::cancelAlarm(int32_t* _aidl_return) {
    ::android::base::unique_fd fd = openRtcDev();
    if (fd.get() < 0) {
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    int rc = TEMP_FAILURE_RETRY(ioctl(fd.get(), RTC_AIE_OFF, 0));
    if (rc < 0) {
        PLOG(ERROR) << "cancelAlarm: RTC_AIE_OFF failed";
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    LOG(INFO) << "cancelAlarm: successfully cleared RTC alarm";
    *_aidl_return = 0;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Alarm::getRtcTime(int64_t* _aidl_return) {
    ::android::base::unique_fd fd = openRtcDev();
    if (fd.get() < 0) {
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    struct rtc_time rtcTime{};
    int rc = TEMP_FAILURE_RETRY(ioctl(fd.get(), RTC_RD_TIME, &rtcTime));
    if (rc < 0) {
        PLOG(ERROR) << "getRtcTime: RTC_RD_TIME failed";
        *_aidl_return = -errno;
        return ::ndk::ScopedAStatus::ok();
    }

    struct tm tmTime{};
    tmTime.tm_sec = rtcTime.tm_sec;
    tmTime.tm_min = rtcTime.tm_min;
    tmTime.tm_hour = rtcTime.tm_hour;
    tmTime.tm_mday = rtcTime.tm_mday;
    tmTime.tm_mon = rtcTime.tm_mon;
    tmTime.tm_year = rtcTime.tm_year;
    tmTime.tm_isdst = -1;

    const time_t rtcSec = timegm(&tmTime);
    if (rtcSec == static_cast<time_t>(-1)) {
        LOG(ERROR) << "getRtcTime: timegm conversion failed";
        *_aidl_return = -EINVAL;
        return ::ndk::ScopedAStatus::ok();
    }

    *_aidl_return = static_cast<int64_t>(rtcSec);
    return ::ndk::ScopedAStatus::ok();
}

}  // namespace aidl::vendor::qti::hardware::alarm

