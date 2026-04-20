import { createRequire } from 'module';
import test from 'node:test';
import assert from 'node:assert/strict';


const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('du', async (t) => {
    const directory = '/home/michael/Downloads';
    const usage = gio.du(directory);

    assert.equal(typeof usage, 'number');
    assert.ok(Number.isFinite(usage), 'du should return a finite byte count');
    assert.ok(usage > 0, 'du should return a positive byte count for Downloads');
});

test('du nfsshare', (t) => {
    const directory = '/home/michael/nfsshare';
    const usage = gio.du(directory);
    console.log('du result type:', typeof usage);
    console.log('du result value:', usage);
    assert.equal(typeof usage, 'number', `expected number, got ${typeof usage}: ${JSON.stringify(usage)}`);
    assert.ok(Number.isFinite(usage), 'du should return a finite number');
});

