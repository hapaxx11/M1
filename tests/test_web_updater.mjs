import assert from 'node:assert/strict';
import test from 'node:test';

import {
    downloadFirmware,
    fetchReleases,
    verifyFirmware,
} from '../web-updater/js/github-releases.js';
import {
    buildFrame,
    buildFwUpdateDataPayload,
    buildFwUpdateStartPayload,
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
    globalThis.fetch = async (url) => {
        assert.equal(url, 'firmware/test_wCRC.bin');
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
