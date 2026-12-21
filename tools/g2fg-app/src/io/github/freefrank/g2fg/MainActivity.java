/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * G2 补帧: puts the user's own Lossless.dll and a <package>.conf per game into /storage/emulated/0/panvk, where the
 * mali-g2 panvk driver reads them inside the game (PANVK_SHARED_DIR in panvk_physical_device.h). No root: this app needs
 * all files access to write there, and the game needs it to read there. Nothing of Lossless Scaling is in this app.
 */
package io.github.freefrank.g2fg;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.AppOpsManager;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

public class MainActivity extends Activity {
    private static final int PICK_DLL = 1;
    private static final String[] KNOWN = {"com.totkrecompandroid", "io.github.freefrank.lostodyssey"};
    private static final String KEY_MODE = "PANVK_G2_FRAMEGEN", KEY_FLOW = "PANVK_G2_LSFG_FLOW";
    private static final int MODE_DEFAULT = -1, MODE_OFF = 0, MODE_DRIVER = 3, MODE_LSFG = 5;

    private SharedPreferences prefs;
    private LinearLayout games;
    private TextView accessState, dllState;
    private Button grant;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        prefs = getSharedPreferences("g2fg", MODE_PRIVATE);
        int pad = dp(16);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad, pad, pad);

        root.addView(text("G2 补帧", 22, true));
        root.addView(text("把 Lossless Scaling 的补帧（LSFG）交给 mali-g2 panvk 驱动去做，不需要 root。设置和 Lossless.dll 放在 "
                + shared() + "，驱动在游戏里直接读。这里的设置只有 exp287 起的驱动会读；选 LSFG 还要驱动编译时开了 "
                + "-Dpanvk-g2-lsfg，否则驱动改用自己的补帧。Lossless.dll 用你自己买的 Lossless Scaling 里的那份，"
                + "这个 APP 不带、也不上传。", 14, false));
        accessState = text("", 14, false);
        root.addView(accessState);
        grant = new Button(this);
        grant.setText("允许「所有文件访问」");
        grant.setOnClickListener(v -> allFilesSettings(getPackageName()));
        root.addView(grant);
        dllState = text("", 14, false);
        root.addView(dllState);
        Button pick = new Button(this);
        pick.setText("导入 Lossless.dll");
        pick.setOnClickListener(v -> {
            if (!Environment.isExternalStorageManager()) {
                toast("先允许「所有文件访问」");
                return;
            }
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, PICK_DLL);
        });
        root.addView(pick);

        root.addView(text("游戏", 18, true));
        games = new LinearLayout(this);
        games.setOrientation(LinearLayout.VERTICAL);
        root.addView(games);
        Button add = new Button(this);
        add.setText("添加应用…");
        add.setOnClickListener(v -> chooseApp());
        root.addView(add);
        root.addView(text("改完要重新启动游戏才生效。设成「默认」时驱动按自己的默认值：TOTKDroid 用驱动补帧，其他应用不补帧。"
                + "游戏自己目录里的 panvk.conf 和调试属性 debug.mesa.panvk.g2.* 也能设，调试属性优先，其次是这里。", 13, false));

        ScrollView scroll = new ScrollView(this);
        scroll.addView(root);
        setContentView(scroll);
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
    }

    private void refresh() {
        boolean ok = Environment.isExternalStorageManager();
        accessState.setText(ok ? "所有文件访问：已允许" : "所有文件访问：还没允许。点下面的按钮，在系统设置里打开「G2 补帧」");
        grant.setVisibility(ok ? View.GONE : View.VISIBLE);
        File dll = dll();
        dllState.setText(!ok ? "Lossless.dll：允许后才能看" : dll.isFile() ? "Lossless.dll：已导入，" + dll.length() / 1024
                + " KB，SHA-256 " + sha256(dll) : "Lossless.dll：还没导入");
        games.removeAllViews();
        for (String pkg : packages())
            games.addView(row(pkg));
    }

    private Set<String> packages() {
        Set<String> all = new LinkedHashSet<>();
        Collections.addAll(all, KNOWN);
        all.addAll(prefs.getStringSet("apps", new HashSet<>()));
        Set<String> installed = new LinkedHashSet<>();
        for (String p : all) {
            try {
                getPackageManager().getApplicationInfo(p, 0);
                installed.add(p);
            } catch (PackageManager.NameNotFoundException e) {
                // not on this device
            }
        }
        return installed;
    }

    private View row(String pkg) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(0, dp(12), 0, dp(12));
        box.addView(text(label(pkg) + "  " + pkg, 16, true));
        TextView state = text("", 14, false);
        box.addView(state);
        if (gameAccess(pkg) == Boolean.FALSE) {
            box.addView(text("这个游戏没有「所有文件访问」，驱动在它里面读不到 " + shared() + "。", 14, false));
            Button g = new Button(this);
            g.setText("给这个游戏打开「所有文件访问」");
            g.setOnClickListener(v -> allFilesSettings(pkg));
            box.addView(g);
        }

        RadioGroup modes = new RadioGroup(this);
        modes.setOrientation(RadioGroup.HORIZONTAL);
        int[] values = {MODE_DEFAULT, MODE_OFF, MODE_DRIVER, MODE_LSFG};
        String[] names = {"默认", "关闭", "驱动补帧", "LSFG"};
        for (int i = 0; i < values.length; i++) {
            RadioButton b = new RadioButton(this);
            b.setId(View.generateViewId());
            b.setText(names[i]);
            b.setTag(values[i]);
            modes.addView(b);
        }
        box.addView(modes);

        TextView flowLabel = text("", 14, false);
        SeekBar flow = new SeekBar(this);
        flow.setMax(15); // 25..100 in steps of 5
        flow.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar s, int p, boolean user) {
                flowLabel.setText("LSFG 运动搜索分辨率：" + (25 + 5 * p) + "%（越低越省 GPU，画面越糊）");
            }
            public void onStartTrackingTouch(SeekBar s) {}
            public void onStopTrackingTouch(SeekBar s) {}
        });
        flow.setProgress(5);
        box.addView(flowLabel);
        box.addView(flow);

        Button apply = new Button(this);
        apply.setText("应用");
        apply.setOnClickListener(v -> {
            View checked = modes.findViewById(modes.getCheckedRadioButtonId());
            int mode = checked == null ? MODE_DEFAULT : (Integer) checked.getTag();
            apply(pkg, mode, 25 + 5 * flow.getProgress(), state, modes, flow);
        });
        box.addView(apply);
        load(pkg, state, modes, flow);
        return box;
    }

    /* Whether the game has all files access, null when the system does not say. */
    private Boolean gameAccess(String pkg) {
        try {
            ApplicationInfo a = getPackageManager().getApplicationInfo(pkg, 0);
            AppOpsManager ops = getSystemService(AppOpsManager.class);
            int m = ops.unsafeCheckOpNoThrow("android:manage_external_storage", a.uid, pkg);
            if (m == AppOpsManager.MODE_ALLOWED) return true;
            if (m == AppOpsManager.MODE_DEFAULT)
                return getPackageManager().checkPermission("android.permission.MANAGE_EXTERNAL_STORAGE", pkg)
                        == PackageManager.PERMISSION_GRANTED;
            return false;
        } catch (Exception e) {
            return null;
        }
    }

    private void allFilesSettings(String pkg) {
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + pkg)));
        } catch (Exception e) {
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }

    private static File shared() {
        return new File(Environment.getExternalStorageDirectory(), "panvk");
    }

    private static File conf(String pkg) {
        return new File(shared(), pkg + ".conf");
    }

    private static String read(File f) {
        if (!f.isFile()) return "";
        try (FileInputStream in = new FileInputStream(f)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            return out.toString("UTF-8");
        } catch (Exception e) {
            return "";
        }
    }

    /* What the game's conf holds now. */
    private void load(String pkg, TextView state, RadioGroup modes, SeekBar flow) {
        int mode = MODE_DEFAULT, f = 50;
        String msg;
        if (!Environment.isExternalStorageManager()) {
            msg = "允许「所有文件访问」后才能读写设置";
        } else {
            String c = read(conf(pkg)), m = value(c, KEY_MODE), fl = value(c, KEY_FLOW);
            if (m != null) mode = parse(m, MODE_DEFAULT);
            if (fl != null) f = parse(fl, 50);
            msg = "当前：" + describe(mode, f);
        }
        state.setText(msg);
        for (int i = 0; i < modes.getChildCount(); i++) {
            View b = modes.getChildAt(i);
            if ((Integer) b.getTag() == mode) modes.check(b.getId());
        }
        flow.setProgress(Math.max(0, Math.min(15, (f - 25) / 5)));
    }

    private void apply(String pkg, int mode, int flow, TextView state, RadioGroup modes, SeekBar bar) {
        if (!Environment.isExternalStorageManager()) {
            toast("先允许「所有文件访问」");
            return;
        }
        if (mode == MODE_LSFG && !dll().isFile()) {
            toast("先导入 Lossless.dll");
            return;
        }
        String msg;
        try {
            File f = conf(pkg);
            StringBuilder c = new StringBuilder();
            for (String line : read(f).split("\n")) {
                String l = line.trim();
                if (l.isEmpty() || l.startsWith(KEY_MODE + "=") || l.startsWith(KEY_FLOW + "=")) continue;
                c.append(l).append('\n');
            }
            if (mode != MODE_DEFAULT) c.append(KEY_MODE).append('=').append(mode).append('\n');
            if (mode == MODE_LSFG) c.append(KEY_FLOW).append('=').append(flow).append('\n');
            if (c.length() == 0) {
                if (f.exists() && !f.delete()) throw new Exception("删不掉 " + f);
            } else {
                if (!shared().isDirectory() && !shared().mkdirs()) throw new Exception("建不了 " + shared());
                File tmp = new File(shared(), pkg + ".conf.tmp");
                try (OutputStream o = new FileOutputStream(tmp)) {
                    o.write(c.toString().getBytes("UTF-8"));
                }
                if (!tmp.renameTo(f)) throw new Exception("写不了 " + f);
            }
            msg = label(pkg) + "：已设为" + describe(mode, flow) + "，重新启动游戏生效";
        } catch (Exception e) {
            msg = label(pkg) + "：失败，" + e.getMessage();
        }
        toast(msg);
        load(pkg, state, modes, bar);
    }

    private static String describe(int mode, int flow) {
        switch (mode) {
        case MODE_OFF: return "不补帧";
        case MODE_DRIVER: return "驱动补帧";
        case MODE_LSFG: return "LSFG 补帧（运动搜索 " + flow + "%）";
        case MODE_DEFAULT: return "默认";
        default: return "模式 " + mode;
        }
    }

    private static String value(String conf, String key) {
        String v = null;
        for (String line : conf.split("\n"))
            if (line.trim().startsWith(key + "=")) v = line.trim().substring(key.length() + 1).trim();
        return v;
    }

    private static int parse(String s, int def) {
        try {
            return Integer.parseInt(s.trim());
        } catch (NumberFormatException e) {
            return def;
        }
    }

    private void chooseApp() {
        PackageManager pm = getPackageManager();
        List<ApplicationInfo> apps = new ArrayList<>();
        for (ApplicationInfo a : pm.getInstalledApplications(0))
            if ((a.flags & ApplicationInfo.FLAG_SYSTEM) == 0 && !a.packageName.equals(getPackageName())) apps.add(a);
        apps.sort((x, y) -> pm.getApplicationLabel(x).toString().compareToIgnoreCase(pm.getApplicationLabel(y).toString()));
        String[] items = new String[apps.size()];
        for (int i = 0; i < items.length; i++)
            items[i] = pm.getApplicationLabel(apps.get(i)) + "\n" + apps.get(i).packageName;
        new AlertDialog.Builder(this).setTitle("添加应用").setItems(items, (dialog, which) -> {
            Set<String> set = new HashSet<>(prefs.getStringSet("apps", new HashSet<>()));
            set.add(apps.get(which).packageName);
            prefs.edit().putStringSet("apps", set).apply();
            refresh();
        }).show();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_DLL || result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (!shared().isDirectory() && !shared().mkdirs()) {
            toast("建不了 " + shared());
            return;
        }
        File tmp = new File(shared(), "Lossless.dll.tmp");
        try (InputStream in = getContentResolver().openInputStream(uri); OutputStream out = new FileOutputStream(tmp)) {
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        } catch (Exception e) {
            toast("读不了这个文件：" + e.getMessage());
            tmp.delete();
            return;
        }
        String why = checkPe(tmp);
        if (why != null) {
            toast(why);
            tmp.delete();
            return;
        }
        if (!tmp.renameTo(dll())) {
            toast("保存失败");
            tmp.delete();
            return;
        }
        toast("已导入 Lossless.dll");
        refresh();
    }

    /* A Windows DLL at all: the driver checks the shaders in it when it loads it. */
    private static String checkPe(File f) {
        if (f.length() < (1 << 20)) return "这个文件太小，不像 Lossless Scaling 的 Lossless.dll";
        try (FileInputStream in = new FileInputStream(f)) {
            byte[] head = new byte[4096];
            int n = in.read(head);
            if (n < 64 || head[0] != 'M' || head[1] != 'Z') return "不是 Windows DLL";
            int pe = (head[60] & 0xff) | (head[61] & 0xff) << 8 | (head[62] & 0xff) << 16 | (head[63] & 0xff) << 24;
            if (pe < 0 || pe + 4 > n || head[pe] != 'P' || head[pe + 1] != 'E' || head[pe + 2] != 0 || head[pe + 3] != 0)
                return "不是 Windows DLL";
        } catch (Exception e) {
            return "读不了这个文件：" + e.getMessage();
        }
        return null;
    }

    private static File dll() {
        return new File(shared(), "Lossless.dll");
    }

    private static String sha256(File f) {
        try (FileInputStream in = new FileInputStream(f)) {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
            StringBuilder s = new StringBuilder();
            byte[] d = md.digest();
            for (int i = 0; i < 6; i++) s.append(String.format("%02x", d[i]));
            return s.toString();
        } catch (Exception e) {
            return "?";
        }
    }

    private String label(String pkg) {
        try {
            return getPackageManager().getApplicationLabel(getPackageManager().getApplicationInfo(pkg, 0)).toString();
        } catch (PackageManager.NameNotFoundException e) {
            return pkg;
        }
    }

    private TextView text(String s, int sp, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(4), 0, dp(4));
        return t;
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private void toast(String s) {
        Toast.makeText(this, s, Toast.LENGTH_LONG).show();
    }
}
