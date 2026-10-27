package com.oplus.screenshot;

import android.graphics.Bitmap;
import android.graphics.ColorSpace;
import android.graphics.Rect;
import android.hardware.HardwareBuffer;
import android.os.Parcel;
import android.os.Parcelable;
import android.view.SurfaceControl;

public class OplusScreenCapture {

    private static final OplusScreenCapture sInstance = new OplusScreenCapture();

    private OplusScreenCapture() {}

    public static OplusScreenCapture getInstance() {
        return sInstance;
    }

    public ScreenshotHardwareBuffer captureDisplay(DisplayCaptureArgs captureArgs) {
        return null;
    }

    public ScreenshotHardwareBuffer captureLayers(LayerCaptureArgs captureArgs) {
        return null;
    }

    public static abstract class CaptureArgs implements Parcelable {
        protected int mPixelFormat;
        protected final Rect mSourceCrop = new Rect();
        protected float mFrameScaleX = 1.0f;
        protected float mFrameScaleY = 1.0f;
        protected boolean mCaptureSecureLayers;
        protected boolean mAllowProtected;
        protected long mUid;

        protected CaptureArgs() {}

        @Override
        public int describeContents() {
            return 0;
        }

        @Override
        public void writeToParcel(Parcel dest, int flags) {
            dest.writeInt(mPixelFormat);
            mSourceCrop.writeToParcel(dest, flags);
            dest.writeFloat(mFrameScaleX);
            dest.writeFloat(mFrameScaleY);
            dest.writeBoolean(mCaptureSecureLayers);
            dest.writeBoolean(mAllowProtected);
            dest.writeLong(mUid);
        }

        public static abstract class Builder<B extends Builder<B>> {
            protected int mPixelFormat;
            protected final Rect mSourceCrop = new Rect();
            protected float mFrameScaleX = 1.0f;
            protected float mFrameScaleY = 1.0f;

            public B setPixelFormat(int pixelFormat) {
                mPixelFormat = pixelFormat;
                return (B) this;
            }

            public B setSourceCrop(Rect sourceCrop) {
                if (sourceCrop != null) {
                    mSourceCrop.set(sourceCrop);
                }
                return (B) this;
            }

            public B setFrameScale(float frameScale) {
                mFrameScaleX = frameScale;
                mFrameScaleY = frameScale;
                return (B) this;
            }

            public B setFrameScale(float frameScaleX, float frameScaleY) {
                mFrameScaleX = frameScaleX;
                mFrameScaleY = frameScaleY;
                return (B) this;
            }

            public abstract CaptureArgs build();
        }
    }

    public static class DisplayCaptureArgs extends CaptureArgs {
        private int mDisplayId;
        private int mWidth;
        private int mHeight;

        public DisplayCaptureArgs() {}

        public static class Builder extends CaptureArgs.Builder<Builder> {
            private int mDisplayId;
            private int mWidth;
            private int mHeight;

            public Builder(int displayId) {
                mDisplayId = displayId;
            }

            public Builder setSize(int width, int height) {
                mWidth = width;
                mHeight = height;
                return this;
            }

            @Override
            public DisplayCaptureArgs build() {
                DisplayCaptureArgs args = new DisplayCaptureArgs();
                args.mDisplayId = mDisplayId;
                args.mWidth = mWidth;
                args.mHeight = mHeight;
                args.mPixelFormat = mPixelFormat;
                args.mSourceCrop.set(mSourceCrop);
                args.mFrameScaleX = mFrameScaleX;
                args.mFrameScaleY = mFrameScaleY;
                return args;
            }
        }
    }

    public static class LayerCaptureArgs extends CaptureArgs {
        private SurfaceControl mLayer;
        private boolean mChildrenOnly = true;

        public LayerCaptureArgs() {}

        public static class Builder extends CaptureArgs.Builder<Builder> {
            private SurfaceControl mLayer;
            private boolean mChildrenOnly = true;

            public Builder(SurfaceControl layer) {
                mLayer = layer;
            }

            public Builder setChildrenOnly(boolean childrenOnly) {
                mChildrenOnly = childrenOnly;
                return this;
            }

            @Override
            public LayerCaptureArgs build() {
                LayerCaptureArgs args = new LayerCaptureArgs();
                args.mLayer = mLayer;
                args.mChildrenOnly = mChildrenOnly;
                args.mPixelFormat = mPixelFormat;
                args.mSourceCrop.set(mSourceCrop);
                args.mFrameScaleX = mFrameScaleX;
                args.mFrameScaleY = mFrameScaleY;
                return args;
            }
        }
    }

    public static class ScreenshotHardwareBuffer {
        public ScreenshotHardwareBuffer() {}

        public HardwareBuffer getHardwareBuffer() {
            return null;
        }

        public boolean containsSecureLayers() {
            return false;
        }

        public boolean containsHdrLayers() {
            return false;
        }

        public ColorSpace getColorSpace() {
            return null;
        }

        public Bitmap asBitmap() {
            return null;
        }
    }
}
