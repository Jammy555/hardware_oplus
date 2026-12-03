/*
 * Copyright (c) 2018-2021, The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 *       copyright notice, this list of conditions and the following
 *       disclaimer in the documentation and/or other materials provided
 *       with the distribution.
 *     * Neither the name of The Linux Foundation nor the names of its
 *       contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * Changes from Qualcomm Innovation Center, Inc. are provided under the following license:
 * Copyright (c) 2022-2024, Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#define LOG_TAG "vendor.qti.hardware.vibrator.service"

#include <android-base/properties.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/input.h>
#include <log/log.h>
#include <string.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <map>

#include "Vibrator.h"

namespace aidl {
namespace android {
namespace hardware {
namespace vibrator {

#define INVALID_VALUE           -1
#define CUSTOM_DATA_LEN         3
#define NAME_BUF_SIZE           32
#define FF_GAIN_MAX             0x7fff

#define test_bit(bit, array)    ((array)[(bit)/8] & (1<<((bit)%8)))

static const char HAPTICS_DEVICE_NAME[] = "aw-haptic-hv";

static constexpr int32_t ComposeDelayMaxMs = 1000;
static constexpr int32_t ComposeSizeMax = 256;

/* RAM waveforms of the stock aw8697_haptic.bin firmware (24 kHz SRAM, 12 slots) */
enum Wave : uint8_t {
    WAVE_RAMP = 0,            /* Looped constant wave with software gain ramp */
    WAVE_CLICK = 1,           /* Wave 1: 302 B, 12.6 ms @24kHz, 238 Hz */
    WAVE_TICK = 2,            /* Wave 2: 354 B, 14.8 ms @24kHz, 203 Hz */
    WAVE_THUD = 3,            /* Wave 3: 988 B, 41.2 ms @24kHz, 182 Hz */
    WAVE_HEAVY_CLICK = 4,     /* Wave 4: 1726 B, 71.9 ms @24kHz, 104 Hz */
    WAVE_MICRO_TICK = 5,      /* Wave 5: 1 B silent placeholder in stock bin */
    WAVE_TEXTURE_TICK = 6,    /* Wave 6: 403 B, 16.8 ms @24kHz, 179 Hz */
    WAVE_SOFT_TAP = 7,        /* Wave 7: 255 B, 10.6 ms @24kHz, 282 Hz */
    WAVE_POP = 8,             /* Wave 8: 433 B, 18.0 ms @24kHz, 166 Hz */
    WAVE_FAST_RISE = 9,       /* Wave 9: 142 B, 5.9 ms @24kHz, 169 Hz (peak 20/127) */
    WAVE_CRISP_CLICK = 10,    /* Wave 10: 354 B, 14.8 ms @24kHz (matches wave 2) */
    WAVE_RESONANT_PULSE = 11, /* Wave 11: 403 B, 16.8 ms @24kHz (matches wave 6) */
    WAVE_DEEP_PULSE = 12,     /* Wave 12: 550 B, 22.9 ms @24kHz, 87 Hz */
};

static const std::map<uint8_t, int32_t> kWaveLengthMs = {
    {WAVE_CLICK, 13},
    {WAVE_TICK, 15},
    {WAVE_THUD, 41},
    {WAVE_HEAVY_CLICK, 72},
    {WAVE_MICRO_TICK, 1},
    {WAVE_TEXTURE_TICK, 17},
    {WAVE_SOFT_TAP, 11},
    {WAVE_POP, 18},
    {WAVE_FAST_RISE, 6},
    {WAVE_CRISP_CLICK, 15},
    {WAVE_RESONANT_PULSE, 17},
    {WAVE_DEEP_PULSE, 23},
};

/* The second click of a double click follows the first one after this gap */
static constexpr int32_t kDoubleClickGapMs = 70;
/* The LRA can't follow shorter constant vibrations, they play a click instead */
static constexpr int32_t kShortVibrationMs = 80;
static constexpr int32_t kRampStepMs = 5;
/* Keeps the looped constant wave at the drive level of the stock aw8697_haptic_170 one */
static constexpr float kConstantScaleMax = 20.0f / 23.0f;

