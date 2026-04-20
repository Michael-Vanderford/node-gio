import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');


test('gio.rm removes a file', async (t) => {

    // Remove the file using gio.rm
    const src = './test-src-loop.txt';
    const destBase = './test-dest-loop-';

    // Create a source file
    await fs.writeFile(src, 'Loop test content');

    for (let i = 0; i < 100; i++) {
        const dest = `${destBase}${i}.txt`;

        // remove file
        try {
            await gio.rm(dest);
        } catch (error) {
            console.error(`Failed to remove file ${dest}:`, error);
            break;
        }

    }


});

// test('gio.rm throws an error if the file does not exist', async (t) => {
//     const tempDir = await fs.mkdtemp(path.join(os.tmpdir(), 'gio-test-'));
//     const nonExistentFilePath = path.join(tempDir, 'non-existent-file.txt');

//     // Attempt to remove a non-existent file
//     await assert.rejects(
//         async () => {
//             await gio.rm(nonExistentFilePath);
//         },
//         {
//             name: 'Error',
//             message: /ENOENT/, // Expecting a "no such file or directory" error
//         },
//         'gio.rm should throw an error when trying to remove a non-existent file'
//     );

//     // Clean up
//     await fs.rmdir(tempDir);
// });
