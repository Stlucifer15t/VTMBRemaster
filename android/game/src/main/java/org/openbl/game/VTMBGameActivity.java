package org.openbl.game;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.TextView;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;

/**
 * SDL loads its own Java side and then the native library this names.
 *
 * SDL3 is built static (cmake/Dependencies.cmake sets SDL_SHARED OFF), so there
 * is no libSDL3.so to load: the default getLibraries() of {"SDL3", "main"} is
 * wrong for this program and says what is really there instead.
 *
 * Before the game starts, a folder picker asks where the game is when no
 * gamedir.txt exists yet, and writes the answer to gamedir.txt in the app's
 * files folder (Milestone 2 of docs/ANDROID_GLES.md).
 */
public class VTMBGameActivity extends SDLActivity {
    private boolean nativeStarted = false;
    private boolean pickerShowing = false;
    private AlertDialog directoryDialog = null;
    private File currentDir = null;
    private GameSettingsDialog gameSettings;
    private float[] settingsResult;

    // Called by JNI on the game thread. Widgets and dismissals stay on the UI thread.
    public void showGameSettings(String schema) {
        synchronized (this) { settingsResult = null; }
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) {
                synchronized (this) { settingsResult = new float[]{2}; }
                return;
            }
            try {
                gameSettings = new GameSettingsDialog(this, schema, values -> {
                    synchronized (this) { settingsResult = values; }
                    gameSettings = null;
                });
                gameSettings.show();
            } catch (Exception e) {
                android.util.Log.e("VTMB", "Cannot open native settings", e);
                synchronized (this) { settingsResult = new float[]{2}; }
            }
        });
    }

    public synchronized float[] takeGameSettingsResult() {
        float[] result = settingsResult;
        settingsResult = null;
        return result;
    }

    @Override protected void onDestroy() {
        if (gameSettings != null) gameSettings.dismiss();
        super.onDestroy();
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "openbl_vtmb" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // The manifest already says sensorLandscape; this pins it before any
        // window exists, so SDL's own orientation logic (SDLActivity reads the
        // manifest and re-applies it) starts from the same answer.
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        super.onCreate(savedInstanceState);
    }

    @Override
    protected void resumeNativeThread() {
        if (nativeStarted) {
            super.resumeNativeThread();
            return;
        }
        if (savedGameDir() != null) {
            startNative();
            return;
        }
        if (!pickerShowing) {
            showFolderPicker();
        }
    }

    private void startNative() {
        if (nativeStarted) {
            return;
        }
        nativeStarted = true;
        pickerShowing = false;
        if (directoryDialog != null) {
            directoryDialog.dismiss();
            directoryDialog = null;
        }
        super.resumeNativeThread();
    }

    private boolean hasAllFilesAccess() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return true;
        }
        return Environment.isExternalStorageManager();
    }

    private void showFolderPicker() {
        if (pickerShowing) {
            return;
        }
        if (!hasAllFilesAccess()) {
            pickerShowing = true;
            // The dark device-default dialog: the app's fullscreen theme left
            // the light variant white on white until a row was tapped.
            AlertDialog.Builder builder =
                    new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
            builder.setTitle("All-files access needed");
            builder.setMessage("To read the game folder on shared storage, allow all-files access for " + getString(R.string.app_name) + " in the next screen, then come back.");
            builder.setCancelable(false);
            builder.setPositiveButton("Open settings", new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface dialog, int which) {
                    try {
                        Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                Uri.parse("package:" + getPackageName()));
                        startActivity(intent);
                    } catch (Exception e) {
                        try {
                            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                        } catch (Exception ignored) {
                        }
                    }
                }
            });
            builder.setNegativeButton("Skip", new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface dialog, int which) {
                    startNative();
                }
            });
            builder.setOnDismissListener(new DialogInterface.OnDismissListener() {
                @Override
                public void onDismiss(DialogInterface dialog) {
                    pickerShowing = false;
                }
            });
            builder.show();
            return;
        }
        showDirectoryDialog(initialDir());
    }

    private File savedGameDir() {
        BufferedReader reader = null;
        try {
            reader = new BufferedReader(new InputStreamReader(new FileInputStream(new File(getFilesDir(), "gamedir.txt")), StandardCharsets.UTF_8));
            String line = reader.readLine();
            if (line != null) {
                File dir = new File(line.trim());
                if (dir.isDirectory() && hasGameContent(dir)) {
                    return dir;
                }
            }
        } catch (Exception ignored) {
        } finally {
            if (reader != null) {
                try {
                    reader.close();
                } catch (Exception ignored) {
                }
            }
        }
        return null;
    }

    private File initialDir() {
        File internal = new File(getFilesDir(), "gamedir.txt");
        if (internal.isFile()) {
            BufferedReader reader = null;
            try {
                reader = new BufferedReader(new InputStreamReader(new FileInputStream(internal), StandardCharsets.UTF_8));
                String line = reader.readLine();
                if (line != null) {
                    File dir = new File(line.trim());
                    if (dir.isDirectory()) {
                        return dir;
                    }
                }
            } catch (Exception ignored) {
            } finally {
                if (reader != null) {
                    try {
                        reader.close();
                    } catch (Exception ignored) {
                    }
                }
            }
        }
        File download = new File("/storage/emulated/0/Download");
        if (download.isDirectory()) {
            return download;
        }
        return new File("/storage/emulated/0");
    }

    private static boolean hasGameContent(File dir) {
        if (dir == null) {
            return false;
        }
        if (new File(dir, "pack000.vpk").isFile()) {
            return true;
        }
        return new File(new File(dir, "Vampire"), "pack000.vpk").isFile();
    }

    private void saveGameDir(File dir) {
        try {
            FileOutputStream out = new FileOutputStream(new File(getFilesDir(), "gamedir.txt"));
            try {
                out.write((dir.getAbsolutePath() + "\n").getBytes(StandardCharsets.UTF_8));
            } finally {
                out.close();
            }
        } catch (Exception e) {
            Toast.makeText(this, "Could not save gamedir.txt: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    private void showDirectoryDialog(final File dir) {
        if (directoryDialog != null) {
            directoryDialog.dismiss();
            directoryDialog = null;
        }
        currentDir = dir;
        pickerShowing = true;
        File[] files = dir.listFiles();
        List<String> names = new ArrayList<String>();
        if (files != null) {
            Arrays.sort(files, new Comparator<File>() {
                @Override
                public int compare(File a, File b) {
                    return a.getName().compareToIgnoreCase(b.getName());
                }
            });
            for (File file : files) {
                if (file.isDirectory()) {
                    names.add(file.getName());
                }
            }
        } else {
            Toast.makeText(this, "Cannot read " + dir.getAbsolutePath(), Toast.LENGTH_LONG).show();
        }
        final File parent = dir.getParentFile();
        if (parent != null) {
            names.add(0, "..");
        }
        // The picker's own rows: an icon and the name, on the dark dialog,
        // instead of the plain white text of the system list item.
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, R.layout.folder_picker_item, R.id.folder_name, names) {
            @Override
            public View getView(int position, View convertView, ViewGroup parentView) {
                View row = convertView;
                if (row == null) {
                    row = getLayoutInflater().inflate(R.layout.folder_picker_item, parentView, false);
                }
                final String name = names.get(position);
                final boolean up = name.equals("..");
                final TextView text = (TextView) row.findViewById(R.id.folder_name);
                text.setText(up ? getString(R.string.picker_up_label) : name);
                ((ImageView) row.findViewById(R.id.folder_icon)).setImageResource(
                        up ? R.drawable.picker_up_icon : R.drawable.picker_folder_icon);
                return row;
            }
        };
        AlertDialog.Builder builder =
                new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
        // The header carries the instruction and the path being browsed; the
        // dialog's own title would be one cramped, truncating line.
        final View header = getLayoutInflater().inflate(R.layout.folder_picker_title, null);
        ((TextView) header.findViewById(R.id.folder_path)).setText(dir.getAbsolutePath());
        builder.setCustomTitle(header);
        builder.setCancelable(false);
        builder.setAdapter(adapter, new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                String name = names.get(which);
                File next = name.equals("..") ? parent : new File(dir, name);
                if (next != null && next.isDirectory()) {
                    showDirectoryDialog(next);
                }
            }
        });
        builder.setPositiveButton("Select this folder", null);
        builder.setNegativeButton("Cancel", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                startNative();
            }
        });
        final AlertDialog dialog = builder.create();
        directoryDialog = dialog;
        dialog.setOnShowListener(new DialogInterface.OnShowListener() {
            @Override
            public void onShow(DialogInterface d) {
                Button button = dialog.getButton(AlertDialog.BUTTON_POSITIVE);
                button.setOnClickListener(new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        if (!hasGameContent(currentDir)) {
                            Toast.makeText(VTMBGameActivity.this,
                                    "No pack000.vpk here or in Vampire/. Open the Bloodlines folder first.",
                                    Toast.LENGTH_LONG).show();
                            return;
                        }
                        saveGameDir(currentDir);
                        startNative();
                    }
                });
            }
        });
        dialog.setOnDismissListener(new DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(DialogInterface d) {
                if (directoryDialog == d) {
                    directoryDialog = null;
                    pickerShowing = false;
                }
            }
        });
        dialog.show();
    }
}