/* Direct debug test effect IDs for all 12 native SRAM waveforms (ro.debuggable=1 only) */
enum NativeWaveTestEffect : int32_t {
    EFFECT_NATIVE_WAVE_1 = 101,
    EFFECT_NATIVE_WAVE_2 = 102,
    EFFECT_NATIVE_WAVE_3 = 103,
    EFFECT_NATIVE_WAVE_4 = 104,
    EFFECT_NATIVE_WAVE_5 = 105,
    EFFECT_NATIVE_WAVE_6 = 106,
    EFFECT_NATIVE_WAVE_7 = 107,
    EFFECT_NATIVE_WAVE_8 = 108,
    EFFECT_NATIVE_WAVE_9 = 109,
    EFFECT_NATIVE_WAVE_10 = 110,
    EFFECT_NATIVE_WAVE_11 = 111,
    EFFECT_NATIVE_WAVE_12 = 112,
};

static Segment wave(uint8_t w, int32_t delayMs = 0) {
    return {delayMs, w, kWaveLengthMs.at(w), 1.0f, 1.0f};
}

static Segment ramp(int32_t lengthMs, float startScale, float endScale) {
    return {0, WAVE_RAMP, lengthMs, startScale, endScale};
}

static const std::map<Effect, std::vector<Segment>> kEffects = {
    {Effect::CLICK, {wave(WAVE_CLICK)}},
    {Effect::DOUBLE_CLICK, {wave(WAVE_CLICK), wave(WAVE_CLICK, kDoubleClickGapMs)}},
    {Effect::TICK, {wave(WAVE_TICK)}},
    {Effect::THUD, {wave(WAVE_THUD)}},
    {Effect::POP, {wave(WAVE_POP)}},
    {Effect::HEAVY_CLICK, {wave(WAVE_HEAVY_CLICK)}},
    {Effect::TEXTURE_TICK, {wave(WAVE_TEXTURE_TICK)}},
    {Effect::RINGTONE_1, {wave(WAVE_RESONANT_PULSE), wave(WAVE_RESONANT_PULSE, 150), wave(WAVE_RESONANT_PULSE, 150)}},
    {Effect::RINGTONE_2, {wave(WAVE_DEEP_PULSE), wave(WAVE_DEEP_PULSE, 120), wave(WAVE_DEEP_PULSE, 120)}},
    {Effect::RINGTONE_3, {wave(WAVE_THUD), wave(WAVE_THUD, 100), wave(WAVE_CLICK, 100)}},
    {Effect::RINGTONE_4, {wave(WAVE_SOFT_TAP), wave(WAVE_HEAVY_CLICK, 120)}},
    {Effect::RINGTONE_5, {wave(WAVE_CRISP_CLICK), wave(WAVE_CRISP_CLICK, 80), wave(WAVE_CRISP_CLICK, 80)}},
    {Effect::RINGTONE_6, {wave(WAVE_SOFT_TAP), wave(WAVE_TEXTURE_TICK, 50), wave(WAVE_CLICK, 50)}},
    {Effect::RINGTONE_7, {wave(WAVE_RESONANT_PULSE), wave(WAVE_DEEP_PULSE, 200)}},
    {Effect::RINGTONE_8, {wave(WAVE_CLICK), wave(WAVE_CLICK, 100), wave(WAVE_CLICK, 100), wave(WAVE_CLICK, 100)}},
    {Effect::RINGTONE_9, {wave(WAVE_THUD), wave(WAVE_POP, 150)}},
    {Effect::RINGTONE_10, {wave(WAVE_HEAVY_CLICK), wave(WAVE_THUD, 200)}},
    {Effect::RINGTONE_11, {wave(WAVE_POP), wave(WAVE_POP, 100), wave(WAVE_POP, 100)}},
    {Effect::RINGTONE_12, {wave(WAVE_SOFT_TAP), wave(WAVE_SOFT_TAP, 150), wave(WAVE_SOFT_TAP, 150)}},
    {Effect::RINGTONE_13, {wave(WAVE_CRISP_CLICK), wave(WAVE_CLICK, 100)}},
    {Effect::RINGTONE_14, {wave(WAVE_DEEP_PULSE), wave(WAVE_DEEP_PULSE, 250)}},
    {Effect::RINGTONE_15, {wave(WAVE_RESONANT_PULSE), wave(WAVE_RESONANT_PULSE, 80), wave(WAVE_RESONANT_PULSE, 80), wave(WAVE_RESONANT_PULSE, 80)}},

    /* Native SRAM direct test triggers (101..112, gated on ro.debuggable=1) */
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_1), {wave(WAVE_CLICK)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_2), {wave(WAVE_TICK)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_3), {wave(WAVE_THUD)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_4), {wave(WAVE_HEAVY_CLICK)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_5), {wave(WAVE_MICRO_TICK)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_6), {wave(WAVE_TEXTURE_TICK)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_7), {wave(WAVE_SOFT_TAP)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_8), {wave(WAVE_POP)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_9), {wave(WAVE_FAST_RISE)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_10), {wave(WAVE_CRISP_CLICK)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_11), {wave(WAVE_RESONANT_PULSE)}},
    {static_cast<Effect>(EFFECT_NATIVE_WAVE_12), {wave(WAVE_DEEP_PULSE)}},
};

