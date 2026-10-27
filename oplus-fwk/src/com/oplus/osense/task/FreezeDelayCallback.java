package com.oplus.osense.task;

public class FreezeDelayCallback {

    public FreezeDelayCallback() {}

    public void delayInfo(int requestId, long delayTime, int resultCode) {}

    public void cancelInfo(int requestId, int resultCode) {}

    public void pendingFreeze(int requestId, long timeout) {}
}
