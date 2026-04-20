import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('cp should copy a file', async (t) => {
    const src = './test-src.txt';
    const dest = './test-dest.txt';

    // Create a source file
    await fs.writeFile(src, 'Hello, world!');

    // Copy the file using gio.cp
    await gio.cp(src, dest);

    // Check if the destination file exists
    await fs.access(dest);

    // Verify the content of the copied file
    const content = await fs.readFile(dest, 'utf8');
    assert.strictEqual(content, 'Hello, world!');

    // Cleanup
    await fs.unlink(src);
    await fs.unlink(dest);
});

// test('cp should copy a file in a loop of 100', async (t) => {
//     const src = './test-src-loop.txt';
//     const destBase = './test-dest-loop-';

//     // Create a source file
//     await fs.writeFile(src, 'Loop test content');

//     for (let i = 0; i < 100; i++) {
//         const dest = `${destBase}${i}.txt`;

//         // Copy the file using gio.cp
//         await gio.cp(src, dest);

//         // Check if the destination file exists
//         await fs.access(dest);

//         // Verify the content of the copied file
//         const content = await fs.readFile(dest, 'utf8');
//         assert.strictEqual(content, 'Loop test content');

//         // Cleanup
//         // await fs.unlin./compile.shk(dest);
//     }

//     // Cleanup
//     await fs.unlink(src);
// });