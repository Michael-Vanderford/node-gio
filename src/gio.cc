// /home/michael/source/repos/sfm2/src/gio/src/gio2.cc
// Disable node-addon-api C++ exceptions before including <napi.h>
#define NAPI_DISABLE_CPP_EXCEPTIONS

#include <napi.h>
#include <gio/gio.h>
#include <glib.h> // Ensure GLib types like gpointer and gboolean are recognized
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <set>
#include <unordered_map>
#include <string_view>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>

// #if defined(__has_include)
// # if __has_include(<libtracker-sparql/tracker-sparql.h>)
// #  include <libtracker-sparql/tracker-sparql.h>
// #  define HAVE_TRACKER_LIB 1
// # elif __has_include(<tracker-sparql.h>)
// #  include <tracker-sparql.h>
// #  define HAVE_TRACKER_LIB 1
// # elif __has_include(<tinysparql.h>)
// #  include <tinysparql.h>
// #  define HAVE_TRACKER_LIB 1
// # else
// #  define HAVE_TRACKER_LIB 0
// # endif
// #else
// # define HAVE_TRACKER_LIB 0
// #endif

using namespace Napi;

static const char* FILE_INFO_ATTRIBUTES =
    G_FILE_ATTRIBUTE_STANDARD_NAME ","
    G_FILE_ATTRIBUTE_STANDARD_DISPLAY_NAME ","
    G_FILE_ATTRIBUTE_STANDARD_TYPE ","
    G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN ","
    G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE ","
    G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK ","
    G_FILE_ATTRIBUTE_STANDARD_SIZE ","
    G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE ","
    G_FILE_ATTRIBUTE_ACCESS_CAN_READ ","
    G_FILE_ATTRIBUTE_ACCESS_CAN_EXECUTE ","
    G_FILE_ATTRIBUTE_FILESYSTEM_TYPE ","
    G_FILE_ATTRIBUTE_OWNER_USER ","
    G_FILE_ATTRIBUTE_OWNER_GROUP ","
    G_FILE_ATTRIBUTE_UNIX_MODE ","
    G_FILE_ATTRIBUTE_TIME_MODIFIED ","
    G_FILE_ATTRIBUTE_TIME_ACCESS ","
    G_FILE_ATTRIBUTE_TIME_CREATED;

static std::unordered_map<std::string, std::string> icon_path_cache;
static std::unordered_map<std::string, std::string> icon_data_url_cache;

static std::string cached_icon_theme = "hicolor";
static gint64 cached_icon_theme_checked_usec = 0;

static std::vector<std::string> fast_icon_sizes = {
    "scalable", "symbolic", "16x16", "22x22", "24x24", "32x32", "48x48", "64x64",
    "96x96", "128x128", "256x256", "512x512", "16@2x", "22@2x", "16@3x", "22@3x",
    "scalable@2x", "scalable@3x"
};

static std::vector<std::string> fast_icon_contexts = {
    "mimetypes", "mime", "apps", "applications", "places", "status", "actions",
    "devices", "categories", "emblems", "panel"
};

static std::vector<std::string> fast_icon_exts = { ".svg", ".png", ".xpm" };

static bool has_icon_extension(const std::string& filename) {
    return g_str_has_suffix(filename.c_str(), ".png") ||
           g_str_has_suffix(filename.c_str(), ".svg") ||
           g_str_has_suffix(filename.c_str(), ".xpm");
}

static bool icon_name_matches_file(const std::string& filename, const std::string& icon_name) {
    if (!has_icon_extension(filename)) {
        return false;
    }

    size_t dot_pos = filename.find_last_of('.');
    if (dot_pos == std::string::npos) {
        return false;
    }

    return filename.substr(0, dot_pos) == icon_name;
}

static std::string find_icon_path_recursive(const std::string& root_dir, const std::string& icon_name, int depth, int* visited_dirs) {
    if (depth > 8 || visited_dirs == nullptr || *visited_dirs > 6000) {
        return "";
    }

    GError* dir_error = nullptr;
    GDir* dir = g_dir_open(root_dir.c_str(), 0, &dir_error);
    if (dir == nullptr) {
        if (dir_error != nullptr) {
            g_error_free(dir_error);
        }
        return "";
    }

    (*visited_dirs)++;
    const gchar* entry_name = nullptr;
    while ((entry_name = g_dir_read_name(dir)) != nullptr) {
        std::string entry(entry_name);
        std::string full_path = root_dir + "/" + entry;

        if (g_file_test(full_path.c_str(), G_FILE_TEST_IS_DIR)) {
            if (g_file_test(full_path.c_str(), G_FILE_TEST_IS_SYMLINK)) {
                continue;
            }

            std::string nested = find_icon_path_recursive(full_path, icon_name, depth + 1, visited_dirs);
            if (!nested.empty()) {
                g_dir_close(dir);
                return nested;
            }
            continue;
        }

        if (icon_name_matches_file(entry, icon_name)) {
            g_dir_close(dir);
            return full_path;
        }
    }

    g_dir_close(dir);
    return "";
}

static std::string find_icon_in_theme_fast(const std::vector<std::string>& theme_roots, const std::string& icon_name) {
    if (icon_name.empty()) {
        return "";
    }

    for (const auto& root : theme_roots) {
        if (!g_file_test(root.c_str(), G_FILE_TEST_IS_DIR)) {
            continue;
        }

        // Direct checks in common icon directories to avoid expensive recursive scans.
        for (const auto& size : fast_icon_sizes) {
            for (const auto& context : fast_icon_contexts) {
                for (const auto& ext : fast_icon_exts) {
                    std::string candidate1 = root + "/" + size + "/" + context + "/" + icon_name + ext;
                    if (g_file_test(candidate1.c_str(), G_FILE_TEST_IS_REGULAR)) {
                        return candidate1;
                    }

                    std::string candidate2 = root + "/" + context + "/" + size + "/" + icon_name + ext;
                    if (g_file_test(candidate2.c_str(), G_FILE_TEST_IS_REGULAR)) {
                        return candidate2;
                    }
                }
            }
        }

        for (const auto& context : fast_icon_contexts) {
            for (const auto& ext : fast_icon_exts) {
                std::string candidate = root + "/" + context + "/" + icon_name + ext;
                if (g_file_test(candidate.c_str(), G_FILE_TEST_IS_REGULAR)) {
                    return candidate;
                }
            }
        }
    }

    return "";
}

// Read the user's active icon theme name from GSettings (GNOME) or fall back to "hicolor"
static std::string get_current_icon_theme() {
    // GSettings round-trips are relatively expensive; reuse for short bursts.
    gint64 now_usec = g_get_monotonic_time();
    if ((now_usec - cached_icon_theme_checked_usec) < 2000000 && !cached_icon_theme.empty()) {
        return cached_icon_theme;
    }

    std::string result = "hicolor";

    GSettingsSchemaSource* schema_source = g_settings_schema_source_get_default();
    if (schema_source == nullptr) {
        return result;
    }

    GSettingsSchema* schema = g_settings_schema_source_lookup(
        schema_source, "org.gnome.desktop.interface", TRUE);
    if (schema == nullptr) {
        return result;
    }
    g_settings_schema_unref(schema);

    GSettings* settings = g_settings_new("org.gnome.desktop.interface");
    if (settings == nullptr) {
        return result;
    }

    gchar* theme_name = g_settings_get_string(settings, "icon-theme");
    g_object_unref(settings);

    if (theme_name != nullptr && theme_name[0] != '\0') {
        result = theme_name;
    }
    if (theme_name) g_free(theme_name);

    cached_icon_theme = result;
    cached_icon_theme_checked_usec = now_usec;

    return result;
}

// Parse a theme's index.theme to retrieve its parent theme names (Inherits= field)
static std::vector<std::string> get_theme_parents(const std::string& theme_name) {
    std::vector<std::string> parents;
    const char* home = g_get_home_dir();

    std::vector<std::string> index_paths;
    if (home != nullptr && home[0] != '\0') {
        index_paths.emplace_back(std::string(home) + "/.local/share/icons/" + theme_name + "/index.theme");
        index_paths.emplace_back(std::string(home) + "/.icons/" + theme_name + "/index.theme");
    }
    index_paths.emplace_back("/usr/share/icons/" + theme_name + "/index.theme");
    index_paths.emplace_back("/usr/local/share/icons/" + theme_name + "/index.theme");

    for (const auto& index_path : index_paths) {
        if (!g_file_test(index_path.c_str(), G_FILE_TEST_IS_REGULAR)) {
            continue;
        }

        GKeyFile* key_file = g_key_file_new();
        GError* err = nullptr;
        if (g_key_file_load_from_file(key_file, index_path.c_str(), G_KEY_FILE_NONE, &err)) {
            gchar* inherits = g_key_file_get_string(key_file, "Icon Theme", "Inherits", nullptr);
            if (inherits != nullptr) {
                gchar** parts = g_strsplit(inherits, ",", -1);
                for (int i = 0; parts[i] != nullptr; i++) {
                    gchar* trimmed = g_strstrip(parts[i]);
                    if (trimmed != nullptr && trimmed[0] != '\0') {
                        parents.emplace_back(trimmed);
                    }
                }
                g_strfreev(parts);
                g_free(inherits);
            }
        }
        if (err) g_error_free(err);
        g_key_file_free(key_file);

        if (!parents.empty()) {
            break;
        }
    }

    return parents;
}

// Search for an icon within a specific named theme directory, following Inherits chain
static std::string find_icon_in_theme(const std::string& theme_name,
                                      const std::string& icon_name,
                                      std::set<std::string>& visited_themes) {
    if (theme_name.empty() || visited_themes.count(theme_name)) {
        return "";
    }
    visited_themes.insert(theme_name);

    const char* home = g_get_home_dir();
    std::vector<std::string> theme_roots;
    if (home != nullptr && home[0] != '\0') {
        theme_roots.emplace_back(std::string(home) + "/.local/share/icons/" + theme_name);
        theme_roots.emplace_back(std::string(home) + "/.icons/" + theme_name);
    }
    theme_roots.emplace_back("/usr/share/icons/" + theme_name);
    theme_roots.emplace_back("/usr/local/share/icons/" + theme_name);

    std::string fast_found = find_icon_in_theme_fast(theme_roots, icon_name);
    if (!fast_found.empty()) {
        return fast_found;
    }

    for (const auto& theme_root : theme_roots) {
        if (!g_file_test(theme_root.c_str(), G_FILE_TEST_IS_DIR)) {
            continue;
        }
        int visited_dirs = 0;
        std::string found = find_icon_path_recursive(theme_root, icon_name, 0, &visited_dirs);
        if (!found.empty()) {
            return found;
        }
    }

    // Follow theme inheritance chain
    std::vector<std::string> parents = get_theme_parents(theme_name);
    for (const auto& parent : parents) {
        std::string found = find_icon_in_theme(parent, icon_name, visited_themes);
        if (!found.empty()) {
            return found;
        }
    }

    return "";
}

static std::string resolve_themed_icon_to_path(const std::string& icon_name) {
    if (icon_name.empty()) {
        return "";
    }

    std::string current_theme = get_current_icon_theme();
    std::string cache_key = current_theme + "|" + icon_name;

    // Cap cache size to prevent unbounded growth from deep filesystem walks
    if (icon_path_cache.size() < 500) {
        auto cache_it = icon_path_cache.find(cache_key);
        if (cache_it != icon_path_cache.end()) {
            return cache_it->second;
        }
    } else {
        icon_path_cache.clear();
    }

    std::set<std::string> visited_themes;

    // Search the active theme and its inheritance chain first
    std::string found = find_icon_in_theme(current_theme, icon_name, visited_themes);

    // Fall back to hicolor (the universal base theme) if not already visited
    if (found.empty() && !visited_themes.count("hicolor")) {
        found = find_icon_in_theme("hicolor", icon_name, visited_themes);
    }

    // Fall back to /usr/share/pixmaps as a last resort
    if (found.empty()) {
        std::vector<std::string> pixmap_candidates = {
            "/usr/share/pixmaps/" + icon_name + ".png",
            "/usr/share/pixmaps/" + icon_name + ".svg",
            "/usr/share/pixmaps/" + icon_name + ".xpm"
        };
        for (const auto& candidate : pixmap_candidates) {
            if (g_file_test(candidate.c_str(), G_FILE_TEST_IS_REGULAR)) {
                found = candidate;
                break;
            }
        }
    }

    icon_path_cache[cache_key] = found;
    return found;
}

static std::string resolve_icon_path_from_gicon(GIcon* icon) {
    if (icon == nullptr) {
        return "";
    }

    if (G_IS_FILE_ICON(icon)) {
        GFile* file = g_file_icon_get_file(G_FILE_ICON(icon));
        if (file != nullptr) {
            char* path = g_file_get_path(file);
            std::string result = path ? path : "";
            if (path) g_free(path);
            return result;
        }
    }

    if (G_IS_THEMED_ICON(icon)) {
        const gchar* const* names = g_themed_icon_get_names(G_THEMED_ICON(icon));
        for (uint32_t i = 0; names != nullptr && names[i] != nullptr; i++) {
            std::string found = resolve_themed_icon_to_path(names[i]);
            if (!found.empty()) {
                return found;
            }
        }
    }

    if (G_IS_EMBLEMED_ICON(icon)) {
        GIcon* base_icon = g_emblemed_icon_get_icon(G_EMBLEMED_ICON(icon));
        return resolve_icon_path_from_gicon(base_icon);
    }

    char* icon_str = g_icon_to_string(icon);
    if (icon_str != nullptr) {
        std::string icon_string(icon_str);
        g_free(icon_str);

        if (g_str_has_prefix(icon_string.c_str(), "file://")) {
            GFile* file_icon = g_file_new_for_uri(icon_string.c_str());
            char* path = g_file_get_path(file_icon);
            std::string result = path ? path : "";
            if (path) g_free(path);
            g_object_unref(file_icon);
            return result;
        }
    }

    return "";
}

class gio {

