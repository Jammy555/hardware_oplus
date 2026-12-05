package vendor.qti.hardware.alarm;

@VintfStability
interface IAlarm {
    int setAlarm(in long time);
    long getAlarm();
    int cancelAlarm();
    long getRtcTime();
}