static const std::map<CompositePrimitive, std::vector<Segment>> kPrimitives = {
    {CompositePrimitive::NOOP, {}},
    {CompositePrimitive::CLICK, {wave(WAVE_CLICK)}},
    {CompositePrimitive::THUD, {wave(WAVE_THUD)}},
    {CompositePrimitive::SPIN, {ramp(60, 0.2f, 1.0f), ramp(60, 1.0f, 0.2f)}},
    {CompositePrimitive::QUICK_RISE, {ramp(100, 0.1f, 1.0f)}},
    {CompositePrimitive::SLOW_RISE, {ramp(300, 0.1f, 1.0f)}},
    {CompositePrimitive::QUICK_FALL, {ramp(100, 1.0f, 0.1f)}},
    {CompositePrimitive::LIGHT_TICK, {wave(WAVE_TICK)}},
    {CompositePrimitive::LOW_TICK, {wave(WAVE_TEXTURE_TICK)}},
};

/* Minimum drive scale where AW8697 LRA still produces a clean, soft tactile pulse */
static constexpr float kMinClickScale = 0.18f;

/* Calibrated AW869x LRA resonant frequency and mechanical Q-factor on SM8350 */
static constexpr float kResonantFrequencyHz = 174.0f;
static constexpr float kQFactor = 8.0f;
static constexpr int32_t kPwlePrimitiveDurationMaxMs = 1000;

static float clickScale(float scale) {
    if (!(scale > 0.0f))
        return 0.0f;
    return kMinClickScale + (1.0f - kMinClickScale) * std::min(scale, 1.0f);
}

static float strengthScale(EffectStrength es) {
    switch (es) {
    case EffectStrength::LIGHT:
        return 0.28f;
    case EffectStrength::MEDIUM:
        return 0.62f;
    default:
        return 1.00f;
    }
}

static int32_t segmentsLengthMs(const std::vector<Segment>& segments) {
    int32_t lengthMs = 0;

    for (auto& s : segments)
        lengthMs += s.delayMs + s.lengthMs;

    return lengthMs;
}

InputFFDevice::InputFFDevice()
{
    DIR *dp;
    struct dirent *dir;
    uint8_t ffBitmask[FF_CNT / 8];
    char devicename[PATH_MAX];
    const char *INPUT_DIR = "/dev/input/";
    char name[NAME_BUF_SIZE];
    int fd, ret;

    mVibraFd = INVALID_VALUE;
    mCurrAppId = INVALID_VALUE;

    dp = opendir(INPUT_DIR);
    if (!dp) {
        ALOGE("open %s failed, errno = %d", INPUT_DIR, errno);
        return;
    }

    memset(ffBitmask, 0, sizeof(ffBitmask));
    while ((dir = readdir(dp)) != NULL){
        if (dir->d_name[0] == '.' &&
            (dir->d_name[1] == '\0' ||
             (dir->d_name[1] == '.' && dir->d_name[2] == '\0')))
            continue;

        snprintf(devicename, PATH_MAX, "%s%s", INPUT_DIR, dir->d_name);
        /* Probe O_RDONLY first so non-haptic input devices are never opened writable */
        fd = TEMP_FAILURE_RETRY(open(devicename, O_RDONLY | O_CLOEXEC));
        if (fd < 0) {
            ALOGV("open %s (O_RDONLY) failed, errno = %d", devicename, errno);
            continue;
        }

        memset(name, 0, sizeof(name));
        ret = TEMP_FAILURE_RETRY(ioctl(fd, EVIOCGNAME(sizeof(name)), name));
        if (ret == -1 || strcmp(name, HAPTICS_DEVICE_NAME) != 0) {
            close(fd);
            continue;
        }

        ret = TEMP_FAILURE_RETRY(ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ffBitmask)), ffBitmask));
        if (ret == -1) {
            ALOGE("ioctl EVIOCGBIT failed, errno = %d", errno);
            close(fd);
            continue;
        }

        close(fd);
        if (test_bit(FF_CONSTANT, ffBitmask) &&
            test_bit(FF_PERIODIC, ffBitmask) &&
            test_bit(FF_GAIN, ffBitmask)) {
            int rwfd = TEMP_FAILURE_RETRY(open(devicename, O_RDWR | O_CLOEXEC));
            if (rwfd < 0) {
                ALOGE("open %s (O_RDWR) failed, errno = %d", devicename, errno);
                continue;
            }
            mVibraFd = rwfd;
            ALOGI("Opened haptic FF device %s (%s)", devicename, name);
            break;
        }
    }

    closedir(dp);
}

