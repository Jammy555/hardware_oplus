/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "CancellationSignal.h"

#include "Session.h"

namespace aidl::android::hardware::biometrics::fingerprint {

CancellationSignal::CancellationSignal(std::weak_ptr<Session> session, uint64_t opSeq)
    : mSession(std::move(session)), mOpSeq(opSeq) {}

ndk::ScopedAStatus CancellationSignal::cancel() {
    if (auto session = mSession.lock()) {
        session->cancelOperation(mOpSeq);
    }
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::biometrics::fingerprint
