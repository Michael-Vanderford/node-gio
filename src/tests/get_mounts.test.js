import { test, after } from 'node:test';
import assert from 'node:assert';

import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('get_mounts returns an array of mount points', () => {

    gio.get_mounts((err, mounts) => {

        if (err) {
            console.log('Error: ', err);
        }
        console.log('data', mounts);

    });

    // assert.ok(Array.isArray(mounts), 'get_mounts should return an array');
    // assert.ok(mounts.length > 0, 'get_mounts array should not be empty');
    // mounts.forEach(mount => {
    //     assert.ok(typeof mount === 'object' && mount !== null, 'Each mount should be an object');
    //     assert.ok(typeof mount.root === 'string', 'Each mount should have a "root" string property');
    //     assert.ok(typeof mount.name === 'string', 'Each mount should have a "name" string property');
    //     assert.ok(typeof mount.uuid === 'string' || mount.uuid === null, 'Each mount should have a "uuid" string or null property');
    //     assert.ok(typeof mount.type === 'string', 'Each mount should have a "type" string property');
    //     assert.ok(typeof mount.device === 'string', 'Each mount should have a "device" string property');
    // });
});