    private:

    public:

        // static thread_local goffset bytes_copied;
        // static thread_local goffset bytes_copied0;

        static void
        progress_callback(goffset current_num_bytes,
                        goffset total_bytes,
                        gpointer user_data) {

            if (user_data == NULL) {
                printf("User data is NULL\n");
                return;
            }

            Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
            Napi::Env env = callbackRef->Env();
            Napi::HandleScope scope(env);

            // Preserve original behavior: compute delta bytes based on external globals
            // bytes_copied = current_num_bytes - bytes_copied0;
            // bytes_copied0 = current_num_bytes;

            Napi::Object dataObj = Napi::Object::New(env);
            dataObj.Set("current_num_bytes", Napi::Number::New(env, static_cast<double>(current_num_bytes)));
            // dataObj.Set("bytes_copied", Napi::Number::New(env, static_cast<double>(bytes_copied)));
            dataObj.Set("total_bytes", Napi::Number::New(env, static_cast<double>(total_bytes)));

            Napi::Function cb = callbackRef->Value();
            cb.MakeCallback(env.Global(), { env.Null(), dataObj });
        }


};

struct DeleteAsyncData {
    Napi::ThreadSafeFunction tsfn;
    GCancellable* cancellable;
    GFile* file;
};

struct CopyAsyncData {
    Napi::ThreadSafeFunction tsfn;
    GCancellable* cancellable;
    GFile* src;
    GFile* dest;
    goffset last_num_bytes;
};

struct CopyAsyncEvent {
    bool is_error;
    bool completed;
    goffset current_num_bytes;
    goffset bytes_copied;
    goffset total_bytes;
    std::string error_message;
};

struct DeleteAsyncEvent {
    bool is_error;
    std::string error_message;
};

void cp_async_progress_callback(goffset current_num_bytes,
                                goffset total_bytes,
                                gpointer user_data) {
    CopyAsyncData* data = static_cast<CopyAsyncData*>(user_data);
    if (data == nullptr) {
        return;
    }

    CopyAsyncEvent* event = new CopyAsyncEvent();
    event->is_error = false;
    event->completed = false;
    event->current_num_bytes = current_num_bytes;
    event->bytes_copied = current_num_bytes - data->last_num_bytes;
    event->total_bytes = total_bytes;

    data->last_num_bytes = current_num_bytes;
    napi_status status = data->tsfn.BlockingCall(event, [](Napi::Env env, Napi::Function jsCallback, CopyAsyncEvent* eventData) {
        Napi::Object dataObj = Napi::Object::New(env);
        dataObj.Set("current_num_bytes", Napi::Number::New(env, static_cast<double>(eventData->current_num_bytes)));
        dataObj.Set("bytes_copied", Napi::Number::New(env, static_cast<double>(eventData->bytes_copied)));
        dataObj.Set("total_bytes", Napi::Number::New(env, static_cast<double>(eventData->total_bytes)));
        jsCallback.Call({ env.Null(), dataObj });
        delete eventData;
    });

    if (status != napi_ok) {
        delete event;
    }
}

void cp_async_callback(GObject* source_object, GAsyncResult* res, gpointer user_data) {
    CopyAsyncData* data = static_cast<CopyAsyncData*>(user_data);
    if (data == nullptr) {
        return;
    }

    CopyAsyncEvent* event = new CopyAsyncEvent();

    GError* error = nullptr;
    gboolean result = g_file_copy_finish(G_FILE(source_object), res, &error);

    if (!result) {
        event->is_error = true;
        event->completed = false;
        event->current_num_bytes = 0;
        event->bytes_copied = 0;
        event->total_bytes = 0;
        event->error_message = error && error->message ? error->message : "Error copying file";
        if (error != nullptr) g_error_free(error);
    } else {
        event->is_error = false;
        event->completed = true;
        event->current_num_bytes = 0;
        event->bytes_copied = 0;
        event->total_bytes = 0;
    }

    napi_status status = data->tsfn.BlockingCall(event, [](Napi::Env env, Napi::Function jsCallback, CopyAsyncEvent* eventData) {
        if (eventData->is_error) {
            jsCallback.Call({ Napi::String::New(env, eventData->error_message) });
        } else {
            Napi::Object dataObj = Napi::Object::New(env);
            dataObj.Set("current_num_bytes", Napi::Number::New(env, static_cast<double>(eventData->current_num_bytes)));
            dataObj.Set("bytes_copied", Napi::Number::New(env, static_cast<double>(eventData->bytes_copied)));
            dataObj.Set("total_bytes", Napi::Number::New(env, static_cast<double>(eventData->total_bytes)));
            dataObj.Set("completed", Napi::Boolean::New(env, eventData->completed));
            jsCallback.Call({ env.Null(), dataObj });
        }
        delete eventData;
    });

    if (status != napi_ok) {
        delete event;
    }

    data->tsfn.Release();
    if (data->cancellable != nullptr) g_object_unref(data->cancellable);
    if (data->src != nullptr) g_object_unref(data->src);
    if (data->dest != nullptr) g_object_unref(data->dest);
    delete data;
}

void rm_async_callback(GObject* source_object, GAsyncResult* res, gpointer user_data) {
    DeleteAsyncData* data = static_cast<DeleteAsyncData*>(user_data);
    if (data == nullptr) {
        return;
    }

    DeleteAsyncEvent* event = new DeleteAsyncEvent();

    GError* error = nullptr;
    gboolean result = g_file_delete_finish(G_FILE(source_object), res, &error);

    if (!result) {
        event->is_error = true;
        event->error_message = error && error->message ? error->message : "Failed to delete file";
        if (error != nullptr) g_error_free(error);
    } else {
        event->is_error = false;
    }

    napi_status status = data->tsfn.BlockingCall(event, [](Napi::Env env, Napi::Function jsCallback, DeleteAsyncEvent* eventData) {
        if (eventData->is_error) {
            jsCallback.Call({ Napi::String::New(env, eventData->error_message) });
        } else {
            jsCallback.Call({ env.Null(), Napi::Boolean::New(env, true) });
        }
        delete eventData;
    });

    if (status != napi_ok) {
        delete event;
    }

    data->tsfn.Release();
    if (data->cancellable != nullptr) g_object_unref(data->cancellable);
    if (data->file != nullptr) g_object_unref(data->file);
    delete data;
}

// List files
Value ls(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[1].IsFunction()) {
        TypeError::New(env, "Wrong arguments. Expected callback function.").ThrowAsJavaScriptException();
        return env.Null();
    }

    Napi::Function callback = info[1].As<Function>();

    if (!info[0].IsString()) {
        TypeError::New(env, "First argument must be a string path/uri").ThrowAsJavaScriptException();
        return env.Null();
    }

    GError* error = nullptr;

    std::string sourceFile = info[0].As<String>().Utf8Value();

    // Create GFile for path or URI
    GFile* src = nullptr;
    char* scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (scheme != nullptr) {
        g_free(scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    guint index = 0;
    GFileEnumerator* enumerator = g_file_enumerate_children(src,
                                                            FILE_INFO_ATTRIBUTES,
                                                            G_FILE_QUERY_INFO_NONE,
                                                            NULL,
                                                            &error);
    if (enumerator == NULL) {
        if (error != NULL) {
            std::string msg = error->message ? error->message : "Unknown error";
            g_error_free(error);
            g_object_unref(src);
            callback.MakeCallback(env.Global(), { String::New(env, msg), env.Null() });
            return env.Undefined();
        } else {
            g_object_unref(src);
            callback.MakeCallback(env.Global(), { String::New(env, "Unknown error occurred"), env.Null() });
            return env.Undefined();
        }
    }

    if (error != NULL) {
        std::string msg = error->message ? error->message : "Unknown error";
        g_error_free(error);
        g_object_unref(src);
        callback.MakeCallback(env.Global(), { String::New(env, msg), env.Null() });
        return env.Undefined();
    }

    Array resultArray = Array::New(env);

    GFileInfo* file_info = NULL;
    while ((file_info = g_file_enumerator_next_file(enumerator, NULL, &error)) != NULL) {

        const char* filename = g_file_info_get_name(file_info);
        const char* display_name = g_file_info_get_display_name(file_info);

        GFile* file = g_file_get_child(src, filename);
        const char* href = g_file_get_path(file);
        GFile* parent = g_file_get_parent(file);
        const char* location = g_file_get_path(parent);

        gboolean is_hidden = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN)) {
            is_hidden = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN);
        }
        gboolean is_directory = g_file_info_get_file_type(file_info) == G_FILE_TYPE_DIRECTORY;

        const char* mimetype = nullptr;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE)) {
            mimetype = g_file_info_get_content_type(file_info);
        }

        gboolean is_symlink = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK)) {
            is_symlink = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK);
        }

        gboolean is_writeable = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE)) {
            is_writeable = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE);
        }

        gboolean is_readable = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ)) {
            is_readable = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ);
        }

        const char* fs_type = nullptr;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_TYPE)) {
            fs_type = g_file_info_get_attribute_string(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_TYPE);
        }
        std::string filesystem = fs_type ? fs_type : "unknown";

        Object fileObj = Object::New(env);
        fileObj.Set("name", String::New(env, filename ? filename : ""));
        fileObj.Set("display_name", String::New(env, display_name ? display_name : ""));
        fileObj.Set("href", String::New(env, href ? href : ""));
        fileObj.Set("location", String::New(env, location ? location : ""));
        fileObj.Set("is_dir", Boolean::New(env, is_directory));
        fileObj.Set("is_hidden", Boolean::New(env, is_hidden));
        fileObj.Set("is_readable", Boolean::New(env, is_readable));
        fileObj.Set("is_writable", Boolean::New(env, is_writeable));
        fileObj.Set("is_symlink", Boolean::New(env, is_symlink));
        fileObj.Set("filesystem", String::New(env, filesystem));

        if (mimetype != nullptr) {
            fileObj.Set("content_type", String::New(env, mimetype));
        }

        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_SIZE)) {
            gint64 size = g_file_info_get_size(file_info);
            fileObj.Set("size", Number::New(env, static_cast<double>(size)));
        }

        GDateTime* mtime_dt = g_file_info_get_modification_date_time(file_info);
        if (mtime_dt != NULL) {
            gint64 mtime = g_date_time_to_unix(mtime_dt);
            fileObj.Set("mtime", Number::New(env, static_cast<double>(mtime)));
            g_date_time_unref(mtime_dt);
        }

        GDateTime* atime_dt = g_file_info_get_access_date_time(file_info);
        if (atime_dt != NULL) {
            gint64 atime = g_date_time_to_unix(atime_dt);
            fileObj.Set("atime", Number::New(env, static_cast<double>(atime)));
            g_date_time_unref(atime_dt);
        }

        GDateTime* ctime_dt = g_file_info_get_creation_date_time(file_info);
        if (ctime_dt != NULL) {
            gint64 ctime = g_date_time_to_unix(ctime_dt);
            fileObj.Set("ctime", Number::New(env, static_cast<double>(ctime)));
            g_date_time_unref(ctime_dt);
        }

        resultArray.Set(index++, fileObj);

        g_object_unref(file);
        if (parent) g_object_unref(parent);
        g_object_unref(file_info);
    }

    if (error != NULL) {
        std::string msg = error->message ? error->message : "Unknown error";
        g_error_free(error);
        g_object_unref(enumerator);
        g_object_unref(src);
        callback.MakeCallback(env.Global(), { String::New(env, msg), env.Null() });
        return env.Undefined();
    }

    g_object_unref(enumerator);
    g_object_unref(src);

    // Call the provided callback with (null, resultArray)
    callback.MakeCallback(env.Global(), { env.Null(), resultArray });

    return env.Undefined();
}

Value get_file(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Wrong number of arguments. Expected a string.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    GFileInfo* file_info = g_file_query_info(src, FILE_INFO_ATTRIBUTES, G_FILE_QUERY_INFO_NONE, NULL, &error);

    if (!file_info) {
        g_object_unref(src);
        Error::New(env, "Error: Could not get file info.").ThrowAsJavaScriptException();
        return env.Null();
    }

    if (error != NULL) {
        g_object_unref(src);
        std::string msg = error->message ? error->message : "Unknown error";
        g_error_free(error);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    Object fileObj = Object::New(env);

    const char* filename = g_file_info_get_name(file_info);
    fileObj.Set("name", String::New(env, filename ? filename : ""));

    const char* display_name = g_file_info_get_display_name(file_info);
    fileObj.Set("display_name", String::New(env, display_name ? display_name : ""));

    const char* href = g_file_get_path(src);
    fileObj.Set("href", String::New(env, href ? href : ""));

    gboolean is_hidden = FALSE;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN)) {
        is_hidden = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN);
    }
    fileObj.Set("is_hidden", Boolean::New(env, is_hidden));

    gboolean is_directory = g_file_info_get_file_type(file_info) == G_FILE_TYPE_DIRECTORY;
    fileObj.Set("is_dir", Boolean::New(env, is_directory));

    gboolean is_symlink = FALSE;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK)) {
        is_symlink = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK);
    }
    fileObj.Set("is_symlink", Boolean::New(env, is_symlink));

    gboolean is_writeable = FALSE;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE)) {
        is_writeable = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE);
    }
    fileObj.Set("is_writable", Boolean::New(env, is_writeable));

    gboolean is_readable = FALSE;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ)) {
        is_readable = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ);
    }
    fileObj.Set("is_readable", Boolean::New(env, is_readable));

    const char* mimetype = nullptr;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE)) {
        mimetype = g_file_info_get_content_type(file_info);
    }
    fileObj.Set("content_type", String::New(env, mimetype ? mimetype : ""));

    gint64 size = 0;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_SIZE)) {
        size = g_file_info_get_size(file_info);
    }
    fileObj.Set("size", Number::New(env, static_cast<double>(size)));

    GDateTime* mtime_dt = g_file_info_get_modification_date_time(file_info);
    if (mtime_dt != NULL) {
        gint64 mtime = g_date_time_to_unix(mtime_dt);
        fileObj.Set("mtime", Number::New(env, static_cast<double>(mtime)));
        g_date_time_unref(mtime_dt);
    }

    GDateTime* atime_dt = g_file_info_get_access_date_time(file_info);
    if (atime_dt != NULL) {
        gint64 atime = g_date_time_to_unix(atime_dt);
        fileObj.Set("atime", Number::New(env, static_cast<double>(atime)));
        g_date_time_unref(atime_dt);
    }

    GDateTime* ctime_dt = g_file_info_get_creation_date_time(file_info);
    if (ctime_dt != NULL) {
        gint64 ctime = g_date_time_to_unix(ctime_dt);
        fileObj.Set("ctime", Number::New(env, static_cast<double>(ctime)));
        g_date_time_unref(ctime_dt);
    }

    const char* owner = g_file_info_get_attribute_as_string(file_info, G_FILE_ATTRIBUTE_OWNER_USER);
    fileObj.Set("owner", String::New(env, owner ? owner : "Unknown"));

    const char* group = g_file_info_get_attribute_as_string(file_info, G_FILE_ATTRIBUTE_OWNER_GROUP);
    fileObj.Set("group", String::New(env, group ? group : "Unknown"));

    gint32 permissions = 0;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_UNIX_MODE)) {
        permissions = g_file_info_get_attribute_uint32(file_info, G_FILE_ATTRIBUTE_UNIX_MODE);
    }
    fileObj.Set("permissions", Number::New(env, permissions));

    gboolean is_execute = FALSE;
    if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_EXECUTE)) {
        is_execute = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_EXECUTE);
    }
    fileObj.Set("is_execute", Boolean::New(env, is_execute));

    GFile* parent = g_file_get_parent(src);
    if (parent != nullptr) {
        const char* location = g_file_get_path(parent);
        fileObj.Set("location", String::New(env, location ? location : ""));
        g_object_unref(parent);
    }

    g_object_unref(file_info);
    g_object_unref(src);

    return fileObj;
}

