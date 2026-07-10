/**
 * libgio-node: C++ libgio utility for node
 *
 * NOTE: This is a native C++ addon. It must be used in a Node.js environment
 * (e.g., Server-side in Next.js/React apps). It cannot be used in the browser.
 */

export interface FileInfo {
    name: string;
    display_name: string;
    href: string;
    location: string;
    is_dir: boolean;
    is_hidden: boolean;
    is_readable: boolean;
    is_writable: boolean;
    is_symlink: boolean;
    filesystem: string;
    content_type?: string;
    size?: number;
    mtime?: number;
    atime?: number;
    ctime?: number;
    owner?: string;
    group?: string;
    permissions?: number;
    is_execute?: boolean;
}

export interface IconInfo {
    icon: string;
    names: string[];
    symbolic_icon: string;
    symbolic_names: string[];
}

export interface IconPathInfo {
    icon_path: string;
    symbolic_icon_path: string;
}

export interface CopyProgress {
    current_num_bytes: number;
    bytes_copied: number;
    total_bytes: number;
    completed?: boolean;
}

export interface GioModule {
    ls(path: string, callback: (err: Error | null, files: FileInfo[]) => void): void;
    get_file(path: string): FileInfo;
    get_file_icon(path: string): IconInfo;
    get_file_icon_path(path: string): IconPathInfo;
    get_file_icon_data_url(path: string): string;

    cp(src: string, dest: string): Promise<void>;
    cp_async(src: string, dest: string, callback: (err: Error | null, progress?: CopyProgress) => void): void;
    cp_cancel(): void;

    mkdir(path: string): void;
    mv(src: string, dest: string): void;
    rm(path: string): void;
    rm_async(path: string, callback: (err: Error | null, success?: boolean) => void): void;
    rm_cancel(): void;

    mount(source: string, target: string, options?: any): void;
    umount(target: string): void;

    monitor(path: string, callback: (err: Error | null, event: any) => void): any;
    open_with(path: string): void;
    du(path: string, callback: (err: Error | null, size: number) => void): void;
    count(path: string, callback: (err: Error | null, count: number) => void): void;
    disk_stats(path: string): any;
    watch(path: string, callback: (err: Error | null, event: any) => void): any;
    stop_watch(watcher: any): void;
    exec(command: string, args: string[]): any;
    set_execute(path: string): void;
    clear_execute(path: string): void;
    exists(path: string): boolean;
    get_drives(): any[];
    get_mounts(): any[];
    connect_network_drive(uri: string, options?: any): void;
    find(path: string, pattern: string, callback: (err: Error | null, results: any[]) => void): void;
}

declare const gio: GioModule;

export default gio;
