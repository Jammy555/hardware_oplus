package com.oplus.viewextract;

import android.app.assist.AssistStructure;
import android.os.Bundle;
import android.os.IBinder;
import android.os.ParcelFileDescriptor;
import android.os.Parcelable;
import android.util.ArrayMap;
import android.view.autofill.AutofillId;
import java.util.ArrayList;

public class ViewExtractSDK {

    public interface OnViewExtractCallback {
        default void onExtractBitmaps(ArrayMap<Integer, Boolean> booleanArrayMap, Bundle bundle) {}
    }

    public interface OnExtractBitmapCallback extends OnViewExtractCallback {
        void onExtractBitmap(int i, boolean z, Bundle bundle);
    }

    public interface OnExtractBitmapsCallback extends OnViewExtractCallback {
        @Override
        void onExtractBitmaps(ArrayMap<Integer, Boolean> arrayMap, Bundle bundle);
    }

    public interface OnExtractResourcesDumpCallback extends OnViewExtractCallback {
        void onResourcesDumpExtracted(boolean z, Bundle bundle);
    }

    public interface OnExtractViewTreeCallback extends OnViewExtractCallback {
        void onViewAssistStructureCallBack(AssistStructure assistStructure);
    }

    public interface OnQueryExtractableWindowsCallback extends OnViewExtractCallback {
        void onExtractableWindows(ArrayList<Bundle> arrayList, Bundle bundle);
    }

    public static class Request {
        public static final String EVALUATE_JS = "evaluate_js";
        public static final String PARCEL_FILE_DESCRIPTOR = "parcel_file_descriptor";
        public static final String RESULT_TYPE = "resultType";
        public static final int RESULT_TYPE_ALL_NODES = 2;
        public static final int RESULT_TYPE_HTML = 0;
        public static final int RESULT_TYPE_LEAF_NODES = 1;
        public static final String SPECIFIC_CLASS = "specific_class";
        public static final String SPECIFIC_VIEW_TYPE = "specific_type";
        public static final int VIEW_TYPE_RECYCLER = 1;
        public static final int VIEW_TYPE_WEB = 0;

        public static void putSpecificViewType(Bundle bundle, int viewType) {
            if (bundle != null) bundle.putInt(SPECIFIC_VIEW_TYPE, viewType);
        }

        public static void putSpecificClassName(Bundle bundle, String className) {
            if (bundle != null) bundle.putString(SPECIFIC_CLASS, className);
        }

        public static void putEvaluateJs(Bundle bundle, String methodName) {
            if (bundle != null) bundle.putString(EVALUATE_JS, methodName);
        }

        public static void putResultType(Bundle bundle, int resultType) {
            if (bundle != null) bundle.putInt(RESULT_TYPE, resultType);
        }

        public static void putParcelFileDescriptor(Bundle bundle, Parcelable fileDescriptor) {
            if (bundle != null) bundle.putParcelable(PARCEL_FILE_DESCRIPTOR, fileDescriptor);
        }
    }

    public static class Response {
        public static final String ERROR = "error";
        public static final String KEY_ACTIVITY_NAME = "activity_name";
        public static final String KEY_CHILDREN = "children";
        public static final String KEY_END_TIME = "end_time";
        public static final String KEY_RECT = "rect";
        public static final String KEY_START_TIME = "start_time";
    }

    public static int getViewUniqueId(AutofillId autofillId) {
        return autofillId != null ? autofillId.getViewId() : 0;
    }

    public static void requestViewExtractTree(OnExtractViewTreeCallback callback, Bundle bundle, String activityName) {
        if (callback != null) callback.onViewAssistStructureCallBack(null);
    }

    public static void getBitmapBytViewUniqueId(OnExtractBitmapCallback callback, String activityName, Bundle bundle, int uniqueId, ParcelFileDescriptor parcelFileDescriptor) {
        if (callback != null) callback.onExtractBitmap(uniqueId, false, bundle);
    }

    public static void getBitmapByViewViewUniqueIds(OnExtractBitmapsCallback callback, String activityName, Bundle bundle, ArrayList<Integer> uniqueIds, ArrayList<ParcelFileDescriptor> parcelFileDescriptors) {
        if (callback != null) callback.onExtractBitmaps(new ArrayMap<>(), bundle);
    }

    public static void requestSpecificViewExtract(OnExtractViewTreeCallback callback, Bundle bundle, String activityName) {
        if (callback != null) callback.onViewAssistStructureCallBack(null);
    }

    public static void queryExtractableWindows(OnQueryExtractableWindowsCallback callback, Bundle bundle) {
        if (callback != null) callback.onExtractableWindows(new ArrayList<>(), bundle);
    }

    public static void requestViewExtractTreeForWindow(OnExtractViewTreeCallback callback, Bundle bundle, IBinder windowToken) {
        if (callback != null) callback.onViewAssistStructureCallBack(null);
    }

    public static void getBitmapByViewUniqueIdForWindow(OnExtractBitmapCallback callback, Bundle bundle, IBinder windowToken, int uniqueId, ParcelFileDescriptor parcelFileDescriptor) {
        if (callback != null) callback.onExtractBitmap(uniqueId, false, bundle);
    }

    public static void getBitmapByViewUniqueIdsForWindow(OnExtractBitmapsCallback callback, Bundle bundle, IBinder windowToken, ArrayList<Integer> uniqueIds, ArrayList<ParcelFileDescriptor> parcelFileDescriptors) {
        if (callback != null) callback.onExtractBitmaps(new ArrayMap<>(), bundle);
    }

    public static void requestResourcesDumpForWindow(OnExtractResourcesDumpCallback callback, Bundle bundle, IBinder windowToken, ParcelFileDescriptor parcelFileDescriptor) {
        if (callback != null) callback.onResourcesDumpExtracted(false, bundle);
    }
}
