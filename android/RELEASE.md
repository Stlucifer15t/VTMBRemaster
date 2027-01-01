**VTMBRemastered for Android** runs *Vampire: The Masquerade – Bloodlines* on your phone using the files from your own PC copy. This unofficial community port is a work in progress. The APK contains the engine only.

### Install or update

1. Download **`game-release.apk`** from Assets. It is the signed, non-debuggable build for **64-bit ARM phones running Android 8.0 or newer**. If you already use a build from this signing key, choose **Update** to keep your saves, settings and button layout. Leave your data in place if Android rejects an update.
2. For a first install, copy the game folder to shared storage. Open VTMBRemastered, allow file access when prompted and choose the folder containing `Vampire/pack000.vpk` or the `Vampire` folder itself. Keep any installed mods alongside `Vampire`.
3. Start with **OpenGL ES**. The game uses GLES 3.1 shaders and requires `GL_OES_sample_variables` for props. Vulkan is optional and depends on driver support.

### What's changed

- **Crosshair:** Automatic keeps the weapon's sights and draws an outlined dot when the weapon or its art provides none, including fists and most melee weapons. In **Options → Gameplay**, choose **Crosshair shape** (Automatic, Dot, Plus, Dash, Ring, X or Off) and **Crosshair color** (Automatic, White, Red, Green, Cyan, Gold or Magenta), then tap **Apply**. These settings leave third-person aim and weapon accuracy unchanged.
- **Touch selection:** Weapons and Disciplines now open separate wheels. The wheels read your installed HUD and inventory art and show names, learned levels, quantities and the current selection. Choose directly from your available items without setting up shortcuts first.
- **Display and controls:** Fullscreen Settings and the layout editor account for camera cutouts. The FPS counter moves clear of gameplay buttons and hides in Settings. Resolution choices, graphics presets and the 256 MiB default texture cache are retained.
- **Rendering and loading:** The Mali-G52 can use a lighter world shader for eligible single-sample views without dynamic lights or lamp shadows. The engine skips zero-contribution stealth light checks and rejects distant flat surfaces earlier for impact decals. Native library packaging supports 16 KB page alignment.

### Touch guide

| Action | How to use it |
| --- | --- |
| Move and look | Drag on the left to move. Swipe on the right to turn. Adjust swipe sensitivity under **Options → Touch controls**. |
| Weapons | Tap **Weapons**, then a weapon to equip it. Fists are available when your character can use them. |
| Skills and blood | Tap **Disciplines**, select a power or blood pack, then tap **Cast** to use it. Choosing a power spends no blood. When Cast says **End**, tap it to stop the active discipline. |
| Pills | Tap an owned pill or prescription bottle in **Disciplines** to inspect it in Inventory. The standard bottles have no drinking or healing action. |
| Browse and bind | Use **Next** and **Previous** for more choices. **Shortcuts** edits a numbered key for that category. **Close** or tap outside the wheel to cancel. |
| Double-click to skip | **Double-tap** a dismissible hint once the prompt appears. In supported opening theatre scenes, double-tap the **top-right skip control** or hold it for one second. Each skip advances the current segment. Dialogue replies still use a single tap. |
| Customize the HUD | Tap **Edit** during play, drag a button, pinch to resize, adjust opacity and tap **Save**. **Cancel** discards edits. |
| Computers and saves | Tap the terminal input area or **Keyboard** to type. **Hack** is available at eligible password prompts. Pause for **Quick Save** or **Quick Load** when available. |

### Testing and feedback

Gameplay on the earlier **v3005** rendering build was measured on one TECNO CK6 (Android 14, Mali-G52 MC2) at 1200 × 540: **29.1 FPS** in the Asylum, **21.0 FPS** on Santa Monica streets and **29.8 FPS** during dialogue. First visits to large maps can take time. The new controls still need hands-on feedback. Performance on other GPUs and Vulkan remains unverified.

For a bug report, include the version, phone, Android version, renderer, resolution, location and steps to reproduce. Relevant log lines are in `Download/VTMBRemastered/log.txt` when shared storage is writable. Remove personal paths before posting.