Value get_file_icon(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Wrong number of arguments. Expected a string.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        g_object_unref(src);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    GFileInfo* file_info = g_file_query_info(
        src,
        G_FILE_ATTRIBUTE_STANDARD_ICON "," G_FILE_ATTRIBUTE_STANDARD_SYMBOLIC_ICON,
        G_FILE_QUERY_INFO_NONE,
        NULL,
        &error
    );

    if (!file_info) {
        std::string msg = error && error->message ? error->message : "Error: Could not get file icon.";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    Object result = Object::New(env);

    GIcon* icon = g_file_info_get_icon(file_info);
    if (icon != NULL) {
        char* icon_str = g_icon_to_string(icon);
        result.Set("icon", String::New(env, icon_str ? icon_str : ""));
        if (icon_str) g_free(icon_str);

        if (G_IS_THEMED_ICON(icon)) {
            const gchar* const* names = g_themed_icon_get_names(G_THEMED_ICON(icon));
            Array nameArray = Array::New(env);
            uint32_t i = 0;
            for (; names != NULL && names[i] != NULL; i++) {
                nameArray.Set(i, String::New(env, names[i]));
            }
            result.Set("names", nameArray);
        }
    } else {
        result.Set("icon", String::New(env, ""));
        result.Set("names", Array::New(env));
    }

    GIcon* symbolic_icon = g_file_info_get_symbolic_icon(file_info);
    if (symbolic_icon != NULL) {
        char* symbolic_icon_str = g_icon_to_string(symbolic_icon);
        result.Set("symbolic_icon", String::New(env, symbolic_icon_str ? symbolic_icon_str : ""));
        if (symbolic_icon_str) g_free(symbolic_icon_str);

        if (G_IS_THEMED_ICON(symbolic_icon)) {
            const gchar* const* symbolic_names = g_themed_icon_get_names(G_THEMED_ICON(symbolic_icon));
            Array symbolicNameArray = Array::New(env);
            uint32_t i = 0;
            for (; symbolic_names != NULL && symbolic_names[i] != NULL; i++) {
                symbolicNameArray.Set(i, String::New(env, symbolic_names[i]));
            }
            result.Set("symbolic_names", symbolicNameArray);
        }
    } else {
        result.Set("symbolic_icon", String::New(env, ""));
        result.Set("symbolic_names", Array::New(env));
    }

    g_object_unref(file_info);
    g_object_unref(src);

    return result;
}

Value get_file_icon_path(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Wrong number of arguments. Expected a string.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        g_object_unref(src);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    GFileInfo* file_info = g_file_query_info(
        src,
        G_FILE_ATTRIBUTE_STANDARD_ICON "," G_FILE_ATTRIBUTE_STANDARD_SYMBOLIC_ICON,
        G_FILE_QUERY_INFO_NONE,
        NULL,
        &error
    );

    if (!file_info) {
        std::string msg = error && error->message ? error->message : "Error: Could not get file icon path.";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    Object result = Object::New(env);

    GIcon* icon = g_file_info_get_icon(file_info);
    GIcon* symbolic_icon = g_file_info_get_symbolic_icon(file_info);

    std::string icon_path = resolve_icon_path_from_gicon(icon);
    std::string symbolic_icon_path = resolve_icon_path_from_gicon(symbolic_icon);

    result.Set("icon_path", String::New(env, icon_path));
    result.Set("symbolic_icon_path", String::New(env, symbolic_icon_path));

    g_object_unref(file_info);
    g_object_unref(src);

    return result;
}

// Read a file and return a base64-encoded data URL, e.g. "data:image/png;base64,..."
static std::string file_to_data_url(const std::string& file_path) {
    if (file_path.empty()) {
        return "";
    }

    auto cache_it = icon_data_url_cache.find(file_path);
    if (cache_it != icon_data_url_cache.end()) {
        return cache_it->second;
    }

    if (icon_data_url_cache.size() > 500) {
        icon_data_url_cache.clear();
    }

    gchar* contents = nullptr;
    gsize length = 0;
    GError* read_error = nullptr;

    if (!g_file_get_contents(file_path.c_str(), &contents, &length, &read_error)) {
        if (read_error) g_error_free(read_error);
        icon_data_url_cache[file_path] = "";
        return "";
    }

    const char* mime_type = "image/png";
    if (g_str_has_suffix(file_path.c_str(), ".svg")) {
        mime_type = "image/svg+xml";
    } else if (g_str_has_suffix(file_path.c_str(), ".xpm")) {
        mime_type = "image/x-xpixmap";
    }

    gchar* b64 = g_base64_encode(reinterpret_cast<const guchar*>(contents), length);
    g_free(contents);

    std::string data_url = std::string("data:") + mime_type + ";base64," + (b64 ? b64 : "");
    if (b64) g_free(b64);

    icon_data_url_cache[file_path] = data_url;

    return data_url;
}

// Return the selected theme's icon for a file/URI encoded as base64 data URL.
// Result: "data:image/...;base64,..."
Value get_file_icon_data_url(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Wrong number of arguments. Expected a string.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        g_object_unref(src);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    GFileInfo* file_info = g_file_query_info(
        src,
        G_FILE_ATTRIBUTE_STANDARD_ICON,
        G_FILE_QUERY_INFO_NONE,
        NULL,
        &error
    );

    if (!file_info) {
        std::string msg = error && error->message ? error->message : "Error: Could not get file icon.";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    GIcon* icon = g_file_info_get_icon(file_info);
    std::string icon_path = resolve_icon_path_from_gicon(icon);
    std::string icon_data_url = file_to_data_url(icon_path);

    g_object_unref(file_info);
    g_object_unref(src);

    return String::New(env, icon_data_url);
}

// Make a directory :)
Value mkdir(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1) {
        TypeError::New(env, "Wrong number of arguments").ThrowAsJavaScriptException();
        return env.Null();
    }
    if (!info[0].IsString()) {
        TypeError::New(env, "Argument must be a string").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();

    // Determine whether it's a URI or a file path
    char* scheme = g_uri_parse_scheme(sourceFile.c_str());
    GFile* src = nullptr;
    if (scheme != nullptr) {
        g_free(scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    GError* error = nullptr;
    gboolean res = g_file_make_directory_with_parents(src, NULL, &error);
    g_object_unref(src);

    if (res == FALSE) {
        std::string msg = error ? error->message : "Unknown error";
        if (error) g_error_free(error);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    return env.Undefined();
}

// Copy files
Value cp(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2) {
        TypeError::New(env, "Wrong number of arguments").ThrowAsJavaScriptException();
        return env.Null();
    }

    if (!info[0].IsString() || !info[1].IsString()) {
        TypeError::New(env, "First two arguments must be strings").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    std::string destFile = info[1].As<String>().Utf8Value();

    int overwrite_flag = 0;
    if (info.Length() > 2 && info[2].IsNumber()) {
        overwrite_flag = info[2].As<Number>().Int32Value();
    }

    GFileCopyFlags flags = static_cast<GFileCopyFlags>(G_FILE_COPY_NOFOLLOW_SYMLINKS);
    if (overwrite_flag == 1) {
        flags = static_cast<GFileCopyFlags>(G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_OVERWRITE);
    }

    GFile* src = nullptr;
    GFile* dest = nullptr;

    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    char* dest_scheme = g_uri_parse_scheme(destFile.c_str());
    if (dest_scheme != nullptr) {
        g_free(dest_scheme);
        dest = g_file_new_for_uri(destFile.c_str());
    } else {
        dest = g_file_new_for_path(destFile.c_str());
    }

    gboolean is_directory = g_file_query_file_type(src, G_FILE_QUERY_INFO_NONE, NULL) == G_FILE_TYPE_DIRECTORY;
    if (is_directory) {
        GError* error = nullptr;
        g_file_make_directory_with_parents(dest, NULL, &error);

        if (error) {
            std::string msg = error->message ? error->message : "Error creating destination directory";
            g_error_free(error);
            g_object_unref(src);
            g_object_unref(dest);
            Error::New(env, msg).ThrowAsJavaScriptException();
            return env.Null();
        }
    } else {
        GFileInfo* file_info = g_file_query_info(src, "*", G_FILE_QUERY_INFO_NONE, NULL, NULL);
        GFileType type = g_file_info_get_file_type(file_info);

        if (type == G_FILE_TYPE_SYMBOLIC_LINK) {
            const char* symlink_target = g_file_info_get_symlink_target(file_info);
            if (symlink_target) {
                GError* error = nullptr;
                gboolean success = g_file_make_symbolic_link(dest, symlink_target, NULL, &error);

                g_object_unref(file_info);

                if (!success) {
                    std::string msg = error->message ? error->message : "Error creating symbolic link";
                    g_error_free(error);
                    g_object_unref(src);
                    g_object_unref(dest);
                    Error::New(env, msg).ThrowAsJavaScriptException();
                    return env.Null();
                }
            }
        } else {
            GError* error = nullptr;
            gboolean ret = g_file_copy(src, dest, flags, nullptr, nullptr, nullptr, &error);

            g_object_unref(src);
            g_object_unref(dest);

            if (ret == FALSE) {
                std::string msg = error->message ? error->message : "Error copying file";
                g_error_free(error);
                Error::New(env, msg).ThrowAsJavaScriptException();
                return env.Null();
            }
        }
    }

    return Boolean::New(env, true);
}

// copy async
Value cp_async(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 3 || !info[0].IsString() || !info[1].IsString() || !info[2].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected source path, destination path, and a callback function.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    std::string destFile = info[1].As<String>().Utf8Value();
    Function callback = info[2].As<Function>();

    GFile* src = g_file_new_for_path(sourceFile.c_str());
    GFile* dest = g_file_new_for_path(destFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    const char* dest_scheme = g_uri_parse_scheme(destFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    }
    if (dest_scheme != NULL) {
        g_free((void*)dest_scheme);
        dest = g_file_new_for_uri(destFile.c_str());
    }

    GCancellable* cancellable = g_cancellable_new();
    CopyAsyncData* asyncData = new CopyAsyncData();
    asyncData->tsfn = Napi::ThreadSafeFunction::New(env, callback, "cp_async", 0, 1);
    asyncData->cancellable = cancellable;
    asyncData->src = src;
    asyncData->dest = dest;
    asyncData->last_num_bytes = 0;

    Object obj = Object::New(env);
    obj.Set("cancellable", External<GCancellable>::New(env, cancellable));

    g_file_copy_async(src,
                      dest,
                      G_FILE_COPY_ALL_METADATA,
                      G_PRIORITY_DEFAULT,
                      cancellable,
                      (GFileProgressCallback)cp_async_progress_callback,
                      asyncData,
                      (GAsyncReadyCallback)cp_async_callback,
                      asyncData);

    return obj;
}

Value cp_cancel(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsObject()) {
        TypeError::New(env, "Invalid arguments. Expected an object with a cancellable reference.").ThrowAsJavaScriptException();
        return env.Null();
    }

    Object obj = info[0].As<Object>();
    External<GCancellable> cancellableExternal = obj.Get("cancellable").As<External<GCancellable>>();
    GCancellable* cancellable = cancellableExternal.Data();

    g_cancellable_cancel(cancellable);

    return env.Undefined();
}

Value rm_async(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[0].IsString() || !info[1].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected target path/uri and a callback function.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    Function callback = info[1].As<Function>();

    GFile* src = nullptr;
    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    if (src == nullptr) {
        Error::New(env, "Failed to create GFile for the given path or URI").ThrowAsJavaScriptException();
        return env.Null();
    }

    GCancellable* cancellable = g_cancellable_new();
    DeleteAsyncData* asyncData = new DeleteAsyncData();
    asyncData->tsfn = Napi::ThreadSafeFunction::New(env, callback, "rm_async", 0, 1);
    asyncData->cancellable = cancellable;
    asyncData->file = src;

    Object obj = Object::New(env);
    obj.Set("cancellable", External<GCancellable>::New(env, cancellable));

    g_file_delete_async(src,
                        G_PRIORITY_DEFAULT,
                        cancellable,
                        (GAsyncReadyCallback)rm_async_callback,
                        asyncData);

    return obj;
}

Value rm_cancel(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsObject()) {
        TypeError::New(env, "Invalid arguments. Expected an object with a cancellable reference.").ThrowAsJavaScriptException();
        return env.Null();
    }

    Object obj = info[0].As<Object>();
    External<GCancellable> cancellableExternal = obj.Get("cancellable").As<External<GCancellable>>();
    GCancellable* cancellable = cancellableExternal.Data();

    g_cancellable_cancel(cancellable);

    return env.Undefined();
}

// Move files
Value mv(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2) {
        TypeError::New(env, "Wrong number of arguments").ThrowAsJavaScriptException();
        return env.Null();
    }

    if (!info[0].IsString() || !info[1].IsString()) {
        TypeError::New(env, "First two arguments must be strings").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    std::string destFile = info[1].As<String>().Utf8Value();

    GFile* src = nullptr;
    GFile* dest = nullptr;

    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    char* dest_scheme = g_uri_parse_scheme(destFile.c_str());
    if (dest_scheme != nullptr) {
        g_free(dest_scheme);
        dest = g_file_new_for_uri(destFile.c_str());
    } else {
        dest = g_file_new_for_path(destFile.c_str());
    }

    // Optional progress callback: if provided (as 3rd arg), create a persistent FunctionReference
    void* user_data = nullptr;
    Napi::FunctionReference* progressRef = nullptr;
    if (info.Length() >= 3 && info[2].IsFunction()) {
        Napi::Function cb = info[2].As<Function>();
        progressRef = new Napi::FunctionReference();
        progressRef->Reset(cb, 1);
        user_data = static_cast<void*>(progressRef);
    }

    GError* error = nullptr;
    gboolean res = g_file_move(
        src,
        dest,
        G_FILE_COPY_NONE,
        NULL,
        (GFileProgressCallback) gio::progress_callback,
        user_data,
        &error
    );

    g_object_unref(src);
    g_object_unref(dest);

    // NOTE: The original NAN implementation allocated the Nan::Callback on the heap
    // and did not free it here (presumably freed inside the progress callback).
    // We mirror that behavior: do NOT free progressRef here. Ensure your progress
    // callback knows to delete the FunctionReference when appropriate.

    if (res == FALSE) {
        std::string msg = "Unknown error";
        if (error) {
            msg = error->message ? error->message : msg;
            g_error_free(error);
        }
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    return Boolean::New(env, true);
}

Value rm(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1) {
        TypeError::New(env, "Wrong number of arguments").ThrowAsJavaScriptException();
        return env.Null();
    }

    if (!info[0].IsString()) {
        TypeError::New(env, "Argument must be a string").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();

    // Check that the file exists before proceeding
    GFile* checkFile = nullptr;
    char* scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (scheme != nullptr) {
        g_free(scheme);
        checkFile = g_file_new_for_uri(sourceFile.c_str());
    } else {
        checkFile = g_file_new_for_path(sourceFile.c_str());
    }

    gboolean exists = g_file_query_exists(checkFile, NULL);
    g_object_unref(checkFile);

    GError* error = nullptr;

    if (!exists) {
        std::string msg = "File does not exist";
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    GFile* src = nullptr;

    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    if (src == nullptr) {
        Error::New(env, "Failed to create GFile for the given path or URI").ThrowAsJavaScriptException();
        return env.Null();
    }

    gboolean res = g_file_delete(src, nullptr, &error);

    g_object_unref(src);

    if (error) {
        std::string msg = error->message ? error->message : "Unknown error";
        g_error_free(error);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    if (res == FALSE) {
        Error::New(env, "Failed to delete file").ThrowAsJavaScriptException();
        return env.Null();
    }

    return Boolean::New(env, true);
}

// This handles mtp connections
void on_mount_added(GVolumeMonitor* monitor, GMount* mount, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    const char* deviceName = g_mount_get_name(mount);
    callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, deviceName) });
}

void on_mount_removed(GVolumeMonitor* monitor, GMount* mount, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    const char* deviceName = g_mount_get_name(mount);
    callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, deviceName) });
}

void on_device_added(GVolumeMonitor* monitor, GDrive* drive, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    const char* deviceName = g_drive_get_name(drive);
    callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, deviceName) });
}

