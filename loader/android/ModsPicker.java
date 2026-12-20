package modloader.android;

import android.app.Activity;
import android.app.Fragment;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public final class ModsPicker extends Fragment {
    private static final String TAG = "modloader.filePicker";
    private static final int REQUEST = 16121;
    private static final long LIMIT = 256L * 1024 * 1024;
    private static boolean busy;
    private static String[] result;

    public static synchronized boolean open(final Activity activity) {
        if (busy || result != null || activity == null || activity.isFinishing()) return false;
        busy = true;
        activity.runOnUiThread(new Runnable() {
            public void run() {
                try {
                    android.app.FragmentManager manager = activity.getFragmentManager();
                    ModsPicker picker = (ModsPicker) manager.findFragmentByTag(TAG);
                    if (picker == null) {
                        picker = new ModsPicker();
                        picker.setRetainInstance(true);
                        manager.beginTransaction().add(picker, TAG).commitAllowingStateLoss();
                        manager.executePendingTransactions();
                    }
                    Intent intent = new Intent("android.intent.action.OPEN_DOCUMENT");
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    // Android providers sometimes report ZIPs as octet-stream.
                    intent.setType("*/*");
                    intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    if (android.os.Build.VERSION.SDK_INT >= 26) {
                        intent.putExtra("android.provider.extra.INITIAL_URI", Uri.parse(
                            "content://com.android.externalstorage.documents/document/primary%3ADownload"));
                    }
                    picker.startActivityForResult(intent, REQUEST);
                } catch (RuntimeException failure) {
                    finish(new String[] {"error", "Could not open the Android file picker."});
                }
            }
        });
        return true;
    }

    private static synchronized void finish(String[] value) {
        result = value;
        busy = false;
    }

    public static synchronized String[] poll() {
        String[] value = result;
        result = null;
        return value;
    }

    @Override
    public void onActivityResult(int request, int code, Intent data) {
        super.onActivityResult(request, code, data);
        if (request != REQUEST) return;
        final Activity activity = getActivity();
        if (activity != null) activity.getFragmentManager().beginTransaction().remove(this).commitAllowingStateLoss();
        final Uri uri = data == null ? null : data.getData();
        if (code != Activity.RESULT_OK || activity == null || uri == null) {
            finish(new String[] {"cancelled"});
            return;
        }
        new Thread(new Runnable() {
            public void run() {
                copy(activity, uri);
            }
        }, "modloader-file-picker").start();
    }

    private static void copy(Activity activity, Uri uri) {
        File output = null;
        try {
            String name = "mod.zip";
            try (Cursor cursor = activity.getContentResolver().query(uri,
                    new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
                if (cursor != null && cursor.moveToFirst() && !cursor.isNull(0)) name = cursor.getString(0);
            }
            if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip")) {
                finish(new String[] {"error", "Choose a mod ZIP file."});
                return;
            }
            output = File.createTempFile("modloader-picker-", ".zip", activity.getCacheDir());
            try (InputStream input = activity.getContentResolver().openInputStream(uri);
                 FileOutputStream stream = new FileOutputStream(output)) {
                if (input == null) throw new java.io.IOException("File unavailable");
                long total = 0;
                byte[] buffer = new byte[65536];
                while (true) {
                    int count = input.read(buffer);
                    if (count < 0) break;
                    total += count;
                    if (total > LIMIT) {
                        finish(new String[] {"error", "The ZIP exceeds the 256 MB import limit."});
                        return;
                    }
                    stream.write(buffer, 0, count);
                }
            }
            finish(new String[] {"file", output.getAbsolutePath(), name});
            output = null;
        } catch (Exception failure) {
            finish(new String[] {"error", "Could not read the selected ZIP."});
        } finally {
            if (output != null) output.delete();
        }
    }
}
