import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('count returns file and folder totals', async (t) => {
    const rootDir = await fs.mkdtemp(path.join(os.tmpdir(), 'gio-count-'));
    const dirA = path.join(rootDir, 'a');
    const dirB = path.join(rootDir, 'b');
    const dirNested = path.join(dirA, 'nested');

    await fs.mkdir(dirA);
    await fs.mkdir(dirB);
    await fs.mkdir(dirNested);

    await fs.writeFile(path.join(rootDir, 'root.txt'), 'root');
    await fs.writeFile(path.join(dirA, 'a.txt'), 'a');
    await fs.writeFile(path.join(dirNested, 'nested.txt'), 'nested');

    t.after(async () => {
        await fs.rm(rootDir, { recursive: true, force: true });
    });

    const result = gio.count(rootDir);

    assert.equal(typeof result, 'object');
    assert.equal(typeof result.files, 'number');
    assert.equal(typeof result.folders, 'number');
    assert.equal(result.files, 3, 'should count all files recursively');
    assert.equal(result.folders, 4, 'should count all folders recursively including root');
});
