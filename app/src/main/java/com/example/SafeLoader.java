package com.example;

public class SafeLoader {
    static {
        System.loadLibrary("safeloader");
    }

    public static native boolean nativeLoad(String soPath, String targetClass);
}
