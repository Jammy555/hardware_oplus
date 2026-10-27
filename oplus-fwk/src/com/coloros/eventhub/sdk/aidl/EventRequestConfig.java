package com.coloros.eventhub.sdk.aidl;

import android.os.Parcel;
import android.os.Parcelable;
import java.util.Set;

public class EventRequestConfig implements Parcelable {
    public EventRequestConfig() {}

    public Set<DeviceEvent> getDeviceEventSet() { return null; }
    public boolean getAllEvents() { return false; }

    @Override
    public int describeContents() { return 0; }

    @Override
    public void writeToParcel(Parcel dest, int flags) {}

    public static final Creator<EventRequestConfig> CREATOR = new Creator<EventRequestConfig>() {
        @Override
        public EventRequestConfig createFromParcel(Parcel in) {
            return new EventRequestConfig();
        }

        @Override
        public EventRequestConfig[] newArray(int size) {
            return new EventRequestConfig[size];
        }
    };
}
