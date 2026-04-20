import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');


test('gio.mount mounts', async () => {

    // gio.mount("michael.vanderford@gmail.com", (err, res) => {
    //     if (err) throw err;
    //     console.log('Mount device result:', res);
    // });

    // gio.umount("michael.vanderford@gmail.com", (res) => {
    //     // if (err) throw err;
    //     console.log('Unmount device result:', res);
    // });


});

test('gio.umount unmounts', async () => {

    gio.umount("michael.vanderford@gmail.com", (err) => {
        // if (err) throw err;
        console.log('Unmount device result:', err);
    });
});


test('gio.get_mounts gets mounts', async () => {

    console.log('Getting mounts...');

    gio.get_mounts((err, res) => {
        if (err) throw err;
        console.log('Get mounts result:', res);
    });

});


