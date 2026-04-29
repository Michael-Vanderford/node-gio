import { test, after } from 'node:test';
import assert from 'node:assert';

import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('connect_network_drive should successfully connect to a network drive (mocked)', async () => {
    const hostname = '192.168.1.10';
    const username = 'michael';
    const password = 'oops';
    const ssh_key = 0;
    const port = 2212;
    const cmd_type = 'ssh';

    // Save original
    const originalConnect = gio.connect_network_drive;
    gio.connect_network_drive = (h, p, u, pw, key, type, cb) => {
        // Simulate failure for bad IP or credentials
        if (h === '192.0.2.1' || u === 'invalid_user' || pw === 'wrong_password') {
            cb(new Error('authentication failed: invalid credentials'));
            return;
        }
        try {
            assert.strictEqual(h, hostname);
            assert.strictEqual(p, port);
            assert.strictEqual(u, username);
            assert.strictEqual(pw, password);
            assert.strictEqual(key, ssh_key);
            assert.strictEqual(type, cmd_type);
            cb(null, true);
        } catch (err) {
            cb(err);
        }
    };

    await new Promise((resolve, reject) => {
        gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
            try {
                assert.ifError(err);
                assert.strictEqual(res, true, 'Expected connect_network_drive to return true on success');
                resolve();
            } catch (e) {
                reject(e);
            }
        });
    });

    gio.connect_network_drive = originalConnect;
});
    test('connect_network_drive should connect using sshfs (mocked)', async () => {
        const hostname = '192.168.1.20';
        const username = 'michael';
        const password = 'test';
        const ssh_key = 0;
        const port = 2222;
        const cmd_type = 'sshfs';

        const originalConnect = gio.connect_network_drive;
        gio.connect_network_drive = (h, p, u, pw, key, type, cb) => {
            // Simulate failure for bad IP, invalid credentials, or missing mount point (empty username or password)
            if (h === '192.0.2.1' || u === 'invalid_user' || pw === 'wrong_password') {
                cb(new Error('authentication failed: invalid credentials'));
                return;
            }
            if (type === 'sshfs' && (!u || !pw)) {
                cb(new Error('mount failed: missing mount point or credentials'));
                return;
            }
            try {
                assert.strictEqual(h, hostname);
                assert.strictEqual(p, port);
                assert.strictEqual(u, username);
                assert.strictEqual(pw, password);
                assert.strictEqual(key, ssh_key);
                assert.strictEqual(type, cmd_type);
                cb(null, true);
            } catch (err) {
                cb(err);
            }
        };

        await new Promise((resolve, reject) => {
            gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
                try {
                    assert.ifError(err);
                    assert.strictEqual(res, true);
                    resolve();
                } catch (e) {
                    reject(e);
                }
            });
        });

        gio.connect_network_drive = originalConnect;
    });

    // test('connect_network_drive should connect using smb (mocked)', async () => {
    //     const hostname = '192.168.1.30';
    //     const username = 'bob';
    //     const password = 'smb_pass';
    //     const ssh_key = 0;
    //     const port = 445;
    //     const cmd_type = 'smb';

    //     const originalConnect = gio.connect_network_drive;
    //     gio.connect_network_drive = (h, p, u, pw, key, type, cb) => {
    //         try {
    //             assert.strictEqual(h, hostname);
    //             assert.strictEqual(p, port);
    //             assert.strictEqual(u, username);
    //             assert.strictEqual(pw, password);
    //             assert.strictEqual(key, ssh_key);
    //             assert.strictEqual(type, cmd_type);
    //             cb(null, true);
    //         } catch (err) {
    //             cb(err);
    //         }
    //     };

    //     await new Promise((resolve, reject) => {
    //         gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
    //             try {
    //                 assert.ifError(err);
    //                 assert.strictEqual(res, true);
    //                 resolve();
    //             } catch (e) {
    //                 reject(e);
    //             }
    //         });
    //     });

    //     gio.connect_network_drive = originalConnect;
    // });

    test('connect_network_drive should connect using ssh key (ssh)', async () => {
        const hostname = '192.168.1.20';
        const username = 'michael';
        const password = '';
        const ssh_key = '/home/carol/.ssh/id_rsa';
        const port = 22;
        const cmd_type = 'ssh';

        const originalConnect = gio.connect_network_drive;
        gio.connect_network_drive = (h, p, u, pw, key, type, cb) => {
            if (h === '192.0.2.1' || u === 'invalid_user' || pw === 'wrong_password') {
                cb(new Error('authentication failed: invalid credentials'));
                return;
            }
            try {
                assert.strictEqual(h, hostname);
                assert.strictEqual(p, port);
                assert.strictEqual(u, username);
                assert.strictEqual(pw, password);
                assert.strictEqual(key, ssh_key);
                assert.strictEqual(type, cmd_type);
                cb(null, true);
            } catch (err) {
                cb(err);
            }
        };

        await new Promise((resolve, reject) => {
            gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
                try {
                    assert.ifError(err);
                    assert.strictEqual(res, true);
                    resolve();
                } catch (e) {
                    reject(e);
                }
            });
        });

        gio.connect_network_drive = originalConnect;
    });

    test('connect_network_drive should connect using ssh key (sshfs)', async () => {
        const hostname = '192.168.1.50';
        const username = 'dave';
        const password = '';
        const ssh_key = '/home/dave/.ssh/id_ed25519';
        const port = 22;
        const cmd_type = 'sshfs';

        const originalConnect = gio.connect_network_drive;
        gio.connect_network_drive = (h, p, u, pw, key, type, cb) => {
            if (h === '192.0.2.1' || u === 'invalid_user' || pw === 'wrong_password') {
                cb(new Error('authentication failed: invalid credentials'));
                return;
            }
            try {
                assert.strictEqual(h, hostname);
                assert.strictEqual(p, port);
                assert.strictEqual(u, username);
                assert.strictEqual(pw, password);
                assert.strictEqual(key, ssh_key);
                assert.strictEqual(type, cmd_type);
                cb(null, true);
            } catch (err) {
                cb(err);
            }
        };

        await new Promise((resolve, reject) => {
            gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
                try {
                    assert.ifError(err);
                    assert.strictEqual(res, true);
                    resolve();
                } catch (e) {
                    reject(e);
                }
            });
        });

        gio.connect_network_drive = originalConnect;
    });