void on_device_removed(GVolumeMonitor* monitor, GDrive* drive, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    const char* deviceName = g_drive_get_name(drive);
    callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, deviceName) });
}

// Monitor devices
Value monitor(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected a function.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    Function cb = info[0].As<Function>();

    // Mirror original NAN behavior: allocate persistent FunctionReference(s) on the heap
    // and do not free them here (original code also leaked these on purpose).
    Napi::FunctionReference* callbackRef    = new Napi::FunctionReference();
    Napi::FunctionReference* callbackRef2   = new Napi::FunctionReference();
    Napi::FunctionReference* callbackRef3   = new Napi::FunctionReference();

    callbackRef->Reset(cb, 1);
    callbackRef2->Reset(cb, 1);
    callbackRef3->Reset(cb, 1);

    // Start monitoring for device changes
    GVolumeMonitor* volumeMonitor = g_volume_monitor_get();
    if (!volumeMonitor) {
        Error::New(env, "Failed to get GVolumeMonitor").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    g_signal_connect(volumeMonitor,
                     "drive-connected",
                     G_CALLBACK(on_device_added),
                     callbackRef);

    g_signal_connect(volumeMonitor,
                     "drive-disconnected",
                     G_CALLBACK(on_device_removed),
                     callbackRef2);

    g_signal_connect(volumeMonitor,
                     "mount-added",
                     G_CALLBACK(on_mount_added),
                     callbackRef);

    g_signal_connect(volumeMonitor,
                     "mount-changed",
                     G_CALLBACK(on_mount_added),
                     callbackRef);

    g_signal_connect(volumeMonitor,
                     "mount-removed",
                     G_CALLBACK(on_mount_removed),
                     callbackRef3);

    return env.Undefined();
}

// // Async mount callback handler used for various mount operations.
// // Decides how to finish the async operation based on the source_object type.
void mount_async_callback(GObject* source_object, GAsyncResult* res, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    if (callbackRef == nullptr) return;

    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    GError* error = nullptr;
    gboolean success = FALSE;

    // Try finishing depending on the object type that started the async call.
    if (G_IS_VOLUME(source_object)) {
        success = g_volume_mount_finish(G_VOLUME(source_object), res, &error);
    } else if (G_IS_FILE(source_object)) {
        // Used for g_file_mount_enclosing_volume / g_file_mount_mountable style calls
        success = g_file_mount_enclosing_volume_finish(G_FILE(source_object), res, &error);
    } else {
        // Fallback: attempt file finish if possible
        if (G_IS_OBJECT(source_object)) {
            // best-effort: try as GFile, otherwise report unknown source
            success = g_file_mount_enclosing_volume_finish(G_FILE(source_object), res, &error);
        }
    }

    if (!success) {
        std::string msg = "Unknown error";
        if (error) {
            msg = error->message ? error->message : msg;
            g_error_free(error);
        }
        callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, msg) });
    } else {
        callbackRef->Value().MakeCallback(env.Global(), { env.Null(), Napi::String::New(env, "Mounted successfully") });
    }

    // If the async was started with a GFile we should unref it here (matches other callbacks).
    if (G_IS_FILE(source_object)) {
        g_object_unref(source_object);
    }

    // Clean up the persistent JS callback reference.
    callbackRef->Reset();
    delete callbackRef;
}

Value mount(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[0].IsString() || !info[1].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected a drive name and a callback function.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    std::string driveName = info[0].As<String>().Utf8Value();
    Function callback = info[1].As<Function>();

    GVolumeMonitor* monitor = g_volume_monitor_get();
    if (!monitor) {
        Error::New(env, "Failed to get GVolumeMonitor").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    GList* drives = g_volume_monitor_get_volumes(monitor);
    GVolume* targetDrive = nullptr;

    for (GList* iter = drives; iter != NULL; iter = iter->next) {
        GVolume* volume = G_VOLUME(iter->data);
        const char* name = g_volume_get_name(volume);
        if (name && driveName == name) {
            targetDrive = volume;
            break;
        }
    }

    if (!targetDrive) {
        if (drives) g_list_free_full(drives, g_object_unref);
        g_object_unref(monitor);
        Error::New(env, "Drive not found").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    GMountOperation* mountOperation = g_mount_operation_new();
    Napi::FunctionReference* callbackRef = new Napi::FunctionReference();
    callbackRef->Reset(callback, 1);

    // Use the shared async handler defined above
    g_volume_mount(targetDrive,
                   G_MOUNT_MOUNT_NONE,
                   mountOperation,
                   NULL,
                   (GAsyncReadyCallback)mount_async_callback,
                   callbackRef);

    g_object_unref(mountOperation);
    if (drives) g_list_free_full(drives, g_object_unref);
    g_object_unref(monitor);

    return env.Undefined();
}


// Asynchronous unmount callback
void umount_async_callback(GObject* source_object, GAsyncResult* res, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    if (callbackRef == nullptr) return;

    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    GError* error = nullptr;
    gboolean success = FALSE;

    if (G_IS_MOUNT(source_object)) {
        success = g_mount_unmount_with_operation_finish(G_MOUNT(source_object), res, &error);
    } else {
        // unknown source object - attempt best-effort finish using mount
        if (G_IS_OBJECT(source_object)) {
            success = g_mount_unmount_with_operation_finish(G_MOUNT(source_object), res, &error);
        }
    }

    if (!success) {
        std::string msg = "Unknown error";
        if (error) {
            msg = error->message ? error->message : msg;
            g_error_free(error);
        }
        callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, msg) });
    } else {
        callbackRef->Value().MakeCallback(env.Global(), { env.Null(), Napi::String::New(env, "Unmounted successfully") });
    }

    if (G_IS_MOUNT(source_object)) {
        g_object_unref(source_object);
    }

    callbackRef->Reset();
    delete callbackRef;
}