InputFFDevice::~InputFFDevice() {
    off();
    std::lock_guard<std::mutex> lock(mtx);
    if (mVibraFd != INVALID_VALUE) {
        close(mVibraFd);
        mVibraFd = INVALID_VALUE;
    }
}

bool InputFFDevice::isPresent() {
    return mVibraFd != INVALID_VALUE;
}

static int writeGain(int fd, float scale) {
    struct input_event gain;
    float clamped = (scale >= 0.0f && scale <= 1.0f) ? scale : 0.0f;

    memset(&gain, 0, sizeof(gain));
    gain.type = EV_FF;
    gain.code = FF_GAIN;
    gain.value = static_cast<int32_t>(std::lround(clamped * FF_GAIN_MAX));
    if (TEMP_FAILURE_RETRY(write(fd, (const void*)&gain, sizeof(gain))) == -1) {
        ALOGE("write gain failed, errno = %d", -errno);
        return -errno;
    }

    return 0;
}

int InputFFDevice::play(int16_t wave, int32_t timeoutMs, float scale) {
    struct ff_effect effect;
    struct input_event play;
    int16_t data[CUSTOM_DATA_LEN] = {wave, 0, 0};
    int ret;

    std::lock_guard<std::mutex> lock(mtx);
    /* For QMAA compliance, return OK even if vibrator device doesn't exist */
    if (!isPresent())
        return 0;

    if (mCurrAppId != INVALID_VALUE) {
        ret = TEMP_FAILURE_RETRY(ioctl(mVibraFd, EVIOCRMFF, mCurrAppId));
        if (ret == -1)
            ALOGE("ioctl EVIOCRMFF failed, errno = %d", -errno);
        mCurrAppId = INVALID_VALUE;
    }

    ret = writeGain(mVibraFd, scale);
    if (ret)
        return ret;

    memset(&effect, 0, sizeof(effect));
    if (wave != WAVE_RAMP) {
        effect.type = FF_PERIODIC;
        effect.u.periodic.waveform = FF_CUSTOM;
        effect.u.periodic.magnitude = FF_GAIN_MAX;
        effect.u.periodic.custom_data = data;
        effect.u.periodic.custom_len = sizeof(int16_t) * CUSTOM_DATA_LEN;
    } else {
        effect.type = FF_CONSTANT;
        effect.u.constant.level = FF_GAIN_MAX;
        effect.replay.length = static_cast<uint16_t>(std::clamp(timeoutMs, 0, 0xFFFF));
    }
    effect.id = INVALID_VALUE;

    ret = TEMP_FAILURE_RETRY(ioctl(mVibraFd, EVIOCSFF, &effect));
    if (ret == -1) {
        ALOGE("ioctl EVIOCSFF failed, errno = %d", -errno);
        return ret;
    }
    mCurrAppId = effect.id;

    memset(&play, 0, sizeof(play));
    play.type = EV_FF;
    play.code = mCurrAppId;
    play.value = 1;
    ret = TEMP_FAILURE_RETRY(write(mVibraFd, (const void*)&play, sizeof(play)));
    if (ret == -1) {
        ALOGE("write failed, errno = %d", -errno);
        if (TEMP_FAILURE_RETRY(ioctl(mVibraFd, EVIOCRMFF, mCurrAppId)) == -1)
            ALOGE("ioctl EVIOCRMFF failed, errno = %d", -errno);
        mCurrAppId = INVALID_VALUE;
        return ret;
    }

    return 0;
}

