import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('ls should list files', async (t) => {

    const dir = "/home/michael/Downloads1";

    await gio.ls(dir, (err, dirents) => {

        if (err) throw err;

        dirents.forEach((dirent) => {
            console.log(`${dirent.display_name}`);
        });

    });


});

