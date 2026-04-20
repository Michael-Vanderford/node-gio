# gio Native Addon Spec (Derived from Current Code)

This document describes the behavior exposed by the current implementation in src/gio.cc.

## Scope

- Platform: Linux (depends on GLib/GIO).
- Runtime surface: Node native addon exports registered in `Init`.
- Error model:
1. Many APIs throw JavaScript exceptions for argument validation and sync failures.
2. Callback-based APIs usually use Node-style `(err, data)`, but some use `(errString)` or callback payload-only patterns.

## Exported API

The addon currently exports these functions:

1. ls
2. get_file
3. get_file_icon
4. get_file_icon_path
5. cp
6. cp_async
7. cp_cancel
8. mkdir
9. mv
10. rm
11. rm_async
12. rm_cancel
13. mount
14. umount
15. monitor
16. open_with
17. du
18. watch
19. stop_watch
20. exec
21. set_execute
22. clear_execute
23. exists
24. get_drives
25. get_mounts
26. connect_network_drive
27. find

## Data Shapes

### File object shape (ls/get_file)

A file object may include:

1. name: string
2. display_name: string
3. href: string
4. location: string
5. is_dir: boolean
6. is_hidden: boolean
7. is_readable: boolean
8. is_writable: boolean
9. is_symlink: boolean
10. filesystem: string (ls only)
11. content_type: string
12. size: number
13. mtime: number (unix seconds)
14. atime: number (unix seconds)
15. ctime: number (unix seconds)
16. owner: string (get_file only)
17. group: string (get_file only)
18. permissions: number (get_file only)
19. is_execute: boolean (get_file only)

### get_file_icon(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns:
1. `icon: string` (serialized icon representation)
2. `names: string[]` (themed icon names when available)
3. `symbolic_icon: string` (serialized symbolic icon representation)
4. `symbolic_names: string[]` (symbolic themed icon names when available)
- Throws: JavaScript Error on query errors.

### get_file_icon_path(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns:
1. `icon_path: string` (best-effort resolved icon file path)
2. `symbolic_icon_path: string` (best-effort resolved symbolic icon file path)
- Notes:
1. Returns empty strings when a concrete icon file cannot be resolved.
2. Uses direct `GFileIcon` paths when available and falls back to themed icon name lookup.
- Throws: JavaScript Error on query errors.

### Drive/mount object shape

Objects from get_drives/get_mounts include variations of:

1. name: string
2. path: string (often URI)
3. type: string
4. uuid: string (get_mounts paths)
5. root: string (get_mounts paths)

## Function Specifications

### ls(pathOrUri, callback)

- Type: async via callback.
- Args:
1. pathOrUri: string
2. callback: function
- Callback:
1. success: callback(null, Array<FileObject>)
2. failure: callback(errorMessageString, null)
- Behavior:
1. Accepts filesystem path or URI.
2. Enumerates immediate children only.

### get_file(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns: FileObject
- Throws: JavaScript Error on query failures.

### mkdir(pathOrUri)

- Type: synchronous.
- Args:
1. pathOrUri: string
- Returns: undefined on success.
- Throws: JavaScript Error on failure.
- Behavior: creates directory with parents.

### cp(src, dest, overwriteFlag?)

- Type: synchronous.
- Args:
1. src: string
2. dest: string
3. overwriteFlag: number optional (`1` enables overwrite)
- Returns: true on success.
- Throws: JavaScript Error on failure.
- Behavior:
1. Supports path and URI.
2. If source is directory, creates destination directory.
3. If source is symlink, creates symlink target at destination.
4. Otherwise copies file data.

### cp_async(src, dest, callback)

- Type: callback-based operation using GIO async copy.
- Args:
1. src: string
2. dest: string
3. callback: function
- Returns: object with `{ cancellable: External<GCancellable> }`.
- Callback:
1. progress path: callback(null, { current_num_bytes, bytes_copied, total_bytes }) from progress callback.
2. completion path: callback(null, { current_num_bytes: 0, bytes_copied: 0, total_bytes: 0, completed: true }) when async copy finishes.
3. error path: callback(errorMessageString).
- Notes:
1. The operation is invoked via `g_file_copy_async` and completed with `g_file_copy_finish`.
2. Cancellation propagates through the normal error callback path from GIO.

### cp_cancel(handle)

- Type: synchronous.
- Args:
1. handle: object returned from cp_async.
- Returns: undefined.
- Behavior: calls `g_cancellable_cancel` on embedded cancellable.

### mv(src, dest, progressCallback?)

- Type: synchronous move with optional progress callback.
- Args:
1. src: string
2. dest: string
3. progressCallback: function optional
- Returns: true on success.
- Throws: JavaScript Error on failure.
- Progress callback receives: callback(null, { current_num_bytes, total_bytes }).

### rm(pathOrUri)

- Type: synchronous.
- Args:
1. pathOrUri: string
- Returns: true on success.
- Throws: JavaScript Error on failures.
- Behavior: checks existence before delete, then deletes file object.

### rm_async(pathOrUri, callback)

- Type: async via callback.
- Args:
1. pathOrUri: string
2. callback: function
- Returns: object with `{ cancellable: External<GCancellable> }`.
- Callback:
1. success: callback(null, true)
2. failure: callback(errorMessageString)
- Behavior:
1. Accepts filesystem path or URI.
2. Starts `g_file_delete_async` with a cancellable handle.
3. Cancellation propagates through the normal error callback path from GIO.

### rm_cancel(handle)

