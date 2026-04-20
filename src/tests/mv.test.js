// node:test for mv
// Save as tests/mv.test.mjs (or similar). Uses Node.js built-in test runner (node:test).
import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

async function fileExists(p) {
    try {
        await fs.access(p);
        return true;
    } catch {
        return false;
    }
}

test('mv (rename) moves a file and preserves content', async (t) => {

    const tmp = await fs.mkdtemp(path.join(os.tmpdir(), 'mv-test-'));
    const src = path.join(tmp, 'src.txt');
    const dst = path.join(tmp, 'dst.txt');

    await fs.writeFile(src, 'hello world', 'utf8');
    assert.strictEqual(await fileExists(src), true);
    assert.strictEqual(await fileExists(dst), false);

    // use gio.mv instead of fs.rename
    await gio.mv(src, dst);

    assert.strictEqual(await fileExists(src), false);
    assert.strictEqual(await fileExists(dst), true);

    const content = await fs.readFile(dst, 'utf8');
    assert.strictEqual(content, 'hello world');

    await fs.rm(tmp, { recursive: true, force: true });

});

