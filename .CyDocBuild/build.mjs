import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const workspace = dirname(fileURLToPath(import.meta.url));
const checkout = process.argv[2];
if (!checkout) {
  console.error('Usage: node .CyDocBuild/build.mjs <CyDoc-0.2.0-checkout-or-package-directory>');
  process.exit(1);
}
const root = resolve(checkout);
const pkg = JSON.parse(readFileSync(resolve(root, 'package.json'), 'utf8'));
if (pkg.name !== 'cydoc' || pkg.version !== '0.2.0') {
  throw new Error('CyPhonyr documentation requires CyDoc 0.2.0 exactly.');
}
const result = spawnSync(process.execPath, [resolve(root, 'tools/cli.mjs'), 'check',
  resolve(workspace, 'cydoc.config.json')], { stdio: 'inherit', cwd: workspace });
if (result.error) throw result.error;
process.exit(result.status ?? 1);
