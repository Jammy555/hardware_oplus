package com.oplus.inner.hardware.camera2.impl;

import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.CaptureResult;
import android.hardware.camera2.TotalCaptureResult;
import android.hardware.camera2.impl.CameraMetadataNative;
import android.util.Log;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.List;
import java.util.concurrent.ConcurrentHashMap;

public class CameraMetadataNativeWrapper {
    private static final String TAG = "CameraMetadataNativeWrapper";

    public CameraMetadataNativeWrapper() {
    }

    public static long getMetadataPtr(Object obj) {
        if (obj == null) return 0L;

        try {
            if (obj instanceof CameraMetadataNative) {
                return ((CameraMetadataNative) obj).getMetadataPtr();
            }

            final Object nativeMeta;
            if (obj instanceof CameraCharacteristics) {
                Field f = CameraCharacteristics.class.getDeclaredField("mProperties");
                f.setAccessible(true);
                nativeMeta = f.get(obj);
            } else if (obj instanceof CaptureRequest) {
                Field f = CaptureRequest.class.getDeclaredField("mLogicalCameraSettings");
                f.setAccessible(true);
                nativeMeta = f.get(obj);
            } else if (obj instanceof TotalCaptureResult) {
                Field f = CaptureResult.class.getDeclaredField("mResults");
                f.setAccessible(true);
                nativeMeta = f.get(obj);
            } else if (obj instanceof CaptureResult) {
                Field f = CaptureResult.class.getDeclaredField("mResults");
                f.setAccessible(true);
                nativeMeta = f.get(obj);
            } else {
                nativeMeta = obj;
            }

            if (nativeMeta instanceof CameraMetadataNative) {
                return ((CameraMetadataNative) nativeMeta).getMetadataPtr();
            }

            if (nativeMeta == null) {
                Log.e(TAG, "Unwrapped metadata is null!");
                return 0L;
            }

            Field ptrField = nativeMeta.getClass().getDeclaredField("mMetadataPtr");
            ptrField.setAccessible(true);
            return ptrField.getLong(nativeMeta);
        } catch (Exception e) {
            Log.e(TAG, "Failed to get ptr from " + obj.getClass().getName(), e);
            return 0L;
        }
    }

    public static int copyBuf(Object obj, long address) {
        CameraMetadataNative cameraMetadataNative = getCameraMetadataNativeObj(obj);
        if (cameraMetadataNative == null) {
            return -1;
        }
        try {
            Class metaClass = cameraMetadataNative.getClass();
            Method copyBufMethod = metaClass.getDeclaredMethod("nativeCopyBufNative", Long.TYPE);
            copyBufMethod.setAccessible(true);
            return ((Integer) copyBufMethod.invoke(cameraMetadataNative, Long.valueOf(address))).intValue();
        } catch (Exception e) {
            Log.e(TAG, e.toString());
            return -1;
        }
    }

    public static int getBufSize(Object obj) {
        CameraMetadataNative cameraMetadataNative = getCameraMetadataNativeObj(obj);
        if (cameraMetadataNative == null) {
            return 0;
        }
        try {
            Class metaClass = cameraMetadataNative.getClass();
            Method getBufSizeMethod = metaClass.getDeclaredMethod("nativeGetNativeBufSize", new Class[0]);
            getBufSizeMethod.setAccessible(true);
            return ((Integer) getBufSizeMethod.invoke(cameraMetadataNative, new Object[0])).intValue();
        } catch (Exception e) {
            Log.e(TAG, e.toString());
            return 0;
        }
    }

    public static ConcurrentHashMap<CaptureResult.Key<?>, Integer> getVendorTagId(CaptureResult result) {
        if (result == null) {
            Log.e(TAG, "getVendorTagId, CaptureResult is null, return");
            return null;
        }
        ConcurrentHashMap<CaptureResult.Key<?>, Integer> vendorKeyMap = new ConcurrentHashMap<>();
        List<CaptureResult.Key<?>> allKeys = result.getKeys();
        for (CaptureResult.Key<?> key : allKeys) {
            if (!key.getName().contains("android")) {
                vendorKeyMap.put(key, 0);
            }
        }
        try {
            CameraMetadataNative metaDataObj = getCameraMetadataNativeObj(result);
            if (metaDataObj == null) {
                return null;
            }
            Class metaClass = metaDataObj.getClass();
            Method getVendorTagFromKey = metaClass.getDeclaredMethod("nativeGetTagFromKey", String.class, Long.TYPE);
            getVendorTagFromKey.setAccessible(true);
            for (CaptureResult.Key<?> key : vendorKeyMap.keySet()) {
                try {
                    int vendorTagId = ((Integer) getVendorTagFromKey.invoke(null, key.getName(), Long.valueOf(key.getVendorId()))).intValue();
                    vendorKeyMap.put(key, Integer.valueOf(vendorTagId));
                } catch (Exception e) {
                    Log.e(TAG, "getVendorTagId error", e);
                }
            }
            return vendorKeyMap;
        } catch (Exception e) {
            Log.e(TAG, "getVendorTagId reflection error", e);
            return null;
        }
    }

    private static CameraMetadataNative getCameraMetadataNativeObj(Object obj) {
        if (obj == null) {
            return null;
        }
        if (obj instanceof CameraMetadataNative) {
            return (CameraMetadataNative) obj;
        }
        try {
            if (obj instanceof CameraCharacteristics) {
                Field metaData = CameraCharacteristics.class.getDeclaredField("mProperties");
                metaData.setAccessible(true);
                return (CameraMetadataNative) metaData.get(obj);
            } else if (obj instanceof CaptureResult) {
                Field metaData = CaptureResult.class.getDeclaredField("mResults");
                metaData.setAccessible(true);
                return (CameraMetadataNative) metaData.get(obj);
            }
        } catch (Exception e) {
            Log.e(TAG, "getCameraMetadataNativeObj error", e);
        }
        return null;
    }
}
