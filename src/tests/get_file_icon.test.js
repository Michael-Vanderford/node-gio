import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('get_file_icon', () => {

    // const fileIcon = gio.get_file_icon('/home/michael/scripts/get_network.sh');
    // const icon = gio.get_file_icon_path('/home/michael/scripts/get_network.sh')
    const dataUrl = gio.get_file_icon_data_url("/home/michael/Downloads/01-Flat-Remix-Blue-20240201.tar.xz");
    console.log('icon', dataUrl);

})

test('get_file_icon should return icon metadata for files and folders', () => {
    const repoRoot = path.resolve(process.cwd());
    const filePath = path.join(repoRoot, 'readme.md');
    const dirPath = path.join(repoRoot, 'src');

    const fileIcon = gio.get_file_icon(filePath);
    const dirIcon = gio.get_file_icon(dirPath);

    assert.equal(typeof fileIcon, 'object');
    assert.equal(typeof dirIcon, 'object');

    assert.equal(typeof fileIcon.icon, 'string');
    assert.equal(typeof dirIcon.icon, 'string');

    assert.ok(Array.isArray(fileIcon.names), 'file icon names should be an array');
    assert.ok(Array.isArray(dirIcon.names), 'directory icon names should be an array');

    assert.equal(typeof fileIcon.symbolic_icon, 'string');
    assert.equal(typeof dirIcon.symbolic_icon, 'string');
    assert.ok(Array.isArray(fileIcon.symbolic_names), 'file symbolic names should be an array');
    assert.ok(Array.isArray(dirIcon.symbolic_names), 'directory symbolic names should be an array');

    assert.ok(fileIcon.icon.length > 0 || fileIcon.names.length > 0, 'file icon should provide at least one icon identifier');
    assert.ok(dirIcon.icon.length > 0 || dirIcon.names.length > 0, 'directory icon should provide at least one icon identifier');
});

test('get_file_icon_path should return best-effort icon file paths', () => {
    const repoRoot = path.resolve(process.cwd());
    const filePath = path.join(repoRoot, 'readme.md');

    const iconPathInfo = gio.get_file_icon_path(filePath);

    assert.equal(typeof iconPathInfo, 'object');
    assert.equal(typeof iconPathInfo.icon_path, 'string');
    assert.equal(typeof iconPathInfo.symbolic_icon_path, 'string');

    if (iconPathInfo.icon_path.length > 0) {
        assert.ok(path.isAbsolute(iconPathInfo.icon_path), 'resolved icon path should be absolute');
    }

    if (iconPathInfo.symbolic_icon_path.length > 0) {
        assert.ok(path.isAbsolute(iconPathInfo.symbolic_icon_path), 'resolved symbolic icon path should be absolute');
    }
});

test('get_file_icon_data_url should return base64 data URLs from the active theme', () => {
    const repoRoot = path.resolve(process.cwd());
    const filePath = path.join(repoRoot, 'readme.md');

    const result = gio.get_file_icon_data_url(filePath);

    assert.equal(typeof result, 'string');
    if (result.length > 0) {
        assert.ok(result.startsWith('data:image/'), 'icon data URL should use image MIME type');
        assert.ok(result.includes(';base64,'), 'icon data URL should be base64-encoded');
    }
});
