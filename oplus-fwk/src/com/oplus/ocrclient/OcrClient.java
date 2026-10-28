package com.oplus.ocrclient;

import android.content.Context;

public class OcrClient {
    private static volatile OcrClient sInstance;

    public static OcrClient getInstance() {
        if (sInstance == null) {
            synchronized (OcrClient.class) {
                if (sInstance == null) {
                    sInstance = new OcrClient();
                }
            }
        }
        return sInstance;
    }

    // shortcut: stub for init; OCR engine optional
    public void init(Context context) {}

    // shortcut: stub for setAllowedEngineTypes
    public void setAllowedEngineTypes(int types) {}

    // shortcut: stub for getAllowedEngineTypes
    public int getAllowedEngineTypes() {
        return 0;
    }
}
