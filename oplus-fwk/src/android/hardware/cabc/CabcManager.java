package android.hardware.cabc;

public class CabcManager {
    private static volatile CabcManager sInstance;

    public CabcManager() {}

    public static CabcManager getCabcManagerInstance() {
        if (sInstance == null) {
            synchronized (CabcManager.class) {
                if (sInstance == null) {
                    sInstance = new CabcManager();
                }
            }
        }
        return sInstance;
    }

    // shortcut: stub for openCabc; upgrade path CABC sysfs node / display HAL
    public void openCabc() {}

    // shortcut: stub for closeCabc; upgrade path CABC sysfs node / display HAL
    public void closeCabc() {}
}