int InputFFDevice::playWave(uint8_t wave, float scale) {
    return play(wave, 0, scale);
}

int InputFFDevice::playConstant(int32_t timeoutMs, float scale) {
    return play(WAVE_RAMP, timeoutMs, scale * kConstantScaleMax);
}

/* Changes the strength of the looped constant wave while it plays */
int InputFFDevice::setGain(float scale) {
    std::lock_guard<std::mutex> lock(mtx);

    if (!isPresent())
        return 0;

    return writeGain(mVibraFd, scale * kConstantScaleMax);
}

int InputFFDevice::off() {
    int ret;

    std::lock_guard<std::mutex> lock(mtx);
    if (mCurrAppId == INVALID_VALUE)
        return 0;

    ret = TEMP_FAILURE_RETRY(ioctl(mVibraFd, EVIOCRMFF, mCurrAppId));
    mCurrAppId = INVALID_VALUE;
    if (ret == -1) {
        ALOGE("ioctl EVIOCRMFF failed, errno = %d", -errno);
        return ret;
    }

    return 0;
}

VibratorOL::VibratorOL()
    : mShutdown(false),
      mHardwareBusy(false),
      mTaskGen(0),
      mConstantActive(false),
      mAmplitude(1.0f) {
    mWorker = std::thread(&VibratorOL::workerLoop, this);
}

VibratorOL::~VibratorOL() {
    {
        std::lock_guard<std::mutex> lk(mWorkerMutex);
        mShutdown = true;
        mTaskGen++;
        mPendingTask = {};
    }
    mWorkerCv.notify_all();
    if (mWorker.joinable())
        mWorker.join();
}

void VibratorOL::workerLoop() {
    using std::chrono::milliseconds;
    using std::chrono::steady_clock;

    std::unique_lock<std::mutex> lk(mWorkerMutex);
    for (;;) {
        mWorkerCv.wait(lk, [this] { return mShutdown || mPendingTask.active; });
        if (mShutdown)
            break;

        WorkerTask task = std::move(mPendingTask);
        mPendingTask = {};
        mHardwareBusy = true;

        bool cancelled = false;
        auto waitUntil = [&](steady_clock::time_point deadline) -> bool {
            return mWorkerCv.wait_until(lk, deadline, [this, gen = task.gen] {
                return mShutdown || mTaskGen != gen;
            });
        };

        if (!task.isSequence) {
            if (task.waitDeadline > steady_clock::time_point{})
                cancelled = waitUntil(task.waitDeadline);
        } else {
            auto deadline = steady_clock::now();
            for (const auto& s : task.segments) {
                deadline += milliseconds(s.delayMs);
                cancelled = waitUntil(deadline);
                if (cancelled)
                    break;

                if (s.lengthMs == 0) {
                    if (s.wave == WAVE_RAMP && s.delayMs > 0) {
                        lk.unlock();
                        ff.off();
                        lk.lock();
                    }
                    continue;
                }

                auto start = deadline;
                deadline += milliseconds(s.lengthMs);

                if (s.wave != WAVE_RAMP) {
                    if (s.startScale > 0.0f) {
                        lk.unlock();
                        ff.playWave(s.wave, s.startScale);
                        lk.lock();
                    }
                    if (mShutdown || mTaskGen != task.gen) {
                        cancelled = true;
                        break;
                    }
                    deadline = steady_clock::now() + milliseconds(s.lengthMs);
                    cancelled = waitUntil(deadline);
                } else {
                    lk.unlock();
                    ff.playConstant(s.lengthMs, s.startScale);
                    lk.lock();
                    if (mShutdown || mTaskGen != task.gen) {
                        cancelled = true;
                        break;
                    }
                    for (int32_t t = kRampStepMs; t < s.lengthMs && !cancelled; t += kRampStepMs) {
                        cancelled = waitUntil(start + milliseconds(t));
                        if (!cancelled) {
                            float g = s.startScale +
                                      (s.endScale - s.startScale) * t / s.lengthMs;
                            lk.unlock();
                            ff.setGain(g);
                            lk.lock();
                            if (mShutdown || mTaskGen != task.gen) {
                                cancelled = true;
                                break;
                            }
                        }
                    }
                    if (!cancelled)
                        cancelled = waitUntil(deadline);
                }
                if (cancelled)
                    break;
            }

            if (cancelled || mConstantActive) {
                lk.unlock();
                ff.off();
                lk.lock();
            }
        }

        mHardwareBusy = false;
        mWorkerCv.notify_all();

        auto cb = std::move(task.callback);
        lk.unlock();
        if (!cancelled && cb != nullptr && !cb->onComplete().isOk())
            ALOGE("Failed to call onComplete");
        lk.lock();
    }
}

