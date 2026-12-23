package com.example;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

public class MainActivity extends Activity {
    private static final String TAG = "SafeLoaderDemo";
    private TextView logView;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = (int) (16 * getResources().getDisplayMetrics().density);
        root.setPadding(pad, pad, pad, pad);

        Button btnOk = new Button(this);
        btnOk.setText("1. 测试正常加载与注册 (libcrash_ok.so)");
        btnOk.setOnClickListener(v -> runTest("libcrash_ok.so", true));

        Button btnDlopen = new Button(this);
        btnDlopen.setText("2. 测试 dlopen 阶段崩溃 (libcrash_dlopen.so)");
        btnDlopen.setOnClickListener(v -> runTest("libcrash_dlopen.so", false));

        Button btnOnload = new Button(this);
        btnOnload.setText("3. 测试 JNI_OnLoad 阶段崩溃 (libcrash_onload.so)");
        btnOnload.setOnClickListener(v -> runTest("libcrash_onload.so", false));

        logView = new TextView(this);
        logView.setText("点击上方按钮开始测试（建议每次崩溃测试后重启 App 避免 linker 锁残留）\n");
        logView.setPadding(0, pad, 0, 0);

        ScrollView scroll = new ScrollView(this);
        scroll.addView(logView);

        root.addView(btnOk);
        root.addView(btnDlopen);
        root.addView(btnOnload);
        root.addView(scroll);
        setContentView(root);
    }

    private void runTest(String soName, boolean invokeMethods) {
        String targetSo = getApplicationInfo().nativeLibraryDir + "/" + soName;
        appendLog("\n--- 开始加载: " + soName + " ---");

        boolean ok = SafeLoader.nativeLoad(targetSo, "com/example/TestCore");
        appendLog("nativeLoad 返回: " + ok);

        if (ok && invokeMethods) {
            TestCore core = new TestCore();
            long handle = core.initialise();
            int initRet = core.init(handle, getApplicationContext());
            int runRet = core.run(handle);
            String ver = core.getVersion(handle);
            core.stop(handle);
            appendLog(String.format("调用成功 -> handle=0x%x, init=%d, run=%d, ver=%s",
                    handle, initRet, runRet, ver));
        }
    }

    private void appendLog(String msg) {
        Log.i(TAG, msg);
        logView.append(msg + "\n");
    }
}
