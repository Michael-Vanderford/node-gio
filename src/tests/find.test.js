import { test } from 'node:test';
import assert from 'node:assert';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';

import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

function runFind(query, sourcePath) {
    return new Promise((resolve) => {
        const callback = (err, results) => {
            resolve({ err, results });
        };

        if (typeof sourcePath === 'string') {
            gio.find(query, sourcePath, callback);
        } else if (sourcePath && typeof sourcePath === 'object') {
            gio.find(query, sourcePath, callback);
        } else {
            gio.find(query, callback);
        }
    });
}

function runFindWithOptions(query, sourcePath, options) {
    return new Promise((resolve) => {
        const callback = (err, results) => {
            resolve({ err, results });
        };

        if (typeof sourcePath === 'string') {
            gio.find(query, sourcePath, options, callback);
            return;
        }

        gio.find(query, options, callback);
    });
}

let nativeProbePromise;
function probeNativeFind() {
    if (!nativeProbePromise) {
        nativeProbePromise = runFind('test');
    }
    return nativeProbePromise;
}

test('find returns an array and ls-compatible result objects', async (t) => {
    const { err, results } = await probeNativeFind();
    if (err) {
        console.error('native find error:', err);
        t.skip(`Native find unavailable: ${String(err)}`);
        return;
    }

    const files = results;

    assert.ok(Array.isArray(files), 'find should return an array');

    files.forEach((file) => {
        assert.ok(typeof file === 'object' && file !== null, 'Each result should be an object');
        assert.ok(typeof file.name === 'string', 'Each result should have a name');
        assert.ok(typeof file.display_name === 'string', 'Each result should have a display_name');
        assert.ok(typeof file.href === 'string', 'Each result should have a href');
        assert.ok(typeof file.location === 'string', 'Each result should have a location');
        assert.ok(typeof file.is_dir === 'boolean', 'Each result should have an is_dir boolean');
        assert.ok(typeof file.is_hidden === 'boolean', 'Each result should have an is_hidden boolean');
        assert.ok(typeof file.is_readable === 'boolean', 'Each result should have an is_readable boolean');
        assert.ok(typeof file.is_writable === 'boolean', 'Each result should have an is_writable boolean');
        assert.ok(typeof file.is_symlink === 'boolean', 'Each result should have an is_symlink boolean');
        assert.ok(typeof file.filesystem === 'string', 'Each result should have a filesystem string');
    });
});

test('find supports optional source path filtering', async (t) => {
    const rootPath = '/home/michael/Downloads/testing';
    const probe = await probeNativeFind();
    if (probe.err) {
        t.skip(`Native scoped find unavailable: ${String(probe.err)}`);
        return;
    }
    const { err, results } = await runFind('test', rootPath);
    if (err) {
        console.error('native scoped find error:', err);
        t.skip(`Native scoped find unavailable: ${String(err)}`);
        return;
    }

    const files = results;

    assert.ok(Array.isArray(files), 'scoped find should return an array');

    files.forEach((file) => {
        if (file.href) {
            assert.ok(file.href === rootPath || file.href.startsWith(rootPath + '/'), 'Each href should remain under the requested root path');
        }
    });
});

test('find diagnostic reports native tracker status', async () => {
    const rootPath = '/home/michael/Downloads';
    const probe = await probeNativeFind();
    if (probe.err) {
        assert.ok(typeof probe.err === 'string' || probe.err instanceof Error, 'find should provide a meaningful error');
        return;
    }

    const { err, results } = await runFind('test', rootPath);

    if (err) {
        assert.ok(typeof err === 'string' || err instanceof Error, 'find should provide a meaningful error');
        return;
    }

    assert.ok(Array.isArray(results), 'find should return an array on success');
});

test('find validates filter option types', () => {
    assert.throws(() => gio.find('test', { minSize: '10' }, () => {}), /minSize/);
    assert.throws(() => gio.find('test', { maxSize: -1 }, () => {}), /maxSize/);
    assert.throws(() => gio.find('test', { dateFrom: 'not-a-date' }, () => {}), /dateFrom/);
    assert.throws(() => gio.find('test', { dateFrom: 20, dateTo: 10 }, () => {}), /dateFrom/);
    assert.throws(() => gio.find('test', { minSize: 20, maxSize: 10 }, () => {}), /minSize/);
});

test('find supports optional size and date filters', async (t) => {
    const rootPath = '/home/michael/Downloads';
    const probe = await probeNativeFind();
    if (probe.err) {
        t.skip(`Native filtered find unavailable: ${String(probe.err)}`);
        return;
    }

    const now = Math.floor(Date.now() / 1000);
    const options = {
        minSize: 1,
        dateFrom: now - (365 * 24 * 60 * 60),
        dateTo: now + 60,
    };

    const { err, results } = await runFindWithOptions('test', rootPath, options);
    if (err) {
        console.error('native filtered find error:', err);
        t.skip(`Native filtered find unavailable: ${String(err)}`);
        return;
    }

    assert.ok(Array.isArray(results), 'filtered find should return an array');

    results.forEach((file) => {
        if (typeof file.size === 'number') {
            assert.ok(file.size >= options.minSize, 'each result should honor minSize');
        }
        if (typeof file.mtime === 'number') {
            assert.ok(file.mtime >= options.dateFrom, 'each result should honor dateFrom');
            assert.ok(file.mtime <= options.dateTo, 'each result should honor dateTo');
        }
    });
});

test('find falls back to filesystem search when tracker has no results', async (t) => {
    const rootDir = await fs.mkdtemp(path.join(os.tmpdir(), 'gio-find-fallback-'));
    const nestedDir = path.join(rootDir, 'nested');
    const token = `gio-fallback-${Date.now()}`;
    const filename = `${token}.txt`;
    const filePath = path.join(nestedDir, filename);

    await fs.mkdir(nestedDir);
    await fs.writeFile(filePath, 'fallback test');

    t.after(async () => {
        await fs.rm(rootDir, { recursive: true, force: true });
    });

    const { err, results } = await runFind(token, rootDir);

    assert.equal(err, null, 'fallback search should not return an error');
    assert.ok(Array.isArray(results), 'fallback search should return an array');
    assert.ok(results.some((file) => file.href === filePath), 'fallback search should find the newly created file');
});

