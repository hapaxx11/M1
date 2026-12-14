import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import test from 'node:test';

import {
    downloadFirmware,
    fetchReleases,
    verifyAsset,
    verifyFirmware,
} from '../web-updater/js/github-releases.js';
import {
    DATA_PACKAGE_ROOTS,
    downloadDataPackage,
    installDataFiles,
    parseDataBundle,
    validateDataPackageManifest,
} from '../web-updater/js/data-packages.js';
import {
    buildFrame,
    buildFwUpdateDataPayload,
    buildFwUpdateStartPayload,
    RPC_CMD_FILE_DELETE,
    RPC_CMD_FILE_MKDIR,
    RPC_CMD_FILE_WRITE_DATA,
    RPC_CMD_FILE_WRITE_FINISH,
    RPC_CMD_FILE_WRITE_START,
} from '../web-updater/js/m1-rpc.js';

function manifest() {
    return {
        releases: [{
            id: 1,
            tagName: 'v0.0.0.1',
            name: 'Synthetic release',
            prerelease: false,
            publishedAt: '2026-01-01T00:00:00Z',
            fwAsset: {
                name: 'M1_Hapax_v0.0.0.1_wCRC.bin',
                size: 4,
                downloadUrl: 'firmware/M1_Hapax_v0.0.0.1_wCRC.bin',
                sha256: '9f64a747e1b97f131fabb6b447296c9b6f0201e79fb3c5356e6c77e89b6a806a',
            },
        }],
    };
}

function makeDataBundle(packageId, pathsAndData) {
    let offset = 0;
    const files = pathsAndData.map(([path, bytes]) => {
        const entry = { path, offset, size: bytes.length };
        offset += bytes.length;
        return entry;
    });
    const manifestBytes = new TextEncoder().encode(JSON.stringify({
        format: 1,
        files,
    }));
    const payload = new Uint8Array(offset);
    let payloadOffset = 0;
    for (const [, bytes] of pathsAndData) {
        payload.set(bytes, payloadOffset);
        payloadOffset += bytes.length;
    }

    const bundle = new Uint8Array(9 + manifestBytes.length + payload.length);
    bundle.set([0x4D, 0x31, 0x50, 0x4B, 1], 0);
    new DataView(bundle.buffer).setUint32(5, manifestBytes.length, true);
    bundle.set(manifestBytes, 9);
    bundle.set(payload, 9 + manifestBytes.length);
    return { packageId, bundle };
}

test('application entry module parses without executing DOM initialization', async () => {
    Object.defineProperty(globalThis, 'navigator', {
        value: { userAgent: '' }, configurable: true,
    });
    Object.defineProperty(globalThis, 'document', {
        value: { addEventListener() {} }, configurable: true,
    });
    await import('../web-updater/js/app.js');
});

test('release list is loaded from the same-origin Pages manifest', async () => {
    const originalFetch = globalThis.fetch;
    const calls = [];
    globalThis.fetch = async (url, options) => {
        calls.push({ url, options });
        return new Response(JSON.stringify(manifest()), { status: 200 });
    };
    try {
        const releases = await fetchReleases();
        assert.equal(calls.length, 1);
        assert.equal(calls[0].url, 'firmware/releases.json');
        assert.equal(calls[0].options.cache, 'no-cache');
        assert.equal(releases[0].fwAsset.downloadUrl, manifest().releases[0].fwAsset.downloadUrl);
    } finally {
        globalThis.fetch = originalFetch;
    }
});

test('invalid release manifests are rejected', async () => {
    const originalFetch = globalThis.fetch;
    globalThis.fetch = async () => new Response(JSON.stringify({ releases: [{}] }), { status: 200 });
    try {
        await assert.rejects(fetchReleases(), /invalid firmware manifest/i);
    } finally {
        globalThis.fetch = originalFetch;
    }
});

test('firmware download combines streamed chunks and reports progress', async () => {
    const originalFetch = globalThis.fetch;
    globalThis.fetch = async (url, options) => {
        assert.equal(url, 'firmware/test_wCRC.bin');
        assert.equal(options.cache, 'no-cache');
        return new Response(new ReadableStream({
            start(controller) {
                controller.enqueue(new Uint8Array([1, 2]));
                controller.enqueue(new Uint8Array([3, 4]));
                controller.close();
            },
        }), {
            status: 200,
            headers: { 'Content-Length': '4' },
        });
    };
    const progress = [];
    try {
        const data = await downloadFirmware('firmware/test_wCRC.bin', (loaded, total) => {
            progress.push([loaded, total]);
        });
        assert.deepEqual([...data], [1, 2, 3, 4]);
        assert.deepEqual(progress, [[2, 4], [4, 4]]);
    } finally {
        globalThis.fetch = originalFetch;
    }
});

