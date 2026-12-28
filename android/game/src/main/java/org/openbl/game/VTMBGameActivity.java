package org.openbl.game;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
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

    @Override
    protected String[] getLibraries() {
        return new String[] { "openbl_game" };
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
            // An explicit light dialog theme: the app's NoTitleBar.Fullscreen
            // theme left the dialog white on white until a row was tapped.
            AlertDialog.Builder builder =
                    new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Light_Dialog_Alert);
            builder.setTitle("All-files access needed");
            builder.setMessage("To read the game folder on shared storage, allow all-files access for VTMBRemastered in the next screen, then come back.");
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
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, android.R.layout.simple_list_item_1, names);
        AlertDialog.Builder builder =
                new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Light_Dialog_Alert);
        builder.setTitle(dir.getAbsolutePath());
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
