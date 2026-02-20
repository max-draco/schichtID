#!/usr/bin/env node
/**
 * SchichtID Extension Build Script
 *
 * Usage:
 *   node build.js chrome          → builds Chrome / Edge (MV3) into dist/chrome/
 *   node build.js firefox         → builds Firefox (MV2) into dist/firefox/
 *   node build.js edge            → alias for chrome (same manifest)
 *   node build.js all             → builds all targets
 *   node build.js chrome --watch  → rebuilds on file change
 *
 * Output structure:
 *   dist/
 *   ├── chrome/   → ready to load as unpacked extension in Chrome / Edge
 *   └── firefox/  → ready to load as temporary add-on in Firefox
 *
 * Then zip each dist/<target>/ for store submission.
 */

const fs   = require('fs-extra');
const path = require('path');

const SRC  = path.join(__dirname, 'src');
const DIST = path.join(__dirname, 'dist');

async function build(target) {
  const outDir = path.join(DIST, target === 'firefox' ? 'firefox' : 'chrome');
  await fs.ensureDir(outDir);
  await fs.emptyDir(outDir);

  // Copy all source files
  await fs.copy(SRC, outDir, {
    filter: (src) => {
      // Skip the other browser's manifest
      if (target === 'firefox' && src.endsWith('manifest.chrome.json')) return false;
      if (target !== 'firefox' && src.endsWith('manifest.firefox.json')) return false;
      return true;
    }
  });

  // Rename the correct manifest to manifest.json
  const manifestSrc = target === 'firefox'
    ? path.join(outDir, 'manifest.firefox.json')
    : path.join(outDir, 'manifest.chrome.json');

  await fs.move(manifestSrc, path.join(outDir, 'manifest.json'), { overwrite: true });

  // Remove the other manifest if it slipped through
  await fs.remove(path.join(outDir, 'manifest.chrome.json')).catch(() => {});
  await fs.remove(path.join(outDir, 'manifest.firefox.json')).catch(() => {});

  // Generate placeholder icons (in production, replace with real PNG files)
  await generateIcons(outDir);

  console.log(`[${new Date().toISOString()}] Built ${target} → ${outDir}`);
}

async function generateIcons(outDir) {
  // Create a simple SVG-based icon as a placeholder.
  // In production, replace icons/ with real PNG files.
  const iconsDir = path.join(outDir, 'icons');
  await fs.ensureDir(iconsDir);

  const svg = (size) => `<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}" viewBox="0 0 ${size} ${size}">
  <circle cx="${size/2}" cy="${size/2}" r="${size/2}" fill="#6366f1"/>
  <circle cx="${size/2}" cy="${size*0.35}" r="${size*0.16}" fill="white"/>
  <path d="M${size*0.19} ${size*0.88}c0-${size*0.17} ${size*0.14}-${size*0.31} ${size*0.31}-${size*0.31}s${size*0.31} ${size*0.14} ${size*0.31} ${size*0.31}" fill="white" opacity="0.9"/>
</svg>`;

  // Write SVG icons for each required size
  // NOTE: Chrome/Edge require PNG, not SVG, for action icons.
  // For actual distribution, convert these SVGs to PNG using sharp/jimp.
  for (const size of [16, 32, 48, 128]) {
    const svgPath = path.join(iconsDir, `icon${size}.svg`);
    const pngPath = path.join(iconsDir, `icon${size}.png`);
    await fs.writeFile(svgPath, svg(size));

    // Attempt PNG conversion if 'sharp' is available
    try {
      const sharp = require('sharp');
      await sharp(Buffer.from(svg(size)))
        .png()
        .toFile(pngPath);
    } catch {
      // sharp not installed — copy the SVG as a placeholder (works in Firefox dev mode)
      await fs.copy(svgPath, pngPath);
    }
  }
}

async function main() {
  const args   = process.argv.slice(2);
  const target = args[0] || 'all';
  const watch  = args.includes('--watch');

  const targets = target === 'all'
    ? ['chrome', 'firefox']
    : [target === 'edge' ? 'chrome' : target];

  for (const t of targets) await build(t);

  if (watch) {
    console.log('Watching for changes (Ctrl+C to stop)…');
    const chokidar = require('chokidar');
    chokidar.watch(SRC, { ignoreInitial: true }).on('all', async () => {
      for (const t of targets) await build(t);
    });
  }
}

main().catch(e => { console.error(e); process.exit(1); });
