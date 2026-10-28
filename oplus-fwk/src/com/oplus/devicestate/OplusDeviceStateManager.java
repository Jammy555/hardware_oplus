package com.oplus.devicestate;

public class OplusDeviceStateManager {

    public OplusDeviceStateManager() {}

    public int getDeviceState() {
        return -1;
    }

    public int requestDeviceState(int state) {
        return -1;
    }

    // shortcut: stub for cancelDeviceStateRequest; upgrade path forward to android DeviceStateManager
    public int cancelDeviceStateRequest(int request) {
        return 0;
    }
}
