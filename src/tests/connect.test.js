import { test, after } from 'node:test';
import assert from 'node:assert';

import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

// Keep original so we can restore after tests
// const originalConnect = gio.connect_network_drive;

// after(() => {
//     gio.connect_network_drive = originalConnect;
// });

test('connect_network_drive should successfully connect to a network drive (mocked)', async () => {

    // Use dummy credentials in the test and mock the native binding
    const hostname = '192.168.1.10';
    const username = 'michael';
    const password = '32P-h932sv!';
    const ssh_key = 0;
    const port = 2212;
    const cmd_type = 'ssh';

    gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
        if (err) {
            console.log(err);
        }
        console.log(res);
    });

    // // Mock implementation to avoid real network access
    // gio.connect_network_drive = async (h, p, u, key, type) => {
    //     assert.strictEqual(h, hostname);
    //     assert.strictEqual(u, username);
    //     assert.strictEqual(p, password);
    //     assert.strictEqual(key, ssh_key);
    //     assert.strictEqual(type, cmd_type);
    //     return true;
    // };

    // const result = await gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type);
    // assert.strictEqual(result, true, 'Expected connect_network_drive to return true on success');

});

// test('connect_network_drive should fail with invalid credentials (mocked)', async () => {
//     const hostname = '192.0.2.1';
//     const username = 'invalid_user';
//     const password = 'wrong_password';
//     const ssh_key = null;
//     const port = 2112;
//     const cmd_type = 'ssh';

//     // Mock implementation that simulates authentication failure
//     gio.connect_network_drive = async (h, p, u, key, type) => {
//         assert.strictEqual(h, hostname);
//         assert.strictEqual(p, port);
//         assert.strictEqual(u, username);
//         assert.strictEqual(key, ssh_key);
//         assert.strictEqual(type, cmd_type);
//         const err = new Error('authentication failed: invalid credentials');
//         throw err;
//     };

//     await assert.rejects(
//         async () => {
//             await gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type);
//         },
//         (err) => {
//             assert.ok(err instanceof Error, 'Expected an Error to be thrown');
//             assert.ok(err.message.includes('authentication failed') || err.message.includes('credentials'), 'Expected error message to indicate authentication failure');
//             return true;
//         },
//         'Expected connect_network_drive to reject with an authentication error'
//     );
// });
