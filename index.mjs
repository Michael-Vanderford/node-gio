import { createRequire } from 'module';

const require = createRequire(import.meta.url);
const gio = require('./build/Release/gio.node');

export default gio;
