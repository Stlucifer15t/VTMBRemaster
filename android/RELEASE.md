**VTMBRemastered for Android** runs *Vampire: The Masquerade – Bloodlines* on your phone using the files from your own PC copy. This unofficial community port is a work in progress. The APK contains the engine only.

### Install or update

1. Download **`game-release.apk`** from Assets. It is the signed, non-debuggable build for **64-bit ARM phones running Android 8.0 or newer**. If you already use a build from this signing key, choose **Update** to keep your saves, settings and button layout. Leave your data in place if Android rejects an update.
2. For a first install, copy the game folder to shared storage. Open VTMBRemastered, allow file access when prompted and choose the folder containing `Vampire/pack000.vpk` or the `Vampire` folder itself. Keep any installed mods alongside `Vampire`.
3. Start with **OpenGL ES**. The game uses GLES 3.1 shaders and requires `GL_OES_sample_variables` for props. Vulkan is optional and depends on driver support.

### What's changed

- **Ocean House basement:** A thrown object could pin the crouched player beside the breakable wall. You can now step out of a loose prop that has landed partly inside you. The impact still deals damage, and walls and other obstacles still block movement.
- **Crouch:** Each tap sends one stance change. The HUD follows your character's actual stance, including when a low ceiling prevents you from standing.
- **Weapons:** The pistol opens a list with the game's inventory pictures, weapon names, an equipped marker and ammunition counts. Larger inventories use two columns and additional pages.
- **Disciplines:** The red ankh shows learned powers and carried blood packs. Medicine stays in Inventory. Both selectors open directly without shortcut editing. Existing keyboard bindings and custom HUD layouts are preserved.
- **Rendering:** The Mali-G52 can skip dynamic lighting calculations for terrain and walls outside the lights' reach, and for eligible reflections and refractions in the sewers. The renderer also skips offscreen sprites and groups adjacent grass and ground detail draws. Resolution, texture quality, water effects and the 256 MiB default texture cache are unchanged.

### Touch guide

| Action | How to use it |
| --- | --- |
| Move and look | Drag on the left to move. Swipe on the right to turn. Adjust swipe sensitivity under **Options → Touch controls**. |
| Crouch | Tap **Crouch** to sneak. Tap again in open space to stand. In the Ocean House basement, stay crouched until you are through the gap. |
| Weapons | Tap the **pistol**, then tap a weapon's picture or name to equip it. Gun counts show **loaded / reserve**. Fists are available when your character can use them. |
| Skills and blood | Tap the **red ankh** to open **Disciplines**. Select a power or blood pack, then tap the **bat** (**Cast**) to use it. Selecting spends no blood. When Cast says **End**, tap it to stop the active discipline. |
| Browse | Use **Next** and **Previous** for more choices. Tap **Close** or tap outside the selector to cancel. |
| Crosshair | Under **Options → Gameplay**, choose **Crosshair shape** (Automatic, Dot, Plus, Dash, Ring, X or Off) and **Crosshair color** (Automatic, White, Red, Green, Cyan, Gold or Magenta). Tap **Apply**. Automatic uses the weapon's sight or an outlined dot if one is missing. |
| Double-click to skip | **Double-tap** a dismissible hint once the prompt appears. In supported opening theatre scenes, double-tap the **top-right skip control** or hold it for one second. Each skip advances the current segment. Dialogue replies still use a single tap. |
| Customize the HUD | Tap the **pencil** near Pause during play, drag a button, pinch to resize, adjust opacity and tap **Save**. **Cancel** discards edits. |
| Computers and saves | Tap the terminal input area or **Keyboard** to type. **Hack** is available at eligible password prompts. Pause for **Quick Save** or **Quick Load** when available. |

### Testing and feedback

The basement collision was reproduced in a simulation using the Unofficial Patch map. Offscreen tests on one TECNO CK6 (Android 14, Mali-G52 MC2) compared the old and new lighting paths at 1200 × 540. The isolated tests showed less rendering work. Gameplay FPS on this update, other GPUs and Vulkan still need confirmation. First visits to large maps can take time.

For a bug report, include the version, phone, Android version, renderer, resolution, location and steps to reproduce. Relevant log lines are in `Download/VTMBRemastered/log.txt` when shared storage is writable. Remove personal paths before posting.
