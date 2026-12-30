import assert from 'node:assert/strict';
import { deflateRawSync } from 'node:zlib';
import { readFileSync } from 'node:fs';
import test from 'node:test';

import {
    downloadFirmware,
    fetchReleases,
    selectAssetBundle,
    verifyAsset,
    verifyFirmware,
} from '../web-updater/js/github-releases.js';
import {
    installDataFiles,
    parseAssetArchive,
} from '../web-updater/js/data-packages.js';
import {
    buildFrame,
    buildFwUpdateDataPayload,
    buildFwUpdateStartPayload,
    RPC_CMD_FILE_DELETE,
    RPC_CMD_FILE_LIST,
    RPC_CMD_FILE_LIST_ALL,
    RPC_CMD_FILE_LIST_ALL_RESP,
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

function crc32(data) {
    let crc = 0xFFFFFFFF;
    for (const byte of data) {
        crc ^= byte;
        for (let bit = 0; bit < 8; bit += 1) {
            crc = (crc & 1) ? (crc >>> 1) ^ 0xEDB88320 : crc >>> 1;
        }
    }
    return (crc ^ 0xFFFFFFFF) >>> 0;
}

function concatenate(parts) {
    const size = parts.reduce((sum, part) => sum + part.length, 0);
    const result = new Uint8Array(size);
    let offset = 0;
    for (const part of parts) {
        result.set(part, offset);
        offset += part.length;
    }
    return result;
}

function makeZip(entries) {
    const encoder = new TextEncoder();
    const localParts = [];
    const centralParts = [];
    let localOffset = 0;
    for (const { name, content, method = 8 } of entries) {
        const nameBytes = encoder.encode(name);
        const bytes = encoder.encode(content);
        const compressed = method === 8 ? deflateRawSync(bytes) : bytes;
        const crc = crc32(bytes);
        const local = new Uint8Array(30 + nameBytes.length);
        const localView = new DataView(local.buffer);
        localView.setUint32(0, 0x04034B50, true);
        localView.setUint16(4, 20, true);
        localView.setUint16(8, method, true);
        localView.setUint32(14, crc, true);
        localView.setUint32(18, compressed.length, true);
        localView.setUint32(22, bytes.length, true);
        localView.setUint16(26, nameBytes.length, true);
        local.set(nameBytes, 30);
        localParts.push(local, compressed);

        const central = new Uint8Array(46 + nameBytes.length);
        const centralView = new DataView(central.buffer);
        centralView.setUint32(0, 0x02014B50, true);
        centralView.setUint16(4, 20, true);
        centralView.setUint16(6, 20, true);
        centralView.setUint16(10, method, true);
        centralView.setUint32(16, crc, true);
        centralView.setUint32(20, compressed.length, true);
        centralView.setUint32(24, bytes.length, true);
        centralView.setUint16(28, nameBytes.length, true);
        centralView.setUint32(42, localOffset, true);
        central.set(nameBytes, 46);
        centralParts.push(central);
        localOffset += local.length + compressed.length;
    }
    const centralSize = centralParts.reduce((sum, part) => sum + part.length, 0);
    const end = new Uint8Array(22);
    const endView = new DataView(end.buffer);
    endView.setUint32(0, 0x06054B50, true);
    endView.setUint16(8, entries.length, true);
    endView.setUint16(10, entries.length, true);
    endView.setUint32(12, centralSize, true);
    endView.setUint32(16, localOffset, true);
    return concatenate([...localParts, ...centralParts, end]);
}

function makeDirectoryListing(directory, entries = []) {
    const encoder = new TextEncoder();
    const parts = [encoder.encode(`0:/${directory}\0`)];
    for (const { name, directory: isDirectory = false } of entries) {
        const nameBytes = name instanceof Uint8Array ? name : encoder.encode(name);
        const entry = new Uint8Array(10 + nameBytes.length);
        const view = new DataView(entry.buffer);
        entry[0] = isDirectory ? 1 : 0;
        view.setUint32(1, 0, true);
        view.setUint16(5, 0, true);
        view.setUint16(7, 0, true);
        entry.set(nameBytes, 9);
        parts.push(entry);
    }
    return concatenate(parts);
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

test('essential assets are checked by default and never fall back to the full library', () => {
    const release = {
        assetsBundle: { name: 'm1-assets.zip' },
        assetsEssentialBundle: { name: 'm1-assets-essential.zip' },
    };
    assert.equal(selectAssetBundle(release), release.assetsEssentialBundle);
    assert.equal(selectAssetBundle(release, 'full'), release.assetsBundle);
    assert.equal(selectAssetBundle({ assetsBundle: release.assetsBundle }), null);
    const html = readFileSync(new URL('../web-updater/index.html', import.meta.url), 'utf8');
    assert.match(html, /id="chk-install-assets" checked disabled/);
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

test('release-matched SD-card asset archive metadata is validated', async () => {
    const expected = '88d4266fd4e6338d13b845fcf289579d209c897823b9217da3e161936f031589';
    const asset = {
        name: 'm1-assets.zip',
        size: 4,
        downloadUrl: 'firmware/1/m1-assets.zip',
        sha256: expected,
    };
    const valid = manifest();
    valid.releases[0].assetsBundle = asset;
    const essential = {
        ...asset,
        name: 'm1-assets-essential.zip',
        downloadUrl: 'firmware/1/m1-assets-essential.zip',
    };
    valid.releases[0].assetsEssentialBundle = essential;
    const originalFetch = globalThis.fetch;
    globalThis.fetch = async () => new Response(JSON.stringify(valid), { status: 200 });
    try {
        const release = (await fetchReleases())[0];
        assert.equal(release.assetsBundle.name, asset.name);
        assert.equal(release.assetsEssentialBundle.name, essential.name);
    } finally {
        globalThis.fetch = originalFetch;
    }
    assert.equal(await verifyAsset(new Uint8Array([0x61, 0x62, 0x63, 0x64]), asset, 'Asset bundle'), expected);

    valid.releases[0].assetsBundle = { ...asset, name: '../unsafe.zip' };
    globalThis.fetch = async () => new Response(JSON.stringify(valid), { status: 200 });
    try {
        await assert.rejects(fetchReleases(), /unexpected asset bundle name/i);
    } finally {
        globalThis.fetch = originalFetch;
    }
});

test('asset ZIP extracts installable files but keeps source notices out of SD installs', async () => {
    const archive = makeZip([
        { name: 'IR/TV/remote.ir', content: 'remote data' },
        { name: 'SubGHz/models_db/models.txt', content: 'model data' },
        { name: 'NFC/system/mf_ultralight_c_dict.nfc', content: 'ulc key data' },
        { name: 'apps/m1-meshtastic.m1app', content: 'app binary' },
        { name: 'SOURCES/ir_database/SOURCES.md', content: 'upstream notices' },
    ]);
    const files = await parseAssetArchive(archive);
    assert.deepEqual(files.map(file => file.path), [
        'IR/TV/remote.ir',
        'SubGHz/models_db/models.txt',
        'NFC/system/mf_ultralight_c_dict.nfc',
        'apps/m1-meshtastic.m1app',
    ]);
    assert.deepEqual([...files[0].data], [...new TextEncoder().encode('remote data')]);
    assert.deepEqual([...files[1].data], [...new TextEncoder().encode('model data')]);
});

test('asset ZIP rejects unsafe paths, duplicate paths, and corrupt CRCs', async () => {
    await assert.rejects(parseAssetArchive(makeZip([
        { name: 'IR/../unsafe.ir', content: 'bad' },
    ])), /unsafe asset archive path/i);
    await assert.rejects(parseAssetArchive(makeZip([
        { name: 'IR/TV/remote.ir', content: 'first' },
        { name: 'IR/tv/REMOTE.ir', content: 'second' },
    ])), /duplicate ZIP path/i);

    const corrupt = makeZip([{ name: 'IR/TV/remote.ir', content: 'remote data' }]);
    const view = new DataView(corrupt.buffer);
    const endOffset = corrupt.length - 22;
    const centralOffset = view.getUint32(endOffset + 16, true);
    view.setUint32(centralOffset + 16, 0, true);
    await assert.rejects(parseAssetArchive(corrupt), /size or CRC mismatch/i);
});

test('data installation creates parent directories before writing files', async () => {
    const commands = [];
    const progress = [];
    const result = await installDataFiles([
        { path: 'IR/TV/sample.ir', data: new Uint8Array([1, 2, 3]) },
        { path: 'apps/m1-meshtastic.m1app', data: new Uint8Array([4, 5]) },
    ], async (cmd, payload) => {
        commands.push({ cmd, payload });
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            const directory = new TextDecoder().decode(payload);
            return { payload: makeDirectoryListing(directory) };
        }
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
    assert.deepEqual(result, { installedFiles: 2, overwrittenFiles: 0, skippedFiles: 0 });
});

test('large data files are split into bounded RPC chunks with sequential offsets', async () => {
    const dataPayloads = [];
    await installDataFiles([
        { path: 'IR/large.ir', data: new Uint8Array(9000) },
    ], async (cmd, payload) => {
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            const directory = new TextDecoder().decode(payload);
            return { payload: makeDirectoryListing(directory) };
        }
        if (cmd === RPC_CMD_FILE_WRITE_DATA) dataPayloads.push(payload);
    });
    const offsets = dataPayloads.map(payload =>
        new DataView(payload.buffer, payload.byteOffset, payload.byteLength).getUint32(0, true)
    );
    assert.deepEqual(offsets, [0, 8188]);
    assert.ok(dataPayloads.every(payload => payload.length <= 8192));
});

test('asset installation preserves existing hidden and system paths', async () => {
    const writes = [];
    const commands = [];
    const result = await installDataFiles([
        { path: 'IR/TV/hidden.sys', data: new Uint8Array([1]) },
        { path: 'IR/TV/system.sys', data: new Uint8Array([2]) },
        { path: 'IR/TV/new.ir', data: new Uint8Array([2]) },
    ], async (cmd, payload, expectedResponse) => {
        commands.push(cmd);
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            assert.equal(expectedResponse, RPC_CMD_FILE_LIST_ALL_RESP);
            const directory = new TextDecoder().decode(payload);
            const entries = directory === 'IR/TV'
                ? [{ name: 'HIDDEN.SYS' }, { name: 'SYSTEM.SYS' }]
                : [{ name: 'TV', directory: true }];
            return { payload: makeDirectoryListing(directory, entries) };
        }
        if (cmd === RPC_CMD_FILE_WRITE_START) {
            writes.push(new TextDecoder().decode(payload.subarray(4)));
        }
    });

    assert.deepEqual(writes, ['IR/TV/new.ir']);
    assert.deepEqual(result, { installedFiles: 1, overwrittenFiles: 0, skippedFiles: 2 });
    assert.ok(commands.includes(RPC_CMD_FILE_LIST_ALL));
    assert.ok(!commands.includes(RPC_CMD_FILE_LIST));
    assert.ok(!commands.includes(RPC_CMD_FILE_DELETE));
});

test('asset installation requires firmware with hidden/system listing support', async () => {
    const commands = [];
    const writes = [];
    await assert.rejects(installDataFiles([
        { path: 'IR/new.ir', data: new Uint8Array([1]) },
    ], async cmd => {
        commands.push(cmd);
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            throw new Error('NACK: Unknown command');
        }
        if (cmd === RPC_CMD_FILE_WRITE_START) writes.push(cmd);
    }), /update the M1 firmware before installing assets/i);
    assert.ok(!commands.includes(RPC_CMD_FILE_MKDIR));
    assert.deepEqual(writes, []);
});

test('asset installation handles CP437 listings and preserves matching UTF-8 path bytes', async () => {
    const writes = [];
    const result = await installDataFiles([
        { path: 'IR/café.ir', data: new Uint8Array([1]) },
        { path: 'IR/new.ir', data: new Uint8Array([2]) },
    ], async (cmd, payload) => {
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            return { payload: makeDirectoryListing('IR', [
                { name: new Uint8Array([0x82, 0x2e, 0x69, 0x72]) },
                { name: new TextEncoder().encode('café.ir') },
            ]) };
        }
        if (cmd === RPC_CMD_FILE_WRITE_START) {
            writes.push(new TextDecoder().decode(payload.subarray(4)));
        }
    });

    assert.deepEqual(writes, ['IR/new.ir']);
    assert.deepEqual(result, { installedFiles: 1, overwrittenFiles: 0, skippedFiles: 1 });
});

test('asset installation offers one all-or-none overwrite decision', async () => {
    const writes = [];
    const prompts = [];
    const result = await installDataFiles([
        { path: 'IR/TV/one.ir', data: new Uint8Array([1]) },
        { path: 'IR/TV/two.ir', data: new Uint8Array([2]) },
    ], async (cmd, payload) => {
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            const directory = new TextDecoder().decode(payload);
            return { payload: makeDirectoryListing(directory,
                directory === 'IR/TV' ? [
                    { name: 'one.ir' },
                    { name: 'two.ir' },
                ] : [{ name: 'TV', directory: true }]) };
        }
        if (cmd === RPC_CMD_FILE_WRITE_START) {
            writes.push(new TextDecoder().decode(payload.subarray(4)));
        }
    }, () => {}, async existingCount => {
        prompts.push(existingCount);
        return true;
    });

    assert.deepEqual(prompts, [2]);
    assert.deepEqual(writes, ['IR/TV/one.ir', 'IR/TV/two.ir']);
    assert.deepEqual(result, { installedFiles: 0, overwrittenFiles: 2, skippedFiles: 0 });
});

test('asset installation refuses to write when a directory listing may be truncated', async () => {
    const writes = [];
    await assert.rejects(installDataFiles([
        { path: 'IR/TV/new.ir', data: new Uint8Array([1]) },
    ], async (cmd, payload) => {
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            const listing = new Uint8Array(8192);
            listing.set(makeDirectoryListing(new TextDecoder().decode(payload)));
            return { payload: listing };
        }
        if (cmd === RPC_CMD_FILE_WRITE_START) writes.push(cmd);
    }), /may be truncated/i);
    assert.deepEqual(writes, []);
});

test('failed file writes attempt to close and remove the incomplete file', async () => {
    const commands = [];
    let failed = false;
    await assert.rejects(installDataFiles([
        { path: 'IR/TV/sample.ir', data: new Uint8Array([1, 2, 3]) },
    ], async (cmd, payload) => {
        commands.push(cmd);
        if (cmd === RPC_CMD_FILE_LIST_ALL) {
            const directory = new TextDecoder().decode(payload);
            return { payload: makeDirectoryListing(directory) };
        }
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
