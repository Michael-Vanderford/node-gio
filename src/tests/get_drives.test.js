import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');


test('gio.get_drives', async () => {

    await gio.get_drives((err, res) => {
        if (err) throw err;

        assert.ok(Array.isArray(res), 'expected an array');
        assert.ok(res.length > 0, 'expected at least one drive entry');

        for (const drive of res) {
            console.log(JSON.stringify(drive, null, 2));
        }

    });

});

// test('gio.mount monitors mounts', async () => {

//     gio.monitor(res => {

//         if (res) {
//             console.log('Mounts updated:', res);
//         }

//     });

//     // let initialMounts, updatedMounts;
//     // let cbResolve, cbReject;
//     // const cbPromise = new Promise((resolve, reject) => { cbResolve = resolve; cbReject = reject; });

//     // // Fetch initial mounts
//     // const initialRet = gio.mount((err, res) => {
//     //     if (err) return cbReject(err);
//     //     cbResolve(res);
//     // });

//     // if (initialRet && typeof initialRet.then === 'function') {
//     //     initialMounts = initialRet;
//     // } else if (typeof initialRet !== 'undefined') {
//     //     initialMounts = initialRet;
//     // } else {
//     //     initialMounts = cbPromise;
//     // }
//     // if (initialMounts && typeof initialMounts.then === 'function') initialMounts = await initialMounts;

//     // assert.ok(Array.isArray(initialMounts), 'expected initial mounts to be an array');

//     // // Simulate a mount change (this part depends on your environment and how gio.mount monitors changes)
//     // // For example, you might create a temporary directory or mount a virtual filesystem.
//     // const tempDir = await fs.mkdtemp(path.join(os.tmpdir(), 'gio-test-'));
//     // try {
//     //     // Wait for gio.mount to detect changes
//     //     let monitorCbResolve, monitorCbReject;
//     //     const monitorPromise = new Promise((resolve, reject) => { monitorCbResolve = resolve; monitorCbReject = reject; });

//     //     const monitorRet = gio.mount((err, res) => {
//     //         if (err) return monitorCbReject(err);
//     //         monitorCbResolve(res);
//     //     });

//     //     if (monitorRet && typeof monitorRet.then === 'function') {
//     //         updatedMounts = monitorRet;
//     //     } else if (typeof monitorRet !== 'undefined') {
//     //         updatedMounts = monitorRet;
//     //     } else {
//     //         updatedMounts = monitorPromise;
//     //     }
//     //     if (updatedMounts && typeof updatedMounts.then === 'function') updatedMounts = await updatedMounts;

//     //     assert.ok(Array.isArray(updatedMounts), 'expected updated mounts to be an array');
//     //     assert.ok(updatedMounts.length > initialMounts.length, 'expected updated mounts to have more entries than initial mounts');
//     // } finally {
//     //     // Clean up temporary directory
//     //     await fs.rmdir(tempDir);
//     // }
// });