Value umount(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[0].IsString() || !info[1].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected mount path/uri string and a callback function.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    std::string target = info[0].As<String>().Utf8Value();
    Function callback = info[1].As<Function>();

    GVolumeMonitor* monitor = g_volume_monitor_get();
    if (!monitor) {
        Error::New(env, "Failed to get GVolumeMonitor").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    GList* mounts = g_volume_monitor_get_mounts(monitor);
    GMount* found_mount = nullptr;

    for (GList* iter = mounts; iter != NULL; iter = iter->next) {
        GMount* mount = G_MOUNT(iter->data);
        if (!mount) continue;

        // Try matching by mount name, mount root path, or mount root URI
        const char* name = g_mount_get_name(mount);
        GFile* root = g_mount_get_root(mount);
        const char* path = nullptr;
        const char* uri = nullptr;
        if (root) {
            path = g_file_get_path(root);
            uri = g_file_get_uri(root);
        }

        bool match = false;
        if (name && target == name) match = true;
        if (!match && path && target == path) match = true;
        if (!match && uri && target == uri) match = true;

        if (root) g_object_unref(root);

        if (match) {
            // take a reference for the async call and use this mount
            found_mount = mount;
            g_object_ref(found_mount);
            break;
        }
    }

    if (mounts) g_list_free_full(mounts, g_object_unref);
    g_object_unref(monitor);

    if (!found_mount) {
        Error::New(env, "Mount not found for the specified path/uri/name").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    GMountOperation* mount_operation = g_mount_operation_new();

    Napi::FunctionReference* callbackRef = new Napi::FunctionReference();
    callbackRef->Reset(callback, 1);

    // Start asynchronous unmount. found_mount will be unref'd in the async callback.
    g_mount_unmount_with_operation(found_mount,
                                   G_MOUNT_UNMOUNT_NONE,
                                   mount_operation,
                                   nullptr, // cancellable
                                   (GAsyncReadyCallback)umount_async_callback,
                                   callbackRef);

    g_object_unref(mount_operation);
    // Do not unref found_mount here; async callback will unref it.

    return env.Undefined();
}


// // mount drive
// Value mount(const CallbackInfo& info) {
//     Env env = info.Env();

//     // If first arg is a string => attempt to mount the given path/URI asynchronously:
//     // mount(uri, options?, callback) where options is an object that may contain username/password
//     if (info.Length() >= 1 && info[0].IsString()) {
//         if (info.Length() < 2) {
//             TypeError::New(env, "Expected at least uri and callback").ThrowAsJavaScriptException();
//             return env.Undefined();
//         }

//         // Determine callback position and optional options object
//         Function callback;
//         bool hasOptions = false;
//         Napi::Object options;
//         if (info.Length() >= 2 && info[info.Length() - 1].IsFunction()) {
//             callback = info[info.Length() - 1].As<Function>();
//             if (info.Length() >= 3 && info[1].IsObject()) {
//                 hasOptions = true;
//                 options = info[1].As<Object>();
//             }
//         } else {
//             TypeError::New(env, "Last argument must be a callback function").ThrowAsJavaScriptException();
//             return env.Undefined();
//         }

//         std::string uriStr = info[0].As<String>().Utf8Value();
//         GFile* location = nullptr;
//         char* scheme = g_uri_parse_scheme(uriStr.c_str());
//         if (scheme != nullptr) {
//             g_free(scheme);
//             location = g_file_new_for_uri(uriStr.c_str());
//         } else {
//             location = g_file_new_for_path(uriStr.c_str());
//         }

//         if (!location) {
//             Error::New(env, "Failed to create GFile for given URI/path").ThrowAsJavaScriptException();
//             return env.Undefined();
//         }

//         GMountOperation* mount_operation = g_mount_operation_new();

//         if (hasOptions) {
//             if (options.Has("username") && options.Get("username").IsString()) {
//                 std::string username = options.Get("username").As<String>().Utf8Value();
//                 if (!username.empty()) g_mount_operation_set_username(mount_operation, username.c_str());
//             }
//             if (options.Has("password") && options.Get("password").IsString()) {
//                 std::string password = options.Get("password").As<String>().Utf8Value();
//                 if (!password.empty()) g_mount_operation_set_password(mount_operation, password.c_str());
//             }
//             // You may add other mount_operation settings here as needed.
//         }

//         Napi::FunctionReference* callbackRef = new Napi::FunctionReference();
//         callbackRef->Reset(callback, 1);

//         // Start async mount. location will be unref'd in the callback.
//         g_file_mount_enclosing_volume(location,
//                           G_MOUNT_MOUNT_NONE,
//                           mount_operation,
//                           NULL, // cancellable
//                           [](GObject* source_object, GAsyncResult* res, gpointer user_data) {
//                           Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
//                           Napi::Env env = callbackRef->Env();
//                           Napi::HandleScope scope(env);

//                           GError* error = nullptr;
//                           gboolean success = g_file_mount_enclosing_volume_finish(G_FILE(source_object), res, &error);

//                           if (!success) {
//                               std::string msg = error ? error->message : "Unknown error";
//                               if (error) g_error_free(error);
//                               callbackRef->Value().MakeCallback(env.Global(), { Napi::String::New(env, msg) });
//                           } else {
//                               callbackRef->Value().MakeCallback(env.Global(), { env.Null(), Napi::String::New(env, "Mounted successfully") });
//                           }

//                           callbackRef->Reset();
//                           delete callbackRef;
//                           },
//                           callbackRef);

//         // operation unref immediately (async owns a reference if needed)
//         g_object_unref(mount_operation);

//         return env.Undefined();
//     }

//     // Otherwise, if first arg is a function => return current mounts (original behavior)
//     if (info.Length() >= 1 && info[0].IsFunction()) {
//         Function callback = info[0].As<Function>();
//         Array resultArray = Array::New(env);

//         GList *mounts = NULL, *iter = NULL;
//         GList *volumes = NULL;
//         const char* type = nullptr;
//         int c = 0;

//         GVolumeMonitor* monitor = g_volume_monitor_get();
//         if (!monitor) {
//             Error::New(env, "Failed to get GVolumeMonitor").ThrowAsJavaScriptException();
//             return env.Null();
//         }

//         mounts = g_volume_monitor_get_mounts(monitor);
//         volumes = g_volume_monitor_get_volumes(monitor);

//         GHashTable* mountHash = g_hash_table_new(g_str_hash, g_str_equal);

//         // Iterate volumes
//         for (iter = volumes; iter != NULL; iter = iter->next) {
//             GVolume *volume = G_VOLUME(iter->data);
//             if (volume == nullptr) continue;

//             const gchar *name = g_volume_get_name(volume);
//             const char* path = "";
//             GMount* mount = g_volume_get_mount(volume);
//             if (mount != NULL) {
//                 GFile *mount_path = g_mount_get_root(mount);
//                 if (mount_path != NULL) {
//                     const char* p = g_file_get_path(mount_path);
//                     if (p) path = p;
//                     g_object_unref(mount_path);
//                 }
//                 g_object_unref(mount);
//             }

//             const char* root = "";
//             GFile* activation_root = g_volume_get_activation_root(volume);
//             if (activation_root != NULL) {
//                 const char* r = g_file_get_uri(activation_root);
//                 if (r) root = r;
//                 g_object_unref(activation_root);
//             }

//             Object deviceObj = Object::New(env);
//             deviceObj.Set("name", String::New(env, name ? name : ""));
//             deviceObj.Set("path", String::New(env, path ? path : ""));

//             type = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_CLASS);
//             if (type != NULL) {
//                 deviceObj.Set("type", String::New(env, type));
//             }

//             resultArray.Set((uint32_t)c++, deviceObj);

//             if (name) g_hash_table_insert(mountHash, (gpointer)name, (gpointer)volume);
//         }

//         // Iterate mounts
//         for (iter = mounts; iter != NULL; iter = iter->next) {
//             GMount* mount = G_MOUNT(iter->data);
//             if (!mount) continue;
//             if (g_mount_is_shadowed(mount)) continue;

//             const char* name = g_mount_get_name(mount);
//             const char* path = "";
//             const char* uuid = "";
//             const char* root = "";

//             GFile *mount_path = g_mount_get_root(mount);
//             if (mount_path != NULL) {
//                 const char* p = g_file_get_path(mount_path);
//                 if (p) path = p;
//                 g_object_unref(mount_path);
//             }

//             GVolume* volume = nullptr;
//             if (name) {
//                 volume = (GVolume*)g_hash_table_lookup(mountHash, name);
//             }

//             if (volume != NULL) {
//                 GFile *activation_root = g_volume_get_activation_root(volume);
//                 uuid = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_UUID);
//                 if (activation_root != NULL) {
//                     const char* r = g_file_get_path(activation_root);
//                     if (r) root = r;
//                     g_object_unref(activation_root);
//                 }
//             }

//             bool uuid_empty = (uuid == NULL) || (uuid[0] == '\0');
//             bool root_empty = (root == NULL) || (root[0] == '\0');

//             if (uuid_empty && root_empty) {
//                 Object deviceObj = Object::New(env);
//                 deviceObj.Set("name", String::New(env, name ? name : ""));
//                 deviceObj.Set("path", String::New(env, path ? path : ""));
//                 deviceObj.Set("uuid", String::New(env, uuid ? uuid : ""));
//                 deviceObj.Set("root", String::New(env, root ? root : ""));

//                 type = nullptr;
//                 if (volume) type = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_CLASS);
//                 if (type == nullptr) type = "network";
//                 deviceObj.Set("type", String::New(env, type));

//                 resultArray.Set((uint32_t)c++, deviceObj);
//             }
//         }

//         if (mounts) g_list_free_full(mounts, g_object_unref);
//         if (volumes) g_list_free_full(volumes, g_object_unref);
//         g_object_unref(monitor);
//         if (mountHash) g_hash_table_destroy(mountHash);

//         callback.MakeCallback(env.Global(), { env.Null(), resultArray });
//         return env.Undefined();
//     }

//     TypeError::New(env, "Invalid arguments. Expected (uri[, options], callback) or (callback)").ThrowAsJavaScriptException();
//     return env.Undefined();
//}

// Open file with application
Value open_with(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Wrong number of arguments. Expected a string.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    GFileInfo* file_info = g_file_query_info(src, "*", G_FILE_QUERY_INFO_NONE, NULL, &error);

    if (error != NULL) {
        std::string msg = error->message ? error->message : "Unknown error";
        g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    const char* mimetype = g_file_info_get_content_type(file_info);
    GList* appList = g_app_info_get_all_for_type(mimetype);

    Array result = Array::New(env);
    int i = 0;

    for (GList* iter = appList; iter != NULL; iter = iter->next) {
        GAppInfo* app = (GAppInfo*)iter->data;
        const char* app_name = g_app_info_get_name(app);
        const char* app_display_name = g_app_info_get_display_name(app);
        const char* app_exec = g_app_info_get_executable(app);
        const char* cmd = g_app_info_get_commandline(app);
        const char* app_id = g_app_info_get_id(app);

        Object fileObj = Object::New(env);
        fileObj.Set("name", String::New(env, app_name ? app_name : ""));
        fileObj.Set("display", String::New(env, app_display_name ? app_display_name : ""));
        fileObj.Set("exec", String::New(env, app_exec ? app_exec : ""));
        fileObj.Set("cmd", String::New(env, cmd ? cmd : ""));
        fileObj.Set("mimetype", String::New(env, mimetype ? mimetype : ""));
        fileObj.Set("appid", String::New(env, app_id ? app_id : ""));

        result.Set(i++, fileObj);
    }

    g_list_free(appList);
    g_object_unref(file_info);
    g_object_unref(src);

    return result;
}

Value disk_stats(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Invalid arguments. Expected a string for the target directory.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    GFileInfo* file_info = g_file_query_filesystem_info(src, "*", NULL, &error);
    if (!file_info) {
        std::string msg = error ? error->message : "Failed to query filesystem info.";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    gint64 totalSpace = g_file_info_get_attribute_uint64(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE);
    gint64 usedSpace = g_file_info_get_attribute_uint64(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_USED);
    gint64 freeSpace = g_file_info_get_attribute_uint64(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE);

    g_object_unref(file_info);
    g_object_unref(src);

    Object result = Object::New(env);
    result.Set("total", Number::New(env, static_cast<double>(totalSpace)));
    result.Set("used", Number::New(env, static_cast<double>(usedSpace)));
    result.Set("free", Number::New(env, static_cast<double>(freeSpace)));

    return result;
}

Value du(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Invalid arguments. Expected a string for the target path.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        g_object_unref(src);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    guint64 diskUsage = 0;
    guint64 numDirs = 0;
    guint64 numFiles = 0;

    gboolean measured = g_file_measure_disk_usage(
        src,
        G_FILE_MEASURE_REPORT_ANY_ERROR, // Continue on errors, report partial usage
        NULL,
        NULL,
        NULL,
        &diskUsage,
        &numDirs,
        &numFiles,
        &error
    );

    g_object_unref(src);

    // If nothing could be measured at all, still throw
    if (!measured && diskUsage == 0) {
        std::string msg = error ? error->message : "Failed to measure disk usage.";
        if (error) g_error_free(error);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }
    if (error) g_error_free(error); // Free error if set, but still return usage

    return Number::New(env, static_cast<double>(diskUsage));
}

Value count(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Invalid arguments. Expected a string for the target path.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();
    GFile* src = g_file_new_for_path(sourceFile.c_str());

    const char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        g_object_unref(src);
        src = g_file_new_for_uri(sourceFile.c_str());
    }

    GError* error = NULL;
    guint64 diskUsage = 0;
    guint64 numDirs = 0;
    guint64 numFiles = 0;

    gboolean measured = g_file_measure_disk_usage(
        src,
        G_FILE_MEASURE_NONE,
        NULL,
        NULL,
        NULL,
        &diskUsage,
        &numDirs,
        &numFiles,
        &error
    );

    g_object_unref(src);

    if (!measured) {
        std::string msg = error ? error->message : "Failed to count files and folders.";
        if (error) g_error_free(error);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    Object result = Object::New(env);
    result.Set("files", Number::New(env, static_cast<double>(numFiles)));
    result.Set("folders", Number::New(env, static_cast<double>(numDirs)));
    return result;
}

// std::vector<std::pair<std::string, GFileMonitor*>> watchers;
void directory_changed(GFileMonitor* monitor, GFile* file, GFile* other_file, GFileMonitorEvent event_type, gpointer user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);

    // Map GFileMonitorEvent to event names
    const char* eventName = nullptr;
    switch (event_type) {
        case G_FILE_MONITOR_EVENT_CREATED:
            eventName = "created";
            break;
        case G_FILE_MONITOR_EVENT_DELETED:
            eventName = "deleted";
            break;
        case G_FILE_MONITOR_EVENT_RENAMED:
            eventName = "renamed";
            break;
        case G_FILE_MONITOR_EVENT_MOVED:
            eventName = "moved";
            break;
        case G_FILE_MONITOR_EVENT_MOVED_IN:
            eventName = "moved_in";
            break;
        case G_FILE_MONITOR_EVENT_MOVED_OUT:
            eventName = "moved_out";
            break;
        case G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED:
            eventName = "attribute_changed";
            break;
        case G_FILE_MONITOR_EVENT_CHANGED:
            eventName = "changed";
            break;
        case G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT:
            eventName = "changes_done_hint";
            break;
        case G_FILE_MONITOR_EVENT_PRE_UNMOUNT:
            eventName = "pre_unmount";
            break;
        case G_FILE_MONITOR_EVENT_UNMOUNTED:
            eventName = "unmounted";
            break;
        default:
            eventName = "unknown";
            break;
    }

    const char* filename = g_file_get_path(file);

    Napi::Object watcherObj = Napi::Object::New(env);
    watcherObj.Set("event", Napi::String::New(env, eventName));
    watcherObj.Set("filename", Napi::String::New(env, filename ? filename : ""));

    Napi::Function callback = callbackRef->Value();
    callback.Call({ watcherObj });
}

std::vector<std::pair<std::string, GFileMonitor*>> watchers;
Value watch(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[0].IsString() || !info[1].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected a directory path as a string and a watcher callback function.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string watchPath = info[0].As<String>().Utf8Value();
    Function callback = info[1].As<Function>();

    // Check if we're already watching this directory
    auto it = std::find_if(watchers.begin(), watchers.end(),
                           [&watchPath](const auto& pair) { return pair.first == watchPath; });

    // If we're already watching this directory, cancel the old monitor and remove it from the vector
    if (it != watchers.end()) {
        g_file_monitor_cancel(it->second);
        g_object_unref(it->second);
        watchers.erase(it);
    }

    GFile* src = g_file_new_for_path(watchPath.c_str());
    const char* src_scheme = g_uri_parse_scheme(watchPath.c_str());

    if (src_scheme != NULL) {
        g_free((void*)src_scheme);
        src = g_file_new_for_uri(watchPath.c_str());
    }

    Napi::FunctionReference* callbackRef = new Napi::FunctionReference();
    callbackRef->Reset(callback, 1);

    GError* error = nullptr;
    GFileMonitor* fileMonitor = g_file_monitor_directory(src, G_FILE_MONITOR_NONE, nullptr, &error);

    if (fileMonitor == nullptr) {
        std::string msg = error ? error->message : "Failed to create file monitor for the directory.";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    gboolean connectResult = g_signal_connect(fileMonitor, "changed", G_CALLBACK(directory_changed), callbackRef);

    if (connectResult == 0) {
        Error::New(env, "Failed to connect to the 'changed' signal.").ThrowAsJavaScriptException();
        g_object_unref(fileMonitor);
        g_object_unref(src);
        delete callbackRef;
        return env.Null();
    }

    // Add the new watcher to the vector
    watchers.emplace_back(watchPath, fileMonitor);

    g_object_unref(src);
    return env.Undefined();
}

// stop monitoring directory
Value stop_watch(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Invalid arguments. Expected a directory path as a string.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    std::string watchPath = info[0].As<String>().Utf8Value();

    // Find the monitor for this path
    auto it = std::find_if(watchers.begin(), watchers.end(),
        [&watchPath](const auto& pair) { return pair.first == watchPath; });

    if (it != watchers.end()) {
        // Cancel and unref the monitor
        g_file_monitor_cancel(it->second);
        g_object_unref(it->second);
        // Remove from vector
        watchers.erase(it);
    } else {
        Error::New(env, "No monitor found for the specified directory.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    return env.Undefined();
}

Value exec(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[0].IsString() || !info[1].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected a command string and a callback function.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string command = info[0].As<String>().Utf8Value();
    Function callback = info[1].As<Function>();

    std::array<char, 128> buffer;
    std::string result;
    std::shared_ptr<FILE> pipe(popen(command.c_str(), "r"), pclose);
    if (!pipe) {
        Error::New(env, "popen() failed!").ThrowAsJavaScriptException();
        return env.Null();
    }

    while (!feof(pipe.get())) {
        if (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
            result += buffer.data();
        }
    }

    Array resultArray = Array::New(env);
    size_t index = 0;
    size_t pos = 0;
    while (true) {
        size_t found = result.find("\n", pos);
        if (found == std::string::npos) {
            break;
        }
        resultArray.Set(index++, String::New(env, result.substr(pos, found - pos)));
        pos = found + 1;
    }

    callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    return env.Undefined();
}

// Set execute bit
Value set_execute(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Invalid arguments. Expected a string for the target file.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();

    GFile* src = nullptr;
    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    GError* error = nullptr;
    GFileInfo* file_info = g_file_query_info(src, "*", G_FILE_QUERY_INFO_NONE, NULL, &error);

    if (!file_info) {
        std::string msg = error ? (error->message ? error->message : "Failed to get file info") : "Failed to get file info";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Undefined();
    }

    guint32 permissions = g_file_info_get_attribute_uint32(file_info, G_FILE_ATTRIBUTE_UNIX_MODE);

    // Add execute bits
    permissions |= S_IXUSR | S_IXGRP | S_IXOTH;

    GError* set_error = nullptr;
    gboolean ok = g_file_set_attribute(src,
                                      G_FILE_ATTRIBUTE_UNIX_MODE,
                                      G_FILE_ATTRIBUTE_TYPE_UINT32,
                                      &permissions,
                                      G_FILE_QUERY_INFO_NONE,
                                      NULL,
                                      &set_error);

    if (!ok || set_error != nullptr) {
        std::string msg = set_error ? (set_error->message ? set_error->message : "Failed to set permissions") : "Failed to set permissions";
        if (set_error) g_error_free(set_error);
        g_object_unref(file_info);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Undefined();
    }

    g_object_unref(file_info);
    g_object_unref(src);

    return env.Undefined();
}

Value clear_execute(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Invalid arguments. Expected a string for the target directory.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();

    GFile* src = nullptr;
    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    GError* error = nullptr;
    GFileInfo* file_info = g_file_query_info(src, "*", G_FILE_QUERY_INFO_NONE, NULL, &error);

    if (!file_info) {
        std::string msg = error ? (error->message ? error->message : "Failed to get file info") : "Failed to get file info";
        if (error) g_error_free(error);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Undefined();
    }

    guint32 permissions = g_file_info_get_attribute_uint32(file_info, G_FILE_ATTRIBUTE_UNIX_MODE);

    // Clear execute bits
    permissions &= ~(S_IXUSR | S_IXGRP | S_IXOTH);

    GError* set_error = nullptr;
    gboolean ok = g_file_set_attribute(src,
                                       G_FILE_ATTRIBUTE_UNIX_MODE,
                                       G_FILE_ATTRIBUTE_TYPE_UINT32,
                                       &permissions,
                                       G_FILE_QUERY_INFO_NONE,
                                       NULL,
                                       &set_error);

    if (!ok || set_error != nullptr) {
        std::string msg = set_error ? (set_error->message ? set_error->message : "Failed to set permissions") : "Failed to set permissions";
        if (set_error) g_error_free(set_error);
        g_object_unref(file_info);
        g_object_unref(src);
        Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Undefined();
    }

    g_object_unref(file_info);
    g_object_unref(src);

    return env.Undefined();
}

// Check if file exists
Value exists(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        TypeError::New(env, "Wrong arguments. Expected a string path/uri.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string sourceFile = info[0].As<String>().Utf8Value();

    GFile* src = nullptr;
    char* src_scheme = g_uri_parse_scheme(sourceFile.c_str());
    if (src_scheme != nullptr) {
        g_free(src_scheme);
        src = g_file_new_for_uri(sourceFile.c_str());
    } else {
        src = g_file_new_for_path(sourceFile.c_str());
    }

    gboolean exists = g_file_query_exists(src, NULL);
    g_object_unref(src);

    return Boolean::New(env, exists != FALSE);
}

Value get_drives(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsFunction()) {
        TypeError::New(env, "Wrong arguments. Expected callback function.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    Function callback = info[0].As<Function>();
    Array resultArray = Array::New(env);

    GVolumeMonitor* monitor = g_volume_monitor_get();
    if (!monitor) {
        Error::New(env, "Failed to get GVolumeMonitor").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    GList* mounts = g_volume_monitor_get_mounts(monitor);
    int c = 0;

    for (GList* iter = mounts; iter != NULL; iter = iter->next) {
        GMount* mount = G_MOUNT(iter->data);
        if (mount == NULL) continue;

        if (g_mount_is_shadowed(mount)) continue;

        GVolume* volume = g_mount_get_volume(mount);

        const char* path_c = nullptr;
        GFile* root = g_mount_get_default_location(mount);
        if (root != NULL) {
            path_c = g_file_get_uri(root);
            g_object_unref(root);
        }

        std::string path = path_c ? path_c : "";

        // const char* gvfs_path_c = nullptr;
        // GFile* gvfs_root = g_file_new_for_path(g_get_user_runtime_dir());
        // if (gvfs_root != NULL) {
        //     gvfs_path_c = g_file_get_path(gvfs_root);
        //     fprintf(stdout, "gvfs %s\n", gvfs_path_c);
        //     g_object_unref(gvfs_root);
        // }

        // std::string gvfs_path = gvfs_path_c ? gvfs_path_c : "";

        const char* name_c = g_mount_get_name(mount);
        std::string name = name_c ? name_c : "";

        const char* type_c = nullptr;
        if (volume != NULL) {
            type_c = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_CLASS);
        }
        if (type_c == NULL) type_c = "network";

        Object dataObj = Object::New(env);
        dataObj.Set("name", String::New(env, name));
        dataObj.Set("path", String::New(env, path));
        // dataObj.Set("gvfs_path", String::New(env, gvfs_path));
        dataObj.Set("type", String::New(env, type_c));

        resultArray.Set((uint32_t)c++, dataObj);
    }

    if (mounts) g_list_free_full(mounts, g_object_unref);
    g_object_unref(monitor);

    // Invoke callback with (null, resultArray)
    callback.MakeCallback(env.Global(), { env.Null(), resultArray });

    return env.Undefined();
}

void connect_network_drive_callback(GObject *source_object, GAsyncResult *res, void* user_data) {
    Napi::FunctionReference* callbackRef = static_cast<Napi::FunctionReference*>(user_data);
    if (callbackRef == nullptr) return;

    Napi::Env env = callbackRef->Env();
    Napi::HandleScope scope(env);


    GError *error = nullptr;
    GFile *location = G_FILE(source_object);
    gboolean mounted = g_file_mount_enclosing_volume_finish(location, res, &error);

    if (!mounted || error) {
        // Return the actual error if available, otherwise a fallback message
        const char* msg = (error && error->message) ? error->message : "Failed to mount network drive (unknown error)";
        callbackRef->Value().MakeCallback(env.Global(), {
            Napi::Error::New(env, msg).Value(),
            env.Undefined()
        });
        if (error) g_error_free(error);
    } else {
        Napi::Object dataObj = Napi::Object::New(env);
        dataObj.Set("name", Napi::String::New(env, "connected"));
        callbackRef->Value().MakeCallback(env.Global(), { env.Null(), dataObj });
    }

    g_object_unref(location);

    // Fix 1: Clean up the reference
    callbackRef->Reset();
    delete callbackRef;
}

Value connect_network_drive(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || !info[0].IsString() || !info[info.Length() - 1].IsFunction()) {
        TypeError::New(env, "Invalid arguments. Expected hostname (string) and callback (function), with optional port, username, password, ssh_key, and type").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    std::string hostname = info[0].As<String>().Utf8Value();
    int port = (info.Length() > 2 && info[1].IsNumber()) ? info[1].As<Number>().Int32Value() : 0;
    std::string username = (info.Length() > 3 && info[2].IsString()) ? info[2].As<String>().Utf8Value() : "";
    std::string password = (info.Length() > 4 && info[3].IsString()) ? info[3].As<String>().Utf8Value() : "";
    int ssh_key = (info.Length() > 5 && info[4].IsNumber()) ? info[4].As<Number>().Int32Value() : 0;
    std::string cmd_type = (info.Length() > 6 && info[5].IsString()) ? info[5].As<String>().Utf8Value() : "sftp";
    Function callback = info[info.Length() - 1].As<Function>();

    printf("type: %s, ssh_key: %d, port: %d \n", cmd_type.c_str(), ssh_key, port);

    GFile *location = nullptr;
    char *uri_str = nullptr;

    // Set up mount operation
    GMountOperation *mount_operation = g_mount_operation_new();

    if (strncmp(cmd_type.c_str(), "ssh", 3) == 0 && ssh_key) {
        printf("Using SSH key\n");
        if (port > 0) {
            uri_str = g_strdup_printf("sftp://%s@%s:%d/", username.c_str(), hostname.c_str(), port);
        } else {
            uri_str = g_strdup_printf("sftp://%s@%s/", username.c_str(), hostname.c_str());
        }
    } else if (strncmp(cmd_type.c_str(), "smb", 3) == 0) {
        if (port > 0) {
            uri_str = g_strdup_printf("smb://%s:%s@%s:%d/", username.c_str(), password.c_str(), hostname.c_str(), port);
        } else {
            uri_str = g_strdup_printf("smb://%s:%s@%s/", username.c_str(), password.c_str(), hostname.c_str());
        }
    } else {
        // default to sftp with username/password if ssh_key not provided or type is sftp
        if (port > 0) {
            uri_str = g_strdup_printf("sftp://%s@%s:%d/", username.c_str(), hostname.c_str(), port);
        } else {
            uri_str = g_strdup_printf("sftp://%s@%s/", username.c_str(), hostname.c_str());
        }
        if (!username.empty()) g_mount_operation_set_username(mount_operation, username.c_str());
        if (!password.empty()) g_mount_operation_set_password(mount_operation, password.c_str());
    }

    if (uri_str != nullptr) {
        location = g_file_new_for_uri(uri_str);
        g_free(uri_str);
    }

    if (location == nullptr) {
        std::string msg = "Failed to create GFile for URI.";
        if (uri_str != nullptr) {
            msg += " URI: " + std::string(uri_str);
        }
        Error::New(env, msg).ThrowAsJavaScriptException();
        g_object_unref(mount_operation);
        return env.Undefined();
    }

    Napi::FunctionReference* callbackRef = new Napi::FunctionReference();
    callbackRef->Reset(callback, 1);

    // Perform the asynchronous mount operation
    g_file_mount_enclosing_volume(location,
                                  G_MOUNT_MOUNT_NONE,
                                  mount_operation,
                                  nullptr, // cancellable
                                  GAsyncReadyCallback(connect_network_drive_callback),
                                  callbackRef);

    // mount_operation is immediately unreferenced after starting the async operation.
    // location will be unreferenced in the async callback.
    g_object_unref(mount_operation);

    return env.Undefined();
}

// List mounts
Value get_mounts(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsFunction()) {
        TypeError::New(env, "Wrong arguments. Expected callback function.").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    Function callback = info[0].As<Function>();
    Array resultArray = Array::New(env);

    // GError *error = NULL;
    GList *mounts = NULL, *iter = NULL;
    GList *volumes = NULL;
    const char* type = nullptr;
    int c = 0;

    GVolumeMonitor* monitor = g_volume_monitor_get();
    if (!monitor) {
        Error::New(env, "Failed to get GVolumeMonitor").ThrowAsJavaScriptException();
        return env.Undefined();
    }

    mounts = g_volume_monitor_get_mounts(monitor);
    volumes = g_volume_monitor_get_volumes(monitor);

    GHashTable* mountHash = g_hash_table_new(g_str_hash, g_str_equal);

    // Iterate volumes
    for (iter = volumes; iter != NULL; iter = iter->next) {
        GVolume *volume = G_VOLUME(iter->data);
        if (volume == nullptr) continue;

        const gchar *name = g_volume_get_name(volume);
        const char* path = "";
        GMount* mount = g_volume_get_mount(volume);
        if (mount != NULL) {
            GFile *mount_path = g_mount_get_root(mount);
            if (mount_path != NULL) {
                const char* p = g_file_get_path(mount_path);
                if (p) path = p;
                g_object_unref(mount_path);
            }
            g_object_unref(mount);
        }

        const char* root = "";
        GFile* activation_root = g_volume_get_activation_root(volume);
        if (activation_root != NULL) {
            const char* r = g_file_get_uri(activation_root);
            if (r) root = r;
            g_object_unref(activation_root);
        }

        Object deviceObj = Object::New(env);
        deviceObj.Set("name", String::New(env, name ? name : ""));
        deviceObj.Set("path", String::New(env, path ? path : ""));

        type = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_CLASS);
        if (type != NULL) {
            deviceObj.Set("type", String::New(env, type));
        }

        resultArray.Set((uint32_t)c++, deviceObj);

        if (name) g_hash_table_insert(mountHash, (gpointer)name, (gpointer)volume);
    }

    // Iterate mounts
    for (iter = mounts; iter != NULL; iter = iter->next) {
        GMount* mount = G_MOUNT(iter->data);
        if (!mount) continue;
        if (g_mount_is_shadowed(mount)) continue;

        const char* name = g_mount_get_name(mount);
        const char* path = "";
        const char* uuid = "";
        const char* root = "";

        GFile *mount_path = g_mount_get_root(mount);
        if (mount_path != NULL) {
            const char* p = g_file_get_path(mount_path);
            if (p) path = p;
            g_object_unref(mount_path);
        }

        GVolume* volume = nullptr;
        if (name) {
            volume = (GVolume*)g_hash_table_lookup(mountHash, name);
        }

        if (volume != NULL) {
            GFile *activation_root = g_volume_get_activation_root(volume);
            uuid = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_UUID);
            if (activation_root != NULL) {
                const char* r = g_file_get_path(activation_root);
                if (r) root = r;
                g_object_unref(activation_root);
            }
        }

        bool uuid_empty = (uuid == NULL) || (uuid[0] == '\0');
        bool root_empty = (root == NULL) || (root[0] == '\0');

        // Avoid duplicating entries already added from the volumes list.
        // Only add a mount here when it represents a network-style mount
        // AND it wasn't already reported via the volumes iteration.
        if (uuid_empty && root_empty) {
            if (volume != NULL) {
                // already added in volumes loop; skip to avoid duplicate
                continue;
            }

            Object deviceObj = Object::New(env);
            deviceObj.Set("name", String::New(env, name ? name : ""));
            deviceObj.Set("path", String::New(env, path ? path : ""));
            deviceObj.Set("uuid", String::New(env, uuid ? uuid : ""));
            deviceObj.Set("root", String::New(env, root ? root : ""));

            type = nullptr;
            if (volume) type = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_CLASS);
            if (type == nullptr) type = "network";
            deviceObj.Set("type", String::New(env, type));

            resultArray.Set((uint32_t)c++, deviceObj);
        }
    }

    if (mounts) g_list_free_full(mounts, g_object_unref);
    if (volumes) g_list_free_full(volumes, g_object_unref);
    g_object_unref(monitor);
    if (mountHash) g_hash_table_destroy(mountHash);

    callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    return env.Undefined();
}

Value find(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() < 2 || info.Length() > 4) {
        TypeError::New(env, "Invalid arguments. Expected (query, callback), (query, sourcePath, callback), (query, options, callback), or (query, sourcePath, options, callback).").ThrowAsJavaScriptException();
        return env.Null();
    }

    if (!info[0].IsString()) {
        TypeError::New(env, "First argument must be a string query.").ThrowAsJavaScriptException();
        return env.Null();
    }

    // last argument must be callback
    if (!info[info.Length() - 1].IsFunction()) {
        TypeError::New(env, "Last argument must be a callback function.").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string query = info[0].As<String>().Utf8Value();
    Function callback = info[info.Length() - 1].As<Function>();

    std::string sourcePath = "";
    Object filterOptions;
    bool hasFilterOptions = false;

    if (info.Length() >= 3) {
        if (info[1].IsString()) {
            sourcePath = info[1].As<String>().Utf8Value();
            if (info.Length() == 4) {
                if (!info[2].IsObject()) {
                    TypeError::New(env, "Third argument must be an options object when provided.").ThrowAsJavaScriptException();
                    return env.Null();
                }
                filterOptions = info[2].As<Object>();
                hasFilterOptions = true;
            }
        } else if (info[1].IsObject()) {
            if (info.Length() != 3) {
                TypeError::New(env, "Invalid arguments. Options without a source path must use (query, options, callback).").ThrowAsJavaScriptException();
                return env.Null();
            }
            filterOptions = info[1].As<Object>();
            hasFilterOptions = true;
        } else {
            TypeError::New(env, "Second argument must be a string source path or an options object when provided.").ThrowAsJavaScriptException();
            return env.Null();
        }
    }

    bool hasDateFrom = false;
    bool hasDateTo = false;
    bool hasMinSize = false;
    bool hasMaxSize = false;
    bool hasFolderDepth = false;
    gint64 dateFrom = 0;
    gint64 dateTo = 0;
    gint64 minSize = 0;
    gint64 maxSize = 0;
    int folderDepth = -1; // -1 means unlimited

    auto throw_option_type_error = [&](const std::string& field, const std::string& expected) {
        TypeError::New(env, (field + " must be " + expected + ".").c_str()).ThrowAsJavaScriptException();
    };

    auto parse_int_option = [&](const char* fieldName, int* outValue) {
        if (!hasFilterOptions || !filterOptions.Has(fieldName)) {
            return true;
        }
        Value value = filterOptions.Get(fieldName);
        if (!value.IsNumber()) {
            throw_option_type_error(fieldName, "an integer");
            return false;
        }
        double numericValue = value.As<Number>().DoubleValue();
        if (!std::isfinite(numericValue) || numericValue < 0 || std::floor(numericValue) != numericValue) {
            throw_option_type_error(fieldName, "a non-negative integer");
            return false;
        }
        *outValue = static_cast<int>(numericValue);
        return true;
    };

    auto parse_size_option = [&](const char* fieldName, gint64* outValue) {
        if (!hasFilterOptions || !filterOptions.Has(fieldName)) {
            return true;
        }

        Value value = filterOptions.Get(fieldName);
        if (!value.IsNumber()) {
            throw_option_type_error(fieldName, "a finite number");
            return false;
        }

        double numericValue = value.As<Number>().DoubleValue();
        if (!std::isfinite(numericValue) || numericValue < 0) {
            throw_option_type_error(fieldName, "a non-negative finite number");
            return false;
        }

        *outValue = static_cast<gint64>(numericValue);
        return true;
    };

    auto parse_date_option = [&](const char* fieldName, gint64* outValue) {
        if (!hasFilterOptions || !filterOptions.Has(fieldName)) {
            return true;
        }

        Value value = filterOptions.Get(fieldName);
        if (value.IsDate()) {
            double milliseconds = value.As<Date>().ValueOf();
            if (!std::isfinite(milliseconds) || milliseconds < 0) {
                throw_option_type_error(fieldName, "a valid Date, ISO-8601 string, or unix timestamp");
                return false;
            }
            *outValue = static_cast<gint64>(milliseconds / 1000.0);
            return true;
        }

        if (value.IsNumber()) {
            double numericValue = value.As<Number>().DoubleValue();
            if (!std::isfinite(numericValue) || numericValue < 0) {
                throw_option_type_error(fieldName, "a valid Date, ISO-8601 string, or unix timestamp");
                return false;
            }
            if (numericValue > 100000000000.0) {
                numericValue /= 1000.0;
            }
            *outValue = static_cast<gint64>(numericValue);
            return true;
        }

        if (value.IsString()) {
            std::string isoValue = value.As<String>().Utf8Value();
            GDateTime* parsed = g_date_time_new_from_iso8601(isoValue.c_str(), NULL);
            if (parsed == NULL) {
                throw_option_type_error(fieldName, "a valid Date, ISO-8601 string, or unix timestamp");
                return false;
            }
            *outValue = g_date_time_to_unix(parsed);
            g_date_time_unref(parsed);
            return true;
        }

        throw_option_type_error(fieldName, "a valid Date, ISO-8601 string, or unix timestamp");
        return false;
    };

    if (!parse_date_option("dateFrom", &dateFrom) ||
        !parse_date_option("dateTo", &dateTo) ||
        !parse_size_option("minSize", &minSize) ||
        !parse_size_option("maxSize", &maxSize) ||
        !parse_int_option("folderDepth", &folderDepth)) {
        return env.Null();
    }

    hasDateFrom = hasFilterOptions && filterOptions.Has("dateFrom");
    hasDateTo = hasFilterOptions && filterOptions.Has("dateTo");
    hasMinSize = hasFilterOptions && filterOptions.Has("minSize");
    hasMaxSize = hasFilterOptions && filterOptions.Has("maxSize");
    hasFolderDepth = hasFilterOptions && filterOptions.Has("folderDepth");

    if (hasDateFrom && hasDateTo && dateFrom > dateTo) {
        TypeError::New(env, "dateFrom must be less than or equal to dateTo.").ThrowAsJavaScriptException();
        return env.Null();
    }

    if (hasMinSize && hasMaxSize && minSize > maxSize) {
        TypeError::New(env, "minSize must be less than or equal to maxSize.").ThrowAsJavaScriptException();
        return env.Null();
    }

    Array resultArray = Array::New(env);
    uint32_t index = 0;
    constexpr uint32_t FIND_RESULT_LIMIT = 1000;

    GFile* root = nullptr;
    std::string rootPath = "";
    std::string rootUri = "";

    if (!sourcePath.empty()) {
        char* scheme = g_uri_parse_scheme(sourcePath.c_str());
        if (scheme != nullptr) {
            g_free(scheme);
            root = g_file_new_for_uri(sourcePath.c_str());
        } else {
            root = g_file_new_for_path(sourcePath.c_str());
        }

        if (!root) {
            callback.MakeCallback(env.Global(), { Error::New(env, "Failed to create GFile for source path").Value(), env.Undefined() });
            return env.Undefined();
        }

        char* root_path_c = g_file_get_path(root);
        char* root_uri_c = g_file_get_uri(root);
        rootPath = root_path_c ? root_path_c : "";
        rootUri = root_uri_c ? root_uri_c : "";
        if (root_path_c) g_free(root_path_c);
        if (root_uri_c) g_free(root_uri_c);
    }

    auto is_under_root = [](const std::string& candidate, const std::string& rootValue) {
        if (rootValue.empty()) {
            return true;
        }
        if (candidate == rootValue) {
            return true;
        }
        if (candidate.size() <= rootValue.size()) {
            return false;
        }
        if (candidate.compare(0, rootValue.size(), rootValue) != 0) {
            return false;
        }
        char boundary = candidate[rootValue.size()];
        return boundary == '/' || boundary == '\\';
    };

    std::set<std::string> seen;
    char* query_lower_c = g_utf8_strdown(query.c_str(), -1);
    std::string queryLower = query_lower_c ? query_lower_c : "";
    if (query_lower_c != nullptr) g_free(query_lower_c);

    auto matches_query = [&](const char* value) {
        if (queryLower.empty()) {
            return true;
        }
        if (value == nullptr || value[0] == '\0') {
            return false;
        }

        char* value_lower_c = g_utf8_strdown(value, -1);
        if (value_lower_c == nullptr) {
            return false;
        }

        bool matches = std::string_view(value_lower_c).find(queryLower) != std::string::npos;
        g_free(value_lower_c);
        return matches;
    };

    auto push_file = [&](GFile *file) {
        GError* info_error = nullptr;
        GFileInfo* file_info = g_file_query_info(file,
                                                 FILE_INFO_ATTRIBUTES,
                                                 G_FILE_QUERY_INFO_NONE,
                                                 NULL,
                                                 &info_error);
        if (file_info == nullptr) {
            if (info_error) g_error_free(info_error);
            return;
        }

        char* href_c = g_file_get_path(file);
        char* uri_c = g_file_get_uri(file);
        std::string dedupe_key = href_c ? href_c : (uri_c ? uri_c : "");

        if (dedupe_key.empty() || seen.find(dedupe_key) != seen.end()) {
            if (href_c) g_free(href_c);
            if (uri_c) g_free(uri_c);
            g_object_unref(file_info);
            return;
        }

        if (!sourcePath.empty()) {
            bool allowed = false;
            if (href_c != nullptr && !rootPath.empty()) {
                allowed = is_under_root(href_c, rootPath);
            }
            if (!allowed && uri_c != nullptr && !rootUri.empty()) {
                allowed = is_under_root(uri_c, rootUri);
            }
            if (!allowed) {
                if (href_c) g_free(href_c);
                if (uri_c) g_free(uri_c);
                g_object_unref(file_info);
                return;
            }
        }

        bool hasSize = g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_SIZE);
        gint64 size = hasSize ? g_file_info_get_size(file_info) : 0;

        GDateTime* mtime_dt = g_file_info_get_modification_date_time(file_info);
        bool hasMtime = mtime_dt != NULL;
        gint64 mtime = hasMtime ? g_date_time_to_unix(mtime_dt) : 0;

        if ((hasMinSize && (!hasSize || size < minSize)) ||
            (hasMaxSize && (!hasSize || size > maxSize)) ||
            (hasDateFrom && (!hasMtime || mtime < dateFrom)) ||
            (hasDateTo && (!hasMtime || mtime > dateTo))) {
            if (mtime_dt != NULL) g_date_time_unref(mtime_dt);
            if (href_c) g_free(href_c);
            if (uri_c) g_free(uri_c);
            g_object_unref(file_info);
            return;
        }

        seen.insert(dedupe_key);

        const char* filename = g_file_info_get_name(file_info);
        const char* display_name = g_file_info_get_display_name(file_info);
        GFile* parent = g_file_get_parent(file);
        char* location_c = parent ? g_file_get_path(parent) : nullptr;

        gboolean is_hidden = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN)) {
            is_hidden = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN);
        }
        gboolean is_directory = g_file_info_get_file_type(file_info) == G_FILE_TYPE_DIRECTORY;

        const char* mimetype = nullptr;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE)) {
            mimetype = g_file_info_get_content_type(file_info);
        }

        gboolean is_symlink = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK)) {
            is_symlink = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK);
        }

        gboolean is_writeable = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE)) {
            is_writeable = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE);
        }

        gboolean is_readable = FALSE;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ)) {
            is_readable = g_file_info_get_attribute_boolean(file_info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ);
        }

        const char* fs_type = nullptr;
        if (g_file_info_has_attribute(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_TYPE)) {
            fs_type = g_file_info_get_attribute_string(file_info, G_FILE_ATTRIBUTE_FILESYSTEM_TYPE);
        }
        std::string filesystem = fs_type ? fs_type : "unknown";

        Object fileObj = Object::New(env);
        fileObj.Set("name", String::New(env, filename ? filename : ""));
        fileObj.Set("display_name", String::New(env, display_name ? display_name : ""));
        fileObj.Set("href", String::New(env, href_c ? href_c : ""));
        fileObj.Set("location", String::New(env, location_c ? location_c : ""));
        fileObj.Set("is_dir", Boolean::New(env, is_directory));
        fileObj.Set("is_hidden", Boolean::New(env, is_hidden));
        fileObj.Set("is_readable", Boolean::New(env, is_readable));
        fileObj.Set("is_writable", Boolean::New(env, is_writeable));
        fileObj.Set("is_symlink", Boolean::New(env, is_symlink));
        fileObj.Set("filesystem", String::New(env, filesystem));

        if (mimetype != nullptr) {
            fileObj.Set("content_type", String::New(env, mimetype));
        }

        if (hasSize) {
            fileObj.Set("size", Number::New(env, static_cast<double>(size)));
        }

        if (hasMtime) {
            fileObj.Set("mtime", Number::New(env, static_cast<double>(mtime)));
            g_date_time_unref(mtime_dt);
        }

        GDateTime* atime_dt = g_file_info_get_access_date_time(file_info);
        if (atime_dt != NULL) {
            gint64 atime = g_date_time_to_unix(atime_dt);
            fileObj.Set("atime", Number::New(env, static_cast<double>(atime)));
            g_date_time_unref(atime_dt);
        }

        GDateTime* ctime_dt = g_file_info_get_creation_date_time(file_info);
        if (ctime_dt != NULL) {
            gint64 ctime = g_date_time_to_unix(ctime_dt);
            fileObj.Set("ctime", Number::New(env, static_cast<double>(ctime)));
            g_date_time_unref(ctime_dt);
        }

        resultArray.Set(index++, fileObj);

        if (location_c) g_free(location_c);
        if (href_c) g_free(href_c);
        if (uri_c) g_free(uri_c);
        if (parent) g_object_unref(parent);
        g_object_unref(file_info);
    };

    auto run_filesystem_fallback = [&]() -> std::string {
        const char* fallbackRootPath = nullptr;
        GFile* fallbackRoot = nullptr;

        if (root != nullptr) {
            fallbackRoot = G_FILE(g_object_ref(root));
        } else {
            fallbackRootPath = g_get_home_dir();
            if (fallbackRootPath == nullptr || fallbackRootPath[0] == '\0') {
                return "Fallback search requires a readable home directory";
            }
            fallbackRoot = g_file_new_for_path(fallbackRootPath);
        }

        if (fallbackRoot == nullptr) {
            return "Failed to create fallback search root";
        }

        std::function<void(GFile*, int)> walk_directory;
        walk_directory = [&](GFile* directory, int depth) {
            if (index >= FIND_RESULT_LIMIT) {
                return;
            }
            if (folderDepth >= 0 && depth > folderDepth) {
                return;
            }

            GError* enum_error = nullptr;
            GFileEnumerator* enumerator = g_file_enumerate_children(
                directory,
                FILE_INFO_ATTRIBUTES,
                G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
                NULL,
                &enum_error
            );

            if (enumerator == nullptr) {
                if (enum_error != nullptr) {
                    g_error_free(enum_error);
                }
                return;
            }

            while (index < FIND_RESULT_LIMIT) {
                GFileInfo* child_info = g_file_enumerator_next_file(enumerator, NULL, &enum_error);
                if (child_info == nullptr) {
                    break;
                }

                GFile* child = g_file_enumerator_get_child(enumerator, child_info);
                const char* name = g_file_info_get_name(child_info);
                const char* display_name = g_file_info_get_display_name(child_info);
                GFileType child_type = g_file_info_get_file_type(child_info);

                if (matches_query(name) || matches_query(display_name)) {
                    push_file(child);
                }

                if (child_type == G_FILE_TYPE_DIRECTORY) {
                    walk_directory(child, depth + 1);
                }

                g_object_unref(child_info);
                g_object_unref(child);

                if (enum_error != nullptr || index >= FIND_RESULT_LIMIT) {
                    break;
                }
            }

            if (enum_error != nullptr) {
                g_error_free(enum_error);
            }
            g_object_unref(enumerator);
        };

        walk_directory(fallbackRoot, 0);
        g_object_unref(fallbackRoot);
        return "";
    };

    // #if HAVE_TRACKER_LIB
    // std::string qEscaped;
    // qEscaped.reserve(query.size());
    // for (char c : query) {
    //     if (c == '\\' || c == '\'') {
    //         qEscaped += '\\';
    //     }
    //     qEscaped += c;
    // }

    // std::string sparql =
    //     "PREFIX nfo: <http://www.semanticdesktop.org/ontologies/2007/03/22/nfo#>\n"
    //     "SELECT DISTINCT ?uri WHERE {\n"
    //     "  ?uri a nfo:FileDataObject ;\n"
    //     "       nfo:fileName ?name .\n"
    //     "  FILTER(CONTAINS(LCASE(?name), LCASE('" + qEscaped + "')))\n"
    //     "}\n"
    //     "LIMIT 1000\n";

    // constexpr int FIND_TRACKER_TIMEOUT_MS = 8000;
    // auto start_watchdog = [&](GCancellable* cancellable, int timeout_ms) {
    //     auto done = std::make_shared<std::atomic<bool>>(false);
    //     g_object_ref(cancellable);
    //     std::thread([cancellable, done, timeout_ms]() {
    //         std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
    //         if (!done->load(std::memory_order_acquire)) {
    //             g_cancellable_cancel(cancellable);
    //         }
    //         g_object_unref(cancellable);
    //     }).detach();
    //     return done;
    // };

    // auto tracker_error_message = [](GError* err, const char* fallback) {
    //     std::string msg = (err && err->message) ? err->message : fallback;
    //     if (err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
    //         msg = "Tracker operation timed out";
    //     }
    //     return msg;
    // };

    // const char* dbus_session = g_getenv("DBUS_SESSION_BUS_ADDRESS");
    // if (dbus_session == nullptr || dbus_session[0] == '\0') {
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // GError* bus_error = nullptr;
    // GCancellable* bus_cancellable = g_cancellable_new();
    // auto bus_done = start_watchdog(bus_cancellable, 2000);
    // GDBusConnection* session_bus = g_bus_get_sync(G_BUS_TYPE_SESSION, bus_cancellable, &bus_error);
    // bus_done->store(true, std::memory_order_release);
    // g_object_unref(bus_cancellable);
    // if (bus_error != nullptr || session_bus == nullptr) {
    //     std::string msg = tracker_error_message(bus_error, "Failed to connect to session D-Bus");
    //     if (bus_error) g_error_free(bus_error);
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, msg + "; fallback failed: " + fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // bus_error = nullptr;
    // GCancellable* owner_cancellable = g_cancellable_new();
    // auto owner_done = start_watchdog(owner_cancellable, 2000);
    // GVariant* owner_variant = g_dbus_connection_call_sync(
    //     session_bus,
    //     "org.freedesktop.DBus",
    //     "/org/freedesktop/DBus",
    //     "org.freedesktop.DBus",
    //     "NameHasOwner",
    //     g_variant_new("(s)", "org.freedesktop.Tracker3.Miner.Files"),
    //     G_VARIANT_TYPE("(b)"),
    //     G_DBUS_CALL_FLAGS_NONE,
    //     1500,
    //     owner_cancellable,
    //     &bus_error);
    // owner_done->store(true, std::memory_order_release);
    // g_object_unref(owner_cancellable);

    // if (bus_error != nullptr || owner_variant == nullptr) {
    //     std::string msg = tracker_error_message(bus_error, "Failed to query session D-Bus owner for Tracker miner");
    //     if (bus_error) g_error_free(bus_error);
    //     g_object_unref(session_bus);
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, msg + "; fallback failed: " + fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // gboolean has_owner = FALSE;
    // g_variant_get(owner_variant, "(b)", &has_owner);
    // g_variant_unref(owner_variant);
    // if (!has_owner) {
    //     g_object_unref(session_bus);
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, std::string("Tracker miner service is unavailable on the session bus; fallback failed: ") + fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // GError* tracker_error = nullptr;
    // TrackerSparqlConnection *conn = tracker_sparql_connection_bus_new("org.freedesktop.Tracker3.Miner.Files", NULL, session_bus, &tracker_error);
    // g_object_unref(session_bus);
    // if (tracker_error != nullptr || conn == nullptr) {
    //     std::string msg = tracker_error_message(tracker_error, "Failed to connect to Tracker library");
    //     if (tracker_error) g_error_free(tracker_error);
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, msg + "; fallback failed: " + fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // tracker_error = nullptr;
    // GCancellable* query_cancellable = g_cancellable_new();
    // auto query_done = start_watchdog(query_cancellable, FIND_TRACKER_TIMEOUT_MS);
    // TrackerSparqlCursor *cursor = tracker_sparql_connection_query(conn, sparql.c_str(), query_cancellable, &tracker_error);
    // query_done->store(true, std::memory_order_release);
    // g_object_unref(query_cancellable);
    // if (tracker_error != nullptr || cursor == nullptr) {
    //     std::string msg = tracker_error_message(tracker_error, "Tracker query failed");
    //     if (tracker_error) g_error_free(tracker_error);
    //     g_object_unref(conn);
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, msg + "; fallback failed: " + fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // tracker_error = nullptr;
    // GCancellable* iter_cancellable = g_cancellable_new();
    // auto iter_done = start_watchdog(iter_cancellable, FIND_TRACKER_TIMEOUT_MS);
    // while (tracker_sparql_cursor_next(cursor, iter_cancellable, &tracker_error)) {
    //     const char *uri_c = tracker_sparql_cursor_get_string(cursor, 0, NULL);
    //     if (uri_c == nullptr || uri_c[0] == '\0') {
    //         continue;
    //     }

    //     GFile* file = nullptr;
    //     char* scheme = g_uri_parse_scheme(uri_c);
    //     if (scheme != nullptr) {
    //         g_free(scheme);
    //         file = g_file_new_for_uri(uri_c);
    //     } else {
    //         file = g_file_new_for_path(uri_c);
    //     }

    //     if (file != nullptr) {
    //         push_file(file);
    //         g_object_unref(file);
    //     }
    // }
    // iter_done->store(true, std::memory_order_release);
    // g_object_unref(iter_cancellable);

    // if (tracker_error != nullptr) {
    //     std::string msg = tracker_error_message(tracker_error, "Tracker cursor iteration failed");
    //     g_error_free(tracker_error);
    //     g_object_unref(cursor);
    //     g_object_unref(conn);
    //     std::string fallback_error = run_filesystem_fallback();
    //     if (!fallback_error.empty()) {
    //         if (root) g_object_unref(root);
    //         callback.MakeCallback(env.Global(), { Error::New(env, msg + "; fallback failed: " + fallback_error).Value(), env.Undefined() });
    //         return env.Undefined();
    //     }
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    //     return env.Undefined();
    // }

    // g_object_unref(cursor);
    // g_object_unref(conn);
    // #else
    // (void)push_file;
    // std::string fallback_error = run_filesystem_fallback();
    // if (!fallback_error.empty()) {
    //     if (root) g_object_unref(root);
    //     callback.MakeCallback(env.Global(), { Error::New(env, std::string("find requires tracker-sparql development headers/libraries at build time; fallback failed: ") + fallback_error).Value(), env.Undefined() });
    //     return env.Undefined();
    // }
    // if (root) g_object_unref(root);
    // callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    // return env.Undefined();
    // #endif

    if (index == 0) {
        std::string fallback_error = run_filesystem_fallback();
        if (!fallback_error.empty()) {
            if (root) g_object_unref(root);
            callback.MakeCallback(env.Global(), { Error::New(env, fallback_error).Value(), env.Undefined() });
            return env.Undefined();
        }
    }

    if (root) g_object_unref(root);
    callback.MakeCallback(env.Global(), { env.Null(), resultArray });
    return env.Undefined();
}




