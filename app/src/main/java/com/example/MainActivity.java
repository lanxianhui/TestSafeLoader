package com.example;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;

public class MainActivity extends Activity {
    private static final String TAG = "SafeLoaderDemo";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        String nativeDir = getApplicationInfo().nativeLibraryDir;

        // 可切换测试: libcrash_ok.so / libcrash_dlopen.so / libcrash_onload.so
        String targetSo = nativeDir + "/libcrash_ok.so";
        boolean ok = SafeLoader.nativeLoad(targetSo, "com/example/TestCore");
        Log.i(TAG, "nativeLoad(" + targetSo + ") => " + ok);

        if (ok) {
            TestCore core = new TestCore();
            long handle = core.initialise();
            core.init(handle, getApplicationContext());
            int runRet = core.run(handle);
            String ver = core.getVersion(handle);
            core.stop(handle);
            Log.i(TAG, "TestCore handle=0x" + Long.toHexString(handle)
                    + ", run=" + runRet + ", ver=" + ver);
        }
    }
}