void VibratorOL::cancelActiveTaskLocked() {
    std::unique_lock<std::mutex> lk(mWorkerMutex);
    mTaskGen++;
    mPendingTask = {};
    mWorkerCv.notify_all();
    mWorkerCv.wait(lk, [this] { return !mHardwareBusy; });
}

void VibratorOL::scheduleWaitLocked(int32_t waitMs,
                                    const std::shared_ptr<IVibratorCallback>& callback) {
    if (callback == nullptr)
        return;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(waitMs);
    {
        std::lock_guard<std::mutex> lk(mWorkerMutex);
        mTaskGen++;
        mPendingTask.active = true;
        mPendingTask.gen = mTaskGen;
        mPendingTask.isSequence = false;
        mPendingTask.waitDeadline = deadline;
        mPendingTask.segments.clear();
        mPendingTask.callback = callback;
    }
    mWorkerCv.notify_all();
}

void VibratorOL::scheduleSequenceLocked(std::vector<Segment> segments,
                                        const std::shared_ptr<IVibratorCallback>& callback) {
    {
        std::lock_guard<std::mutex> lk(mWorkerMutex);
        mTaskGen++;
        mPendingTask.active = true;
        mPendingTask.gen = mTaskGen;
        mPendingTask.isSequence = true;
        mPendingTask.waitDeadline = {};
        mPendingTask.segments = std::move(segments);
        mPendingTask.callback = callback;
    }
    mWorkerCv.notify_all();
}

