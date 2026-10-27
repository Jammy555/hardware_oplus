package com.oplus.wrapper.hardware.camera2;

import android.util.Log;

import com.oplus.wrapper.hardware.camera2.impl.CameraMetadataNative;

import java.lang.reflect.Field;

public class CameraCharacteristics {

    private static final String TAG = "OplusCameraCharacteristics";

    private final android.hardware.camera2.CameraCharacteristics mCameraCharacteristics;

    public CameraCharacteristics(android.hardware.camera2.CameraCharacteristics cameraCharacteristics) {
        mCameraCharacteristics = cameraCharacteristics;
    }

    public CameraMetadataNative getNativeMetadata() {
        try {
            Field properties = android.hardware.camera2.CameraCharacteristics.class
                    .getDeclaredField("mProperties");
            properties.setAccessible(true);
            Object metadata = properties.get(mCameraCharacteristics);
            if (metadata == null) {
                return null;
            }
            return new CameraMetadataNative(
                    (android.hardware.camera2.impl.CameraMetadataNative) metadata);
        } catch (ReflectiveOperationException e) {
            Log.e(TAG, "getNativeMetadata failed", e);
            return null;
        }
    }
}
