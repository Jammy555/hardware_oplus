package com.oplus.tblplayer.config;

import android.content.Context;

public class GlobalsConfig {
    public static class Builder {
        public Builder(Context context) {}

        public Builder setDebug(boolean debug) {
            return this;
        }

        public Builder setOkhttpEnable(boolean enable) {
            return this;
        }

        public Builder setPreCacheEnable(boolean enable) {
            return this;
        }

        public GlobalsConfig build() {
            return new GlobalsConfig();
        }
    }
}
