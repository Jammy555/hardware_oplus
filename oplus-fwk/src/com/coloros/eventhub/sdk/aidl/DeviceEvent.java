package com.coloros.eventhub.sdk.aidl;

public class DeviceEvent {
    public DeviceEvent() {}
    public int getEventType() { return 0; }
    public int getEventStateType() { return 0; }

    public static class Builder {
        public Builder() {}
        public Builder setEventType(int type) { return this; }
        public Builder setEventStateType(int state) { return this; }
        public DeviceEvent build() { return new DeviceEvent(); }
    }
}