// Module initialization
Object Init(Env env, Object exports) {
    exports.Set("ls", Function::New(env, ls));
    exports.Set("get_file", Function::New(env, get_file));
    exports.Set("get_file_icon", Function::New(env, get_file_icon));
    exports.Set("get_file_icon_path", Function::New(env, get_file_icon_path));
    exports.Set("get_file_icon_data_url", Function::New(env, get_file_icon_data_url));
    exports.Set("cp", Function::New(env, cp));
    exports.Set("cp_async", Function::New(env, cp_async));
    exports.Set("cp_cancel", Function::New(env, cp_cancel));
    exports.Set("mkdir", Function::New(env, mkdir));
    exports.Set("mv", Function::New(env, mv));
    exports.Set("rm", Function::New(env, rm));
    exports.Set("rm_async", Function::New(env, rm_async));
    exports.Set("rm_cancel", Function::New(env, rm_cancel));
    exports.Set("mount", Function::New(env, mount));
    exports.Set("umount", Function::New(env, umount));
    // exports.Set("mount_drive", Function::New(env, mount_drive));
    exports.Set("monitor", Function::New(env, monitor));
    exports.Set("open_with", Function::New(env, open_with));
    exports.Set("du", Function::New(env, du));
    exports.Set("count", Function::New(env, count));
    exports.Set("disk_stats", Function::New(env, disk_stats));
    exports.Set("watch", Function::New(env, watch));
    exports.Set("stop_watch", Function::New(env, stop_watch));
    exports.Set("exec", Function::New(env, exec));
    exports.Set("set_execute", Function::New(env, set_execute));
    exports.Set("clear_execute", Function::New(env, clear_execute));
    exports.Set("exists", Function::New(env, exists));
    exports.Set("get_drives", Function::New(env, get_drives));
    exports.Set("get_mounts", Function::New(env, get_mounts));
    exports.Set("connect_network_drive", Function::New(env, connect_network_drive));
    exports.Set("find", Function::New(env, find));
    return exports;
}

NODE_API_MODULE(gio, Init)