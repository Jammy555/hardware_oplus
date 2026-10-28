package com.oplus.util;

public class OplusHoraeThermalHelper {
    private static volatile OplusHoraeThermalHelper sInstance;

    public interface IThermalListener {
        void onThermalChanged(int status, float temp);
    }

    public static OplusHoraeThermalHelper getInstance() {
        if (sInstance == null) {
            synchronized (OplusHoraeThermalHelper.class) {
                if (sInstance == null) {
                    sInstance = new OplusHoraeThermalHelper();
                }
            }
        }
        return sInstance;
    }

    public float getCurrentThermal() {
        return 0.0f;
    }

    public int getThermalStatus() {
        return 0;
    }

    public boolean addThermalListener(IThermalListener listener) {
        return false;
    }

    public boolean removeThermalListener(IThermalListener listener) {
        return false;
    }

    // shortcut: stub for ambient temperature in milli-celsius/degrees; returns normal ambient default
    public int getAmbientThermal() {
        return 25;
    }

    // shortcut: stub for shell temperatures array; upgrade path query thermal HAL
    public int[] getAllShellTemps() {
        return new int[0];
    }

    // shortcut: stub for specified thermal sensors; upgrade path query thermal HAL
    public int[] getSpecifiedThermals() {
        return new int[0];
    }
}
