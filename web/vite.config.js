import { readFileSync } from 'node:fs';
import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';
import { viteSingleFile } from 'vite-plugin-singlefile';

// Dev: /lang/<kod>.json z src/locales (w firmware robi to urządzenie, patrz tools/embed.mjs).
const langDev = {
  name: 'wmbox-lang-dev',
  configureServer(server) {
    server.middlewares.use('/lang', (req, res, next) => {
      const m = /^\/([a-z]{2})\.json$/.exec(req.url.split('?')[0]);
      if (!m) return next();
      try {
        res.setHeader('Content-Type', 'application/json');
        res.end(readFileSync(new URL(`./src/locales/${m[1]}.json`, import.meta.url)));
      } catch {
        res.statusCode = 404;
        res.end();
      }
    });
  },
};

// Jeden plik dist/index.html (JS i CSS w środku) – osadzany w firmware przez tools/embed.mjs.
export default defineConfig({
  plugins: [preact(), viteSingleFile(), langDev],
  server: {
    proxy: { '/api': 'http://localhost:8787' },
  },
  build: {
    target: 'es2020',
    reportCompressedSize: true,
  },
  test: {
    include: ['src/**/*.test.{js,jsx}', 'tools/**/*.test.js'],
  },
});
