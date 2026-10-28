package com.oplus.tblplayer;

import android.net.Uri;
import android.view.Surface;

public interface IMediaPlayer {
    interface OnCompletionListener {
        void onCompletion(IMediaPlayer mp);
    }

    interface OnErrorListener {
        boolean onError(IMediaPlayer mp, int what, int extra, String msg);
    }

    interface OnPreparedListener {
        void onPrepared(IMediaPlayer mp);
    }

    void setVolume(float volume);
    void prepareAsync();
    void start();
    void pause();
    void stop();
    void reset();
    void release();
    void setSurface(Surface surface);
    void setDataSource(Uri uri);
    void setOnErrorListener(OnErrorListener listener);
    void setOnCompletionListener(OnCompletionListener listener);
    void setOnPreparedListener(OnPreparedListener listener);
}
