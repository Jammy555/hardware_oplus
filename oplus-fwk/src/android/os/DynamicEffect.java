package android.os;

public class DynamicEffect {
    protected DynamicEffect() {}

    // shortcut: stub for DynamicEffect create; upgrade path RichTap / AAC haptics
    public static DynamicEffect create(String jsonPattern) {
        return new DynamicEffect();
    }
}
