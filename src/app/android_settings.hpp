#pragma once

#ifdef __ANDROID__
#include "openbl/ui/options_dialog.hpp"
#include <SDL3/SDL_system.h>
#include <jni.h>
#include <algorithm>
#include <cstdio>
#include <sstream>

namespace openbl::app {

// UI-thread widgets edit a Java-side draft. Only the game thread touches the
// engine's OptionsDialog; results are handed over by a synchronized mailbox.
class AndroidSettings {
public:
    bool active() const { return active_; }
    bool open(ui::OptionsDialog& dialog, float aspect = 2.f) {
        auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!env || !activity) return false;
        const auto cls = env->GetObjectClass(activity);
        const auto method = env->GetMethodID(cls, "showGameSettings", "(Ljava/lang/String;)V");
        std::ostringstream json;
        json << "{\"aspect\":" << aspect << ",\"buttons\":[";
        for (std::size_t i = 0; i < game::kTouchButtons.size(); ++i) {
            if (i) json << ',';
            const auto& d = game::kTouchButtons[i];
            const auto b = game::place_touch_button(i, {}, aspect);
            json << "{\"id\":" << 1000 + i * 4 << ",\"label\":" << quote(d.label)
                 << ",\"x\":" << b.x / aspect << ",\"y\":" << b.y << ",\"radius\":" << b.radius << '}';
        }
        json << "],\"fields\":[";
        bool first = true;
        for (const auto& c : dialog.mobile_controls()) {
            if (!first) json << ',';
            first = false;
            json << "{\"id\":" << c.id << ",\"tab\":" << static_cast<int>(c.tab)
                 << ",\"kind\":" << static_cast<int>(c.kind) << ",\"label\":" << quote(c.label)
                 << ",\"value\":" << c.value << ",\"lo\":" << c.lo << ",\"hi\":" << c.hi
                 << ",\"preset\":" << (c.preset ? "true" : "false")
                 << ",\"layout\":" << (c.layout ? "true" : "false") << ",\"choices\":[";
            for (std::size_t i = 0; i < c.choices.size(); ++i) {
                if (i) json << ',';
                json << quote(c.choices[i]);
            }
            json << "]}";
        }
        json << "],\"presets\":[";
        const auto presets = dialog.mobile_presets();
        for (std::size_t p = 0; p < presets.size(); ++p) {
            if (p) json << ',';
            json << '[';
            for (std::size_t i = 0; i < presets[p].size(); ++i) {
                if (i) json << ',';
                json << '[' << presets[p][i].first << ',' << presets[p][i].second << ']';
            }
            json << ']';
        }
        json << "]}";
        const auto text = env->NewStringUTF(json.str().c_str());
        if (method && text) env->CallVoidMethod(activity, method, text);
        active_ = method && text && !env->ExceptionCheck();
        if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
        if (text) env->DeleteLocalRef(text);
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return active_;
    }

    // 1: Apply, 2: Cancel, 3: physical-keyboard editor (keep draft).
    int poll(ui::OptionsDialog& dialog) {
        if (!active_) return 0;
        auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!env || !activity) return 0;
        auto cls = env->GetObjectClass(activity);
        auto method = env->GetMethodID(cls, "takeGameSettingsResult", "()[F");
        auto array = method ? static_cast<jfloatArray>(env->CallObjectMethod(activity, method)) : nullptr;
        int action = 0;
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe(); env->ExceptionClear(); action = 2;
        } else if (array) {
            std::vector<jfloat> values(static_cast<std::size_t>(env->GetArrayLength(array)));
            env->GetFloatArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
            if (!values.empty()) action = static_cast<int>(values[0]);
            if (action == 1 || action == 3) {
                // Presets first; explicit individual tweaks win regardless of row order.
                const auto fields = dialog.mobile_controls();
                for (const auto& c : fields) if (c.preset) {
                    for (std::size_t i = 1; i + 1 < values.size(); i += 2)
                        if (values[i] == c.id) dialog.mobile_set(c.id, values[i + 1]);
                }
                for (std::size_t i = 1; i + 1 < values.size(); i += 2) {
                    const int id = static_cast<int>(values[i]);
                    const auto at = std::find_if(fields.begin(), fields.end(), [&](const auto& c) { return c.id == id; });
                    if (at != fields.end() && !at->preset) dialog.mobile_set(id, values[i + 1]);
                }
            }
        }
        if (array) env->DeleteLocalRef(array);
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        if (action) active_ = false;
        return action;
    }

private:
    static std::string quote(const std::string& text) {
        std::string out = "\"";
        for (unsigned char c : text) {
            if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
            else if (c < 32 || c >= 127) {
                // Game localization is Windows-1252, not UTF-8. JSON escapes keep JNI valid.
                char escaped[7];
                std::snprintf(escaped, sizeof escaped, "\\u%04x", static_cast<unsigned>(c));
                out += escaped;
            } else out += static_cast<char>(c);
        }
        return out + '"';
    }
    bool active_ = false;
};
} // namespace openbl::app
#endif
