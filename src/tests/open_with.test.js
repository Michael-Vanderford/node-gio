import { createRequire } from 'module';
import test from 'node:test';

const require = createRequire(import.meta.url);
const gio = require('../../build/Release/gio.node');

test('open_with should open a file', async (t) => {

    const source = 'test-dest-loop-0.txt1';

    let launchers = await gio.open_with(source, (err, res) => {);
    console.log('Launchers:', launchers);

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