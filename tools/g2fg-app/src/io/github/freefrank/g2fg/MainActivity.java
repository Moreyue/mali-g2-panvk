/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * G2 补帧: puts the user's own Lossless.dll and a panvk.conf into a game's folder on the shared storage
 * (Android/data/<package>/files), where the mali-g2 panvk driver reads them (panvk_app_conf, panvk_g2_lsfg.h). Root
 * does the copying: Android keeps other apps out of those folders. Nothing of Lossless Scaling is in this app.
 */
package io.github.freefrank.g2fg;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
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
    private TextView rootState, dllState;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        prefs = getSharedPreferences("g2fg", MODE_PRIVATE);
        int pad = dp(16);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad, pad, pad);

        root.addView(text("G2 补帧", 22, true));
        root.addView(text("把 Lossless Scaling 的补帧（LSFG）交给 mali-g2 panvk 驱动去做。这里的设置只有 exp284 起的驱动会读；"
                + "选 LSFG 还要驱动编译时开了 -Dpanvk-g2-lsfg，否则驱动改用自己的补帧。Lossless.dll 用你自己买的 "
                + "Lossless Scaling 里的那份，这个 APP 不带、也不上传。读写游戏目录要 root。", 14, false));
        rootState = text("", 14, false);
        dllState = text("", 14, false);
        root.addView(rootState);
        root.addView(dllState);
        Button pick = new Button(this);
        pick.setText("导入 Lossless.dll");
        pick.setOnClickListener(v -> {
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
                + "调试属性 debug.mesa.panvk.g2.* 设了值时优先于这里。", 13, false));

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
        File dll = dll();
        dllState.setText(dll.exists() ? "Lossless.dll：已导入，" + dll.length() / 1024 + " KB，SHA-256 " + sha256(dll)
                                      : "Lossless.dll：还没导入");
        rootState.setText("root：检查中…");
        new Thread(() -> {
            String id;
            try {
                id = su("id -u").trim();
            } catch (Exception e) {
                id = null;
            }
            final boolean ok = "0".equals(id);
            runOnUiThread(() -> rootState.setText(ok ? "root：可用"
                    : "root：不可用。在 KernelSU 或 Magisk 管理器里允许「G2 补帧」使用 root，再回到这里"));
        }).start();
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
        TextView state = text("读取中…", 14, false);
        box.addView(state);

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
        flowLabel.setText("LSFG 运动搜索分辨率：50%（越低越省 GPU，画面越糊）");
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

    private static String dir(String pkg) {
        return "/data/media/0/Android/data/" + pkg + "/files";
    }

    /* What the game's folder holds now. */
    private void load(String pkg, TextView state, RadioGroup modes, SeekBar flow) {
        new Thread(() -> {
            String conf = "", msg;
            int mode = MODE_DEFAULT, f = 50;
            try {
                String d = dir(pkg);
                if (!"yes".equals(su("[ -d " + d + " ] && echo yes || echo no").trim())) {
                    msg = "游戏目录还不存在：先运行一次游戏";
                } else {
                    conf = su("cat " + d + "/panvk.conf 2>/dev/null; true");
                    boolean hasDll = "yes".equals(su("[ -s " + d + "/Lossless.dll ] && echo yes || echo no").trim());
                    String m = value(conf, KEY_MODE), fl = value(conf, KEY_FLOW);
                    if (m != null) mode = parse(m, MODE_DEFAULT);
                    if (fl != null) f = parse(fl, 50);
                    msg = "当前：" + describe(mode, f) + (hasDll ? "；目录里有 Lossless.dll" : "；目录里没有 Lossless.dll");
                }
            } catch (Exception e) {
                String why = String.valueOf(e.getMessage());
                msg = why.contains("\"su\"") ? "读不到游戏目录：要先允许 root（见上面）"
                                             : "读不到游戏目录：" + why;
            }
            final String text = msg;
            final int m = mode, fv = f;
            runOnUiThread(() -> {
                state.setText(text);
                for (int i = 0; i < modes.getChildCount(); i++) {
                    View b = modes.getChildAt(i);
                    if ((Integer) b.getTag() == m) modes.check(b.getId());
                }
                flow.setProgress(Math.max(0, Math.min(15, (fv - 25) / 5)));
            });
        }).start();
    }

    private void apply(String pkg, int mode, int flow, TextView state, RadioGroup modes, SeekBar bar) {
        if (mode == MODE_LSFG && !dll().exists()) {
            toast("先导入 Lossless.dll");
            return;
        }
        new Thread(() -> {
            String msg;
            try {
                String d = dir(pkg);
                if (!"yes".equals(su("[ -d " + d + " ] && echo yes || echo no").trim()))
                    throw new Exception("游戏目录还不存在：先运行一次游戏");
                StringBuilder conf = new StringBuilder();
                for (String line : su("cat " + d + "/panvk.conf 2>/dev/null; true").split("\n")) {
                    String l = line.trim();
                    if (l.isEmpty() || l.startsWith(KEY_MODE + "=") || l.startsWith(KEY_FLOW + "=")) continue;
                    conf.append(l).append('\n');
                }
                if (mode != MODE_DEFAULT) conf.append(KEY_MODE).append('=').append(mode).append('\n');
                if (mode == MODE_LSFG) conf.append(KEY_FLOW).append('=').append(flow).append('\n');
                File tmp = new File(getCacheDir(), "panvk.conf");
                try (OutputStream o = new FileOutputStream(tmp)) {
                    o.write(conf.toString().getBytes("UTF-8"));
                }
                String own = "chown $(stat -c %u:%g " + d + ") @@; chmod 660 @@; chcon $(stat -c %C " + d + ") @@";
                StringBuilder cmd = new StringBuilder("set -e; ");
                if (conf.length() == 0) {
                    cmd.append("rm -f ").append(d).append("/panvk.conf; ");
                } else {
                    cmd.append("cp ").append(tmp.getAbsolutePath()).append(' ').append(d).append("/panvk.conf; ")
                       .append(own.replace("@@", d + "/panvk.conf")).append("; ");
                }
                if (mode == MODE_LSFG) {
                    String src = dll().getAbsolutePath(), dst = d + "/Lossless.dll";
                    cmd.append("cmp -s ").append(src).append(' ').append(dst).append(" || { cp ").append(src).append(' ')
                       .append(dst).append("; ").append(own.replace("@@", dst)).append("; }; ");
                }
                cmd.append("echo done");
                su(cmd.toString());
                msg = label(pkg) + "：已设为" + describe(mode, flow) + "，重新启动游戏生效";
            } catch (Exception e) {
                msg = label(pkg) + "：失败，" + e.getMessage();
            }
            final String text = msg;
            runOnUiThread(() -> {
                toast(text);
                load(pkg, state, modes, bar);
            });
        }).start();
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
        File tmp = new File(getFilesDir(), "Lossless.dll.tmp");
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
        toast("已导入 Lossless.dll，再给每个游戏点「应用」");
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

    private File dll() {
        return new File(getFilesDir(), "Lossless.dll");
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

    private static String su(String cmd) throws Exception {
        Process p = new ProcessBuilder("su", "-c", cmd).redirectErrorStream(true).start();
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (InputStream in = p.getInputStream()) {
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
        int rc = p.waitFor();
        String s = out.toString("UTF-8");
        if (rc != 0) throw new Exception(s.trim().isEmpty() ? "exit " + rc : s.trim());
        return s;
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