- Type: synchronous.
- Args:
1. handle: object returned from rm_async.
- Returns: undefined.
- Behavior: calls `g_cancellable_cancel` on embedded cancellable.

### mount(driveName, callback)

- Type: async via callback.
- Args:
1. driveName: string
2. callback: function
- Callback:
1. success: callback(null, "Mounted successfully")
2. failure: callback(errorMessageString)
- Behavior: looks up matching volume name and performs async mount.

### umount(target, callback)

- Type: async via callback.
- Args:
1. target: string (mount name, root path, or root URI)
2. callback: function
- Callback:
1. success: callback(null, "Unmounted successfully")
2. failure: callback(errorMessageString)

### monitor(callback)

- Type: event subscription setup.
- Args:
1. callback: function
- Callback payload: callback(deviceNameString)
- Behavior:
1. Hooks to drive-connected/disconnected and mount-added/changed/removed.
2. No stop/unsubscribe API is provided for these monitor handlers.

### open_with(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns: Array of app descriptors with:
1. name
2. display
3. exec
4. cmd
5. mimetype
6. appid
- Throws: JavaScript Error on query errors.

### du(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns: `number` (recursive disk usage in bytes for the specified file or directory)
- Throws: JavaScript Error on query errors.

### count(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns: `{ files: number, folders: number }` (recursive totals)
- Throws: JavaScript Error on query errors.

### disk_stats(pathOrUri)

- Type: synchronous return.
- Args:
1. pathOrUri: string
- Returns: `{ total: number, used: number, free: number }` for the containing filesystem
- Throws: JavaScript Error on query errors.

### watch(pathOrUri, callback)

- Type: event watcher setup.
- Args:
1. pathOrUri: string
2. callback: function
- Callback payload: callback({ event, filename })
- Event values include:
1. created
2. deleted
3. renamed
4. moved
5. moved_in
6. moved_out
7. attribute_changed
8. changed
9. changes_done_hint
10. pre_unmount
11. unmounted
12. unknown
- Behavior:
1. Replaces an existing watcher for the same path.
2. Returns undefined.

### stop_watch(pathOrUri)

- Type: synchronous.
- Args:
1. pathOrUri: string
- Returns: undefined.
- Throws: Error if no monitor exists for that path.

### exec(command, callback)

- Type: async via callback wrapper around popen.
- Args:
1. command: string
2. callback: function
- Callback:
1. success: callback(null, stringArrayLines)
- Throws: JavaScript Error if popen fails.

### set_execute(pathOrUri)

- Type: synchronous.
- Args:
1. pathOrUri: string
- Returns: undefined.
- Behavior: sets execute bits for user/group/other.
- Throws: JavaScript Error on failures.

### clear_execute(pathOrUri)

- Type: synchronous.
- Args:
1. pathOrUri: string
- Returns: undefined.
- Behavior: clears execute bits for user/group/other.
- Throws: JavaScript Error on failures.

### exists(pathOrUri)

- Type: synchronous.
- Args:
1. pathOrUri: string
- Returns: boolean.

### get_drives(callback)

- Type: async via callback.
- Args:
1. callback: function
- Callback:
1. success: callback(null, Array<DriveObject>)

### get_mounts(callback)

- Type: async via callback.
- Args:
1. callback: function
- Callback:
1. success: callback(null, Array<MountObject>)
- Behavior: combines volume and mount info, de-duplicates by heuristics.

### connect_network_drive(host, port, username, password, ssh_key, type, callback)

- Type: async via callback.
- Args:
1. host: string
2. port: number
3. username: string
4. password: string
5. ssh_key: number
6. type: string (`ssh`, `smb`, or fallback)
7. callback: function
- Callback:
1. success: callback(null, { name: "connected" })
2. failure: callback(ErrorObject, undefined)
- Behavior:
1. Builds URI for sftp/smb.
2. Starts async mount with `g_file_mount_enclosing_volume`.

### find(query, callback)
### find(query, sourcePath, callback)
### find(query, options, callback)
### find(query, sourcePath, options, callback)

- Type: async via callback.
- Args:
1. query: string
2. sourcePath: string optional
3. options: object optional
4. callback: function
- Supported options:
1. `dateFrom`: `Date | string | number` optional, compared against `mtime`
2. `dateTo`: `Date | string | number` optional, compared against `mtime`
3. `minSize`: `number` optional, minimum file size in bytes
4. `maxSize`: `number` optional, maximum file size in bytes
- Callback:
1. success: callback(null, Array<FileObjectLike>)
- Behavior:
1. With sourcePath: Tracker results are filtered to the requested subtree.
2. Without sourcePath: attempts Tracker SPARQL query.
3. Size/date filters are applied to result metadata after query resolution.
4. Falls back to recursive GIO filesystem search when Tracker is unavailable, errors, or returns no matches.
5. Without `sourcePath`, fallback search is rooted at the current user's home directory.

## Callback Conventions Summary

Current callbacks are not fully uniform. Consumers should handle these patterns:

1. Node-style `(null, data)` on success for many APIs.
2. String-first error callbacks like `(errorMessageString)` or `(errorMessageString, null)` in several APIs.
3. Object-only event payloads for watch.
4. Single string payload for monitor events.

## Implementation Notes

1. The source includes explicit comments preserving some legacy behavior from prior NAN-based code.
2. Some callback references/monitor references are heap-allocated and intentionally not freed in all paths.
3. URI vs path detection is done repeatedly using `g_uri_parse_scheme`.
4. This spec reflects current behavior, not an idealized API contract.
