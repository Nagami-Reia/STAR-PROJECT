import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';

// Keep fixture paths independent of the caller's working directory.
process.chdir(fileURLToPath(new URL('.', import.meta.url)));
execFileSync(process.execPath,['tests/shared.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['tests/design.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['tests/route.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['tests/facility.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['tests/economy.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['tests/demo.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['economy/test-model.mjs'],{stdio:'inherit'});
execFileSync(process.execPath,['tests/server.mjs'],{stdio:'inherit'});
