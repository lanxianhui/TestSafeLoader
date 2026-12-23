package com.example;

import android.content.Context;

public class TestCore {
    public native long initialise();
    public native int init(long handle, Context context);
    public native int run(long handle);
    public native String getVersion(long handle);
    public native void stop(long handle);
}