ndk::ScopedAStatus VibratorOL::getCapabilities(int32_t* _aidl_return) {
    *_aidl_return = IVibrator::CAP_ON_CALLBACK;

    if (ff.isPresent())
        *_aidl_return |= IVibrator::CAP_PERFORM_CALLBACK | IVibrator::CAP_AMPLITUDE_CONTROL |
                         IVibrator::CAP_COMPOSE_EFFECTS | IVibrator::CAP_GET_RESONANT_FREQUENCY |
                         IVibrator::CAP_GET_Q_FACTOR | IVibrator::CAP_COMPOSE_PWLE_EFFECTS;

    ALOGI("QTI Vibrator reporting capabilities: %d", *_aidl_return);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::off() {
    std::lock_guard<std::mutex> apiLock(mApiMutex);
    ALOGV("QTI Vibrator off");
    mConstantActive = false;
    cancelActiveTaskLocked();
    if (ff.off() != 0)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_SERVICE_SPECIFIC));

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::on(int32_t timeoutMs,
                                const std::shared_ptr<IVibratorCallback>& callback) {
    if (timeoutMs <= 0)
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

    std::lock_guard<std::mutex> apiLock(mApiMutex);
    int32_t hwMs = std::clamp(timeoutMs, 1, 0xFFFF);
    int ret;

    ALOGV("Vibrator on for timeoutMs: %d (hwMs=%d)", timeoutMs, hwMs);
    cancelActiveTaskLocked();
    if (hwMs <= kShortVibrationMs) {
        mConstantActive = false;
        ret = ff.playWave(WAVE_TICK, clickScale(mAmplitude));
    } else {
        mConstantActive = true;
        ret = ff.playConstant(hwMs, mAmplitude);
    }

    if (ret != 0)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_SERVICE_SPECIFIC));

    scheduleWaitLocked(hwMs, callback);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::perform(Effect effect, EffectStrength es,
                                     const std::shared_ptr<IVibratorCallback>& callback,
                                     int32_t* _aidl_return) {
    int32_t effectId = static_cast<int32_t>(effect);
    if (effectId > 21 && !::android::base::GetBoolProperty("ro.debuggable", false))
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    auto it = kEffects.find(effect);
    if (it == kEffects.end())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    if (es != EffectStrength::LIGHT && es != EffectStrength::MEDIUM && es != EffectStrength::STRONG)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    ALOGV("Vibrator perform effect %d strength %d (scale=%.3f)",
          effectId, static_cast<int>(es), strengthScale(es));

    std::vector<Segment> segments = it->second;
    for (auto& s : segments)
        s.startScale = s.endScale = strengthScale(es);
    int32_t playLengthMs = segmentsLengthMs(segments);

    std::lock_guard<std::mutex> apiLock(mApiMutex);
    mConstantActive = false;
    cancelActiveTaskLocked();
    if (segments.size() > 1) {
        scheduleSequenceLocked(std::move(segments), callback);
    } else {
        int ret = ff.playWave(segments[0].wave, segments[0].startScale);
        if (ret != 0)
            return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_SERVICE_SPECIFIC));

        scheduleWaitLocked(playLengthMs, callback);
    }

    *_aidl_return = playLengthMs;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getSupportedEffects(std::vector<Effect>* _aidl_return) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus::ok();

    for (auto& [effect, segments] : kEffects) {
        if (static_cast<int32_t>(effect) <= 21)
            _aidl_return->push_back(effect);
    }

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::setAmplitude(float amplitude) {
    ALOGV("Vibrator set amplitude: %f", amplitude);

    if (!(amplitude > 0.0f && amplitude <= 1.0f))
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_ARGUMENT));

    std::lock_guard<std::mutex> apiLock(mApiMutex);
    mAmplitude = amplitude;
    /* A RAM waveform plays at its own strength */
    if (mConstantActive && ff.setGain(amplitude) != 0)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_SERVICE_SPECIFIC));

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::setExternalControl(bool enabled __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getCompositionDelayMax(int32_t* maxDelayMs) {
    *maxDelayMs = ComposeDelayMaxMs;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getCompositionSizeMax(int32_t* maxSize) {
    *maxSize = ComposeSizeMax;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getSupportedPrimitives(std::vector<CompositePrimitive>* supported) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus::ok();

    for (auto& [primitive, segments] : kPrimitives)
        supported->push_back(primitive);

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getPrimitiveDuration(CompositePrimitive primitive,
                                                  int32_t* durationMs) {
    auto it = kPrimitives.find(primitive);
    if (it == kPrimitives.end())
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);

    *durationMs = segmentsLengthMs(it->second);
    ALOGV("primitive-%d duration is %dms", static_cast<int>(primitive), *durationMs);

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::compose(const std::vector<CompositeEffect>& composite,
                                     const std::shared_ptr<IVibratorCallback>& callback) {
    if (composite.empty() || composite.size() > static_cast<size_t>(ComposeSizeMax))
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

    ALOGV("Vibrator compose: size=%zu", composite.size());

    /* Fast path for single primitive without delay (e.g. pattern dots, ticks) */
    if (composite.size() == 1 && composite[0].delayMs == 0) {
        if (!(composite[0].scale >= 0.0f && composite[0].scale <= 1.0f))
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

        auto it = kPrimitives.find(composite[0].primitive);
        if (it == kPrimitives.end())
            return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);

        if (it->second.size() == 1 && it->second[0].wave != WAVE_RAMP) {
            float scale = clickScale(composite[0].scale);
            std::lock_guard<std::mutex> apiLock(mApiMutex);
            mConstantActive = false;
            cancelActiveTaskLocked();
            if (scale > 0.0f) {
                int ret = ff.playWave(it->second[0].wave, scale);
                if (ret != 0)
                    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_SERVICE_SPECIFIC));
            }
            scheduleWaitLocked(it->second[0].lengthMs, callback);
            return ndk::ScopedAStatus::ok();
        }
    }

    std::vector<Segment> segments;

    for (auto& e : composite) {
        if (e.delayMs < 0 || e.delayMs > ComposeDelayMaxMs)
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        if (!(e.scale >= 0.0f && e.scale <= 1.0f))
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

        auto it = kPrimitives.find(e.primitive);
        if (it == kPrimitives.end())
            return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);

        /* The delay comes before the primitive, a NOOP only waits */
        segments.push_back({e.delayMs, WAVE_RAMP, 0, 0.0f, 0.0f});
        for (auto s : it->second) {
            if (s.wave != WAVE_RAMP) {
                s.startScale = s.endScale = clickScale(e.scale);
            } else {
                s.startScale *= e.scale;
                s.endScale *= e.scale;
            }
            segments.push_back(s);
        }
    }

    std::lock_guard<std::mutex> apiLock(mApiMutex);
    mConstantActive = false;
    cancelActiveTaskLocked();
    scheduleSequenceLocked(std::move(segments), callback);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getSupportedAlwaysOnEffects(std::vector<Effect>* _aidl_return __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::alwaysOnEnable(int32_t id __unused, Effect effect __unused,
                                            EffectStrength strength __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::alwaysOnDisable(int32_t id __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getResonantFrequency(float *resonantFreqHz) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    *resonantFreqHz = kResonantFrequencyHz;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getQFactor(float *qFactor) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    *qFactor = kQFactor;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getFrequencyResolution(float *freqResolutionHz __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getFrequencyMinimum(float *freqMinimumHz __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getBandwidthAmplitudeMap(std::vector<float> *_aidl_return __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getPwlePrimitiveDurationMax(int32_t *durationMs) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    *durationMs = kPwlePrimitiveDurationMaxMs;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getPwleCompositionSizeMax(int32_t *maxSize) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    *maxSize = ComposeSizeMax;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::getSupportedBraking(std::vector<Braking> *supported) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    *supported = {Braking::NONE, Braking::CLAB};
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::composePwle(const std::vector<PrimitivePwle> &composite,
                           const std::shared_ptr<IVibratorCallback> &callback) {
    if (!ff.isPresent())
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    if (composite.empty() || composite.size() > static_cast<size_t>(ComposeSizeMax))
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

    std::vector<Segment> segments;
    segments.reserve(composite.size());

    for (const auto& pwle : composite) {
        if (pwle.getTag() == PrimitivePwle::Tag::active) {
            const auto& active = pwle.get<PrimitivePwle::Tag::active>();
            if (active.duration <= 0 || active.duration > kPwlePrimitiveDurationMaxMs ||
                !(active.startAmplitude >= 0.0f && active.startAmplitude <= 1.0f) ||
                !(active.endAmplitude >= 0.0f && active.endAmplitude <= 1.0f)) {
                return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            }
            if (active.startAmplitude == 0.0f && active.endAmplitude == 0.0f) {
                segments.push_back({active.duration, WAVE_RAMP, 0, 0.0f, 0.0f});
            } else {
                segments.push_back({0, WAVE_RAMP, active.duration,
                                    active.startAmplitude, active.endAmplitude});
            }
        } else if (pwle.getTag() == PrimitivePwle::Tag::braking) {
            const auto& braking = pwle.get<PrimitivePwle::Tag::braking>();
            if (braking.duration < 0 || braking.duration > kPwlePrimitiveDurationMaxMs ||
                (braking.braking != Braking::NONE && braking.braking != Braking::CLAB)) {
                return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            }
            segments.push_back({braking.duration, WAVE_RAMP, 0, 0.0f, 0.0f});
        } else {
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
    }

    std::lock_guard<std::mutex> apiLock(mApiMutex);
    mConstantActive = false;
    cancelActiveTaskLocked();
    scheduleSequenceLocked(std::move(segments), callback);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus VibratorOL::performVendorEffect(const VendorEffect& effect __unused,
                                   const std::shared_ptr<IVibratorCallback>& callback __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getFrequencyToOutputAccelerationMap(
        std::vector<FrequencyAccelerationMapEntry>* _aidl_return __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getPwleV2PrimitiveDurationMaxMillis(int32_t* maxDurationMs __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getPwleV2PrimitiveDurationMinMillis(int32_t* minDurationMs __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::getPwleV2CompositionSizeMax(int32_t* maxSize __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus VibratorOL::composePwleV2(const CompositePwleV2& composite __unused,
                                 const std::shared_ptr<IVibratorCallback>& callback __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

}  // namespace vibrator
}  // namespace hardware
}  // namespace android
}  // namespace aidl