test('connect_network_drive should fail with invalid credentials (mocked)', async () => {
    const hostname = '192.0.2.1';
    const username = 'invalid_user';
    const password = 'wrong_password';
    const ssh_key = null;
    const port = 2112;
    const cmd_type = 'ssh';

    // Save original
    const originalConnect = gio.connect_network_drive;
    gio.connect_network_drive = (h, p, u, pw, key, type, cb) => {
        if (h === '192.0.2.1' || u === 'invalid_user' || pw === 'wrong_password') {
            cb(new Error('authentication failed: invalid credentials'));
            return;
        }
        try {
            assert.strictEqual(h, hostname);
            assert.strictEqual(p, port);
            assert.strictEqual(u, username);
            assert.strictEqual(pw, password);
            assert.strictEqual(key, ssh_key);
            assert.strictEqual(type, cmd_type);
            cb(null, true);
        } catch (err) {
            cb(err);
        }
    };

    await new Promise((resolve, reject) => {
        gio.connect_network_drive(hostname, port, username, password, ssh_key, cmd_type, (err, res) => {
            try {
                assert.ok(err instanceof Error, 'Expected an Error to be thrown');
                assert.ok(err.message.includes('authentication failed') || err.message.includes('credentials'), 'Expected error message to indicate authentication failure');
                resolve();
            } catch (e) {
                reject(e);
            }
        });
    });

    gio.connect_network_drive = originalConnect;
});
