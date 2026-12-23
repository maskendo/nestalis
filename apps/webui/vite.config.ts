import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';

// Relative paths: the site works from any folder (GitHub Pages /nestalis/, a Hostinger folder…).
const build = process.env.NESTALIS_BUILD || Date.now().toString(36);

export default defineConfig({
  base: './',
  define: {
    __NESTALIS_BUILD__: JSON.stringify(build),
    __NESTALIS_CLASSIC__: JSON.stringify(process.env.NESTALIS_CLASSIC === '1'),
    __NESTALIS_DONATE_URL__: JSON.stringify(process.env.NESTALIS_DONATE_URL || ''),
    __NESTALIS_REPO_URL__: JSON.stringify(process.env.NESTALIS_REPO_URL || 'https://github.com/maskendo/nestalis'),
  },
  plugins: [preact()],
  worker: { format: 'es' },
  build: { target: 'es2022', outDir: 'dist', assetsInlineLimit: 0, chunkSizeWarningLimit: 900 },
  server: {
    headers: { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp' },
  },
});
