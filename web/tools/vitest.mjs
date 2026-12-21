// Uruchamia vitest z katalogu panelu zapisanego z wielką literą dysku.
// Na Windows bieżący katalog bywa „c:\…”: Node wczytuje wtedy vitest dwa razy (raz jako c:\…, raz jako C:\…)
// i wszystkie pliki kończą się „failed to find the current suite”. Litera dysku nie ma znaczenia poza Windows.
import { spawnSync } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const upperDrive = (p) => p.replace(/^[a-z]:/, (d) => d.toUpperCase());
const root = upperDrive(path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..'));
const bin = path.join(root, 'node_modules', 'vitest', 'vitest.mjs');
const r = spawnSync(process.execPath, [bin, ...process.argv.slice(2)], { cwd: root, stdio: 'inherit' });
if (r.error) throw r.error;
process.exit(r.status ?? 1);
