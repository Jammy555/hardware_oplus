package android.os;

public class HapticPlayer {
    public HapticPlayer(DynamicEffect effect) {}

    // shortcut: stub for isAvailable; returns false so camera skips unsupported Richtap vibrations
    public static boolean isAvailable() {
        return false;
    }

    public void start(int loop) {}

    public void stop() {}
}
