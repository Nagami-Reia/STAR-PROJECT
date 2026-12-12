import { spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const path = name => fileURLToPath(new URL(name, import.meta.url));
const directory = mkdtempSync(join(tmpdir(), 'star-contract-generator-'));
try {
    const binary = join(directory, process.platform === 'win32' ? 'generator-test.exe' : 'generator-test');
    const compile = spawnSync(process.env.CXX || 'c++', [
        '-std=c++17', '-O2', '-UNDEBUG', '-Wall', '-Wextra', '-Werror', '-pedantic',
        path('test-contract-generator.cpp'), path('../../Source/StarProject/Logistics/ContractGenerator.cpp'), '-o', binary
    ], { stdio: 'inherit' });
    if (compile.error) throw compile.error;
    if (compile.status !== 0) process.exitCode = 1;
    else {
        const executed = spawnSync(binary, [], { stdio: 'inherit' });
        if (executed.error) throw executed.error;
        process.exitCode = executed.status ?? 1;
    }
} finally {
    rmSync(directory, { recursive: true, force: true });
}
