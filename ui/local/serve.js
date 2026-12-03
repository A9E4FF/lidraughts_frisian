#!/usr/bin/env node
/*
 * Serves dist/local-site on localhost, for running the site through http:// instead of opening the
 * files. Nothing to install: plain Node (14 or newer), no dependencies.
 *
 *   node ui/local/serve.js            http://localhost:8080/  (opens home.html)
 *   node ui/local/serve.js 9000       another port
 *   node ui/local/serve.js --dir X    another folder (default dist/local-site)
 *
 * Binds to 127.0.0.1 only, so other computers on the network cannot reach it. Serves only files
 * inside the folder. Stop with Ctrl+C.
 */
'use strict';
const http = require('http');
const fs = require('fs');
const path = require('path');

const root = path.resolve(__dirname, '../..');
// next to home.html when this file is in a built site (the zip), else the build's dist/local-site
const siteHere = require('fs').existsSync(path.join(__dirname, 'home.html'));
let dir = siteHere ? __dirname : path.join(root, 'dist/local-site');
let port = 8080;

const args = process.argv.slice(2);
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--dir') dir = path.resolve(args[++i] || '');
  else if (/^\d+$/.test(args[i])) port = Number(args[i]);
  else { console.error('usage: node ui/local/serve.js [port] [--dir folder]'); process.exit(1); }
}

if (!fs.existsSync(path.join(dir, 'home.html')) && !fs.existsSync(path.join(dir, 'index.html'))) {
  console.error(`No local site in ${dir}. Build it first: sh ui/local/build.sh`);
  process.exit(1);
}

const types = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.wasm': 'application/wasm',
  '.data': 'application/octet-stream',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.jpeg': 'image/jpeg',
  '.svg': 'image/svg+xml',
  '.gif': 'image/gif',
  '.woff': 'font/woff',
  '.woff2': 'font/woff2',
  '.mp3': 'audio/mpeg',
  '.ogg': 'audio/ogg',
  '.txt': 'text/plain; charset=utf-8',
  '.pdn': 'text/plain; charset=utf-8'
};

const server = http.createServer((req, res) => {
  if (req.method !== 'GET' && req.method !== 'HEAD') {
    res.writeHead(405, { Allow: 'GET, HEAD' });
    return res.end();
  }
  let urlPath;
  try {
    urlPath = decodeURIComponent(new URL(req.url, 'http://localhost').pathname);
  } catch (e) {
    res.writeHead(400);
    return res.end('Bad request');
  }
  if (urlPath.endsWith('/')) urlPath += 'home.html';
  const file = path.resolve(dir, '.' + urlPath);
  // stay inside the site folder
  if (file !== dir && !file.startsWith(dir + path.sep)) {
    res.writeHead(403);
    return res.end('Forbidden');
  }
  fs.stat(file, (err, st) => {
    if (err || !st.isFile()) {
      res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
      return res.end('Not found: ' + urlPath);
    }
    res.writeHead(200, {
      'Content-Type': types[path.extname(file).toLowerCase()] || 'application/octet-stream',
      'Content-Length': st.size,
      'Cache-Control': 'no-cache'
    });
    if (req.method === 'HEAD') return res.end();
    fs.createReadStream(file).pipe(res);
  });
});

server.listen(port, '127.0.0.1', () => {
  console.log(`Frisian Draughts local site: http://localhost:${port}/`);
  console.log(`Serving ${path.relative(root, dir) || dir}. Press Ctrl+C to stop.`);
});