test('release firmware size and SHA-256 are verified before flashing', async () => {
    const asset = manifest().releases[0].fwAsset;
    await assert.rejects(verifyFirmware(new Uint8Array([1, 2, 3]), asset), /size mismatch/i);
    await assert.rejects(verifyFirmware(new Uint8Array([1, 2, 3, 5]), asset), /SHA-256 mismatch/i);
    const expected = '88d4266fd4e6338d13b845fcf289579d209c897823b9217da3e161936f031589';
    const digest = await verifyFirmware(new Uint8Array([0x61, 0x62, 0x63, 0x64]), {
        ...asset,
        sha256: expected,
    });
    assert.equal(digest, expected);
});

test('release-matched Meshtastic app metadata is validated and verified', async () => {
    const expected = '88d4266fd4e6338d13b845fcf289579d209c897823b9217da3e161936f031589';
    const asset = {
        name: 'm1-meshtastic.m1app',
        size: 4,
        downloadUrl: 'firmware/1/m1-meshtastic.m1app',
        sha256: expected,
    };
    const valid = manifest();
    valid.releases[0].meshtasticAsset = asset;
    const originalFetch = globalThis.fetch;
    globalThis.fetch = async () => new Response(JSON.stringify(valid), { status: 200 });
    try {
        assert.equal((await fetchReleases())[0].meshtasticAsset.name, asset.name);
    } finally {
        globalThis.fetch = originalFetch;
    }
    assert.equal(await verifyAsset(new Uint8Array([0x61, 0x62, 0x63, 0x64]), asset, 'Meshtastic app'), expected);

    valid.releases[0].meshtasticAsset = { ...asset, name: '../unsafe.m1app' };
    globalThis.fetch = async () => new Response(JSON.stringify(valid), { status: 200 });
    try {
        await assert.rejects(fetchReleases(), /unexpected Meshtastic app name/i);
    } finally {
        globalThis.fetch = originalFetch;
    }
});

test('data package manifest rejects unsafe download paths and validates published assets', () => {
    const packages = {
        ir: {
            name: 'ir-database.m1pack',
            fileCount: 1,
            size: 100,
            sha256: 'a'.repeat(64),
            downloadUrl: 'data/ir-database.m1pack',
        },
        subghz: {
            name: 'subghz-data.m1pack',
            fileCount: 2,
            size: 200,
            sha256: 'b'.repeat(64),
            downloadUrl: 'data/subghz-data.m1pack',
        },
    };
    assert.deepEqual(validateDataPackageManifest({ version: 1, packages }), packages);
    assert.deepEqual(DATA_PACKAGE_ROOTS, { ir: 'IR', subghz: 'SubGHz' });
    assert.throws(() => validateDataPackageManifest({
        version: 1,
        packages: {
            ...packages,
            ir: { ...packages.ir, downloadUrl: 'data/../firmware/unsafe.m1pack' },
        },
    }), /incomplete ir package/i);
});

test('published data manifest is accepted by the client', () => {
    const output = mkdtempSync(join(tmpdir(), 'm1-packages-'));
    const root = fileURLToPath(new URL('../', import.meta.url));
    try {
        execFileSync('python3', [
            join(root, 'scripts/publish_web_data.py'),
            '--repository-root', root,
            '--output', output,
        ]);
        const published = JSON.parse(readFileSync(join(output, 'packages.json'), 'utf8'));
        assert.deepEqual(validateDataPackageManifest(published), published.packages);
    } finally {
        rmSync(output, { recursive: true, force: true });
    }
});

test('data package download verifies size and SHA-256 without using a stale cache', async () => {
    const originalFetch = globalThis.fetch;
    const expected = '88d4266fd4e6338d13b845fcf289579d209c897823b9217da3e161936f031589';
    globalThis.fetch = async (url, options) => {
        assert.equal(url, 'data/ir-database.m1pack');
        assert.equal(options.cache, 'no-cache');
        return new Response(new Uint8Array([0x61, 0x62, 0x63, 0x64]), { status: 200 });
    };
    try {
        const data = await downloadDataPackage({
            name: 'ir-database.m1pack',
            downloadUrl: 'data/ir-database.m1pack',
            size: 4,
            sha256: expected,
        });
        assert.deepEqual([...data], [0x61, 0x62, 0x63, 0x64]);
        await assert.rejects(downloadDataPackage({
            name: 'ir-database.m1pack',
            downloadUrl: 'data/ir-database.m1pack',
            size: 4,
            sha256: '0'.repeat(64),
        }), /SHA-256 mismatch/i);
    } finally {
        globalThis.fetch = originalFetch;
    }
});

