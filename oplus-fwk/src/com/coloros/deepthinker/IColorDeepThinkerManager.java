package com.coloros.deepthinker;

import com.coloros.deepthinker.sdk.aidl.proton.deepsleep.TotalPredictResult;
import com.coloros.eventhub.sdk.EventCallback;
import com.coloros.eventhub.sdk.aidl.EventRequestConfig;

public interface IColorDeepThinkerManager {
    default TotalPredictResult getDeepSleepTotalPredictResult() { return null; }
    default boolean registerCallback(EventCallback callback, EventRequestConfig config) { return false; }
    default boolean unregisterCallback(EventCallback callback) { return false; }
}
