**Web Updater: reliable startup and direct firmware downloads** — fixed a JavaScript
  syntax error that prevented initialization, and replaced third-party CORS proxies
  with CRC-enabled firmware images and a SHA-256 manifest hosted alongside the updater
  on GitHub Pages. Release downloads are now same-origin and integrity-checked before
  direct USB flashing on desktop or Android.