test('data bundles validate SD paths, byte ranges, and package root', () => {
    const { bundle } = makeDataBundle('ir', [
        ['IR/TV/sample.ir', new Uint8Array([1, 2, 3])],
    ]);
    const files = parseDataBundle(bundle, 'ir');
    assert.equal(files[0].path, 'IR/TV/sample.ir');
    assert.deepEqual([...files[0].data], [1, 2, 3]);

    const unsafe = makeDataBundle('ir', [
        ['IR/../settings.cfg', new Uint8Array([1])],
    ]).bundle;
    assert.throws(() => parseDataBundle(unsafe, 'ir'), /Unsafe SD-card destination/i);
    assert.throws(() => parseDataBundle(bundle, 'subghz'), /Unsafe SD-card destination/i);
    assert.throws(() => parseDataBundle(bundle.slice(0, -1), 'ir'), /file entry|payload length/i);
});

test('data installation creates parent directories before writing files', async () => {
    const commands = [];
    const progress = [];
    await installDataFiles([
        { path: 'IR/TV/sample.ir', data: new Uint8Array([1, 2, 3]) },
        { path: 'apps/m1-meshtastic.m1app', data: new Uint8Array([4, 5]) },
    ], async (cmd, payload) => {
        commands.push({ cmd, payload });
    }, event => progress.push(event));

    const directories = commands
        .filter(command => command.cmd === RPC_CMD_FILE_MKDIR)
        .map(command => new TextDecoder().decode(command.payload));
    assert.deepEqual(directories, ['IR', 'apps', 'IR/TV']);
    assert.equal(commands.filter(command => command.cmd === RPC_CMD_FILE_WRITE_START).length, 2);
    assert.equal(commands.filter(command => command.cmd === RPC_CMD_FILE_WRITE_DATA).length, 2);
    assert.equal(commands.filter(command => command.cmd === RPC_CMD_FILE_WRITE_FINISH).length, 2);
    assert.equal(progress.at(-1).completedBytes, 5);
    assert.equal(progress.at(-1).totalBytes, 5);
});

test('large data files are split into bounded RPC chunks with sequential offsets', async () => {
    const dataPayloads = [];
    await installDataFiles([
        { path: 'IR/large.ir', data: new Uint8Array(9000) },
    ], async (cmd, payload) => {
        if (cmd === RPC_CMD_FILE_WRITE_DATA) dataPayloads.push(payload);
    });
    const offsets = dataPayloads.map(payload =>
        new DataView(payload.buffer, payload.byteOffset, payload.byteLength).getUint32(0, true)
    );
    assert.deepEqual(offsets, [0, 8188]);
    assert.ok(dataPayloads.every(payload => payload.length <= 8192));
});

test('failed file writes attempt to close and remove the incomplete file', async () => {
    const commands = [];
    let failed = false;
    await assert.rejects(installDataFiles([
        { path: 'IR/TV/sample.ir', data: new Uint8Array([1, 2, 3]) },
    ], async cmd => {
        commands.push(cmd);
        if (cmd === RPC_CMD_FILE_WRITE_DATA && !failed) {
            failed = true;
            throw new Error('simulated write failure');
        }
    }), /simulated write failure/);
    assert.ok(commands.includes(RPC_CMD_FILE_WRITE_FINISH));
    assert.ok(commands.includes(RPC_CMD_FILE_DELETE));
});

test('USB firmware RPC payloads match the HIL transport format', () => {
    const start = buildFwUpdateStartPayload(0x12345678, 0);
    assert.deepEqual([...start], [0x78, 0x56, 0x34, 0x12, 0, 0, 0, 0]);
    const data = buildFwUpdateDataPayload(0x100, new Uint8Array([0xAA, 0xBB]));
    assert.deepEqual([...data], [0, 1, 0, 0, 0xAA, 0xBB]);
    const frame = buildFrame(0x42, 1, new Uint8Array(8));
    assert.equal(frame[0], 0xAA);
    assert.equal(frame[1], 0x42);
    assert.equal(frame[2], 1);
    assert.equal(frame.length, 15);
});
